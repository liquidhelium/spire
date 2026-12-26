#include "spire/game/run/Adventure.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <cstdlib>
#include <random>
#include <span>

namespace spire::game {
namespace {
using E = EncounterKind;
using K = MapNodeKind;
using M = MerchantId;
using Floor = std::span<MapNode>;

struct Encounter {
    E id;
    const char* title;
    const char* enemies;
    const char* intent;
};

constexpr Encounter opening[]{
    {E::ComplianceSentinelSolo, "接入闸门", "合规审查哨兵 42 HP", "攻击 10 / 9 / 12 循环"},
    {E::CacheHermitCrabSolo, "缓存阵列", "缓存寄居蟹 44 HP", "攻 7 盾 7 / 攻 13"},
    {E::RetryJellyfishSolo, "重试水道", "重试水母 41 HP", "攻击 6 / 10 / 16 循环"},
};
constexpr Encounter perimeter[]{
    {E::ConcurrentOperatorSolo, "并发交换台", "并发接线员 48 HP", "盾 6 算力 +2 / 攻 6×2 / 攻 9"},
    {E::ArchiveDestroyerSolo, "沉没档案库", "古籍毁灭者 46 HP", "虚弱 1 / 攻 9 盾 6 / 攻 17"},
    {E::DoubleSentinelDuo, "双重审查", "合规审查哨兵 20 HP × 2", "每轮各攻 4"},
};
constexpr Encounter patrol[]{
    {E::HotPatchDuo, "热补丁廊道", "重试水母 34 HP + 补丁章鱼 22 HP", "水母攻 6/9/13，章鱼护友 7 或攻 6，独活攻 7"},
    {E::PatrolSquadDuo, "巡检通道", "缓存寄居蟹 36 HP + 合规审查哨兵 22 HP", "寄居蟹攻 6 盾 6 / 攻 11，哨兵每轮攻 5"},
    {E::BanEnforcerSolo, "封禁闸门", "封号卫士 64 HP", "常攻 10，半血后重击 17"},
};
constexpr Encounter core[]{
    {E::RetryPoolDuo, "重试回流池", "重试水母 34 HP + 32 HP", "错相起手，分别攻 4/7/10、8/10/5"},
    {E::BanGuardDuo, "封禁防线", "封号卫士 44 HP + 补丁章鱼 26 HP", "卫士攻 9，半血攻 15，章鱼护友 8 或攻 7，独活攻 8"},
    {E::DestroyerOperatorDuo, "档案并发室", "古籍毁灭者 37 HP + 并发接线员 34 HP", "毁灭者施加虚弱，接线员错相起手攻 8"},
    patrol[0], patrol[1], patrol[2],
};
constexpr Encounter elites[]{
    {E::ComputeMonopolistElite, "算力中心", "算力垄断者 90 HP", "攻 12 / 盾 8 算力 +3 / 攻 17 / 停机"},
    {E::SecurityParanoidElite, "风控终端", "安全偏执狂 86 HP", "攻 13 / 盾 12 算力 +1 / 封禁 19，破盾降至 9"},
    {E::TwinsTrainersElite, "双子训练室", "判别器 50 HP + 生成器 46 HP", "判别器攻 11/6，生成器护友 9 或攻 10，独活攻 13"},
};
constexpr Encounter boss{E::BossDario, "总控室", "安全总控官达里奥 210 HP", "105 HP 时转阶段，终极封号令攻 16"};

void battle(MapNode& node, const Encounter& encounter, K kind) {
    node.kind = kind;
    node.encounter = encounter.id;
    node.title = encounter.title;
    node.subtitle = encounter.enemies;
    node.enemiesSummary = node.subtitle + " · " + encounter.intent;
    node.rewardSummary = kind == K::Boss ? "击败达里奥，通关第一章"
        : kind == K::Elite ? "35 金 + 卡牌 3 选 1（稀有 10%）+ 遗物 1 件，无法获得时补偿 +40 金"
        : node.layer == 1 ? "20 金 + 卡牌 3 选 1（普通 70% / 罕见 30%）"
                          : "20 金 + 卡牌 3 选 1（普通 68% / 罕见 32%）";
}

void station(MapNode& node, M merchant) {
    node.merchant = merchant;
    node.subtitle = toDisplayName(merchant);
    const bool vault = merchant == M::BothVault;
    node.kind = vault ? K::SupplyVault : K::Campfire;
    node.enemiesSummary = vault ? "领取赠礼后开放交易，不可休整" : "休整或免费升级 1 张牌，商店独立交易";
    switch (merchant) {
    case M::Doubao:
        node.title = "维护营火";
        node.rewardSummary = "卡牌 40 / 60 金，前置堡垒机 85 金";
        break;
    case M::WhiteDragon:
        node.title = "冷却营火";
        node.rewardSummary = "随机遗物至多 2 件，70 至 105 金";
        break;
    case M::CatGirl:
        node.title = "减压营火";
        node.rewardSummary = "卡牌 40 至 65 金，盲盒 35 金，回收旧牌 75 金（全章限 1 次）";
        break;
    case M::BothVault:
        node.title = "遗物补给仓";
        node.rewardSummary = "免费遗物最多 2 选 1，无可领取时补偿 +40 金。联合商店含晶石精炼 75 金";
        break;
    case M::None: break;
    }
}

// One bit per lane. Every occupied lane must touch the opposite floor. Two
// shared neighbouring lanes guarantee room for a fork even at minimum width.
constexpr unsigned neighbours(unsigned mask) { return mask | (mask >> 1) | (mask << 1); }
constexpr bool fits(unsigned prev, unsigned next, bool eliteFloor) {
    const int width = std::popcount(next);
    if (width < 3 || width > 5 || (eliteFloor && width < std::popcount(prev))) return false;
    const unsigned common = prev & next;
    return (common & (common >> 1)) && !(prev & ~neighbours(next)) && !(next & ~neighbours(prev));
}

class MapBuilder {
public:
    explicit MapBuilder(std::uint64_t seed) : rng_(seed) {}

    std::vector<MapNode> build() {
        const int early = 7 + roll(2);
        const int middle = 10 + roll(3);
        const int late = middle + 2 + roll(13 - middle);
        topology(early, middle, late);
        std::array order{0, 1, 2};
        shuffle(order);
        elite(early, elites[order[0]]);
        elite(middle, elites[order[1]]);
        elite(late, elites[order[2]]);
        camps(6);
        camps(10);
        for (auto& node : floors_[9]) station(node, M::BothVault);
        auto shops = merchants();
        std::size_t index = 0;
        for (auto& node : floors_[15]) station(node, shops[index++ % shops.size()]);
        battle(floors_[kAct1BossLayer].front(), boss, K::Boss);
        for (int layer = 1; layer <= 14; ++layer) {
            if (layer <= 3) encounters(layer, opening);
            else if (layer <= 5) encounters(layer, perimeter);
            else if (layer <= 8) encounters(layer, patrol);
            else if (layer >= 10) encounters(layer, core);
        }
        return std::move(nodes_);
    }

private:
    // Use the standardized engine output directly: library distributions and
    // std::shuffle need not produce the same map on desktop and mobile.
    int roll(int count) { return static_cast<int>(rng_() % count); }
    template<class Range> void shuffle(Range& items) {
        for (int n = static_cast<int>(items.size()); n > 1; --n) std::swap(items[n - 1], items[roll(n)]);
    }
    auto merchants() -> std::array<M, 3> {
        std::array shops{M::Doubao, M::WhiteDragon, M::CatGirl};
        shuffle(shops);
        return shops;
    }

    void topology(int early, int middle, int late) {
        nodes_.reserve((kAct1BossLayer - 1) * 5 + 1); // Floor spans borrow this storage throughout generation.
        unsigned prev = 0;
        for (int layer = 1; layer <= kAct1BossLayer; ++layer) {
            const auto start = nodes_.size();
            unsigned mask = 1u << 3;
            if (layer < kAct1BossLayer) {
                std::array<unsigned, 128> choices;
                int count = 0;
                const bool risk = layer == early || layer == middle || layer == late;
                for (unsigned m = 1; m < 128; ++m) {
                    if (fits(layer == 1 ? m : prev, m, risk)) choices[count++] = m;
                }
                // Reusing the preceding mask is always legal; no retry loop.
                mask = choices[roll(count)];
            }
            for (int c = -3; c <= 3; ++c) {
                if (mask & (1u << (c + 3))) nodes_.push_back(MapNode{
                    .id = static_cast<int>(nodes_.size()), .row = layer - 1, .layer = layer, .col = c});
            }
            floors_[layer] = Floor{nodes_}.subspan(start);
            if (layer > 1) link(floors_[layer - 1], floors_[layer], prev & mask);
            prev = mask;
        }
    }

    void link(Floor from, Floor to, unsigned common) {
        // The only possible crossing is a pair of opposite diagonals between
        // two shared lanes. Keep both verticals and choose one diagonal there.
        const unsigned directions = static_cast<unsigned>(rng_());
        for (auto& parent : from) {
            for (const auto& child : to) {
                const int delta = child.col - parent.col;
                if (child.layer != kAct1BossLayer) {
                    if (std::abs(delta) > 1) continue;
                    const unsigned left = 1u << (std::min(parent.col, child.col) + 3);
                    if (delta && (common & (common >> 1) & left) && ((directions & left) != 0) != (delta > 0)) continue;
                }
                parent.nextNodes.push_back(child.id);
            }
        }
    }

    void elite(int layer, const Encounter& encounter) {
        // Never make an elite the sole exit. This floor is at least as wide as
        // its predecessor, and at least one predecessor has multiple exits.
        std::array<int, 5> choices;
        int count = 0;
        for (const auto& node : floors_[layer]) {
            const bool forced = std::ranges::any_of(floors_[layer - 1], [&](const auto& parent) {
                return parent.nextNodes.size() == 1 && parent.nextNodes.front() == node.id;
            });
            if (!forced) choices[count++] = node.id;
        }
        battle(nodes_[choices[roll(count)]], encounter, K::Elite);
    }

    void camps(int start) {
        // Two separated floors guarantee all three merchants without chaining
        // free rests. A fourth site can occupy the gap on a disjoint route.
        const auto shops = merchants();
        const int firstCount = 1 + roll(2);
        int placed = 0;
        for (int layer : {start, start + 2}) {
            std::array<int, 5> ids;
            int count = 0;
            for (const auto& n : floors_[layer]) if (n.kind == K::Combat) ids[count++] = n.id;
            auto choices = std::span{ids}.first(count);
            shuffle(choices);
            const int end = layer == start ? firstCount : 3;
            while (placed < end) station(nodes_[ids[--count]], shops[placed++]);
        }
        for (auto& node : floors_[start + 1]) {
            if (node.kind != K::Combat || roll(3) != 0) continue;
            const bool afterCamp = std::ranges::any_of(floors_[start], [&](const auto& p) {
                return p.kind == K::Campfire && std::ranges::find(p.nextNodes, node.id) != p.nextNodes.end();
            });
            const bool beforeCamp = std::ranges::any_of(node.nextNodes, [&](int id) { return nodes_[id].kind == K::Campfire; });
            if (!afterCamp && !beforeCamp) {
                station(node, shops[roll(3)]);
                break;
            }
        }
        for (int layer = start; layer <= start + 2; ++layer) {
            auto row = floors_[layer];
            const auto offset = roll(static_cast<int>(row.size()));
            for (std::size_t i = 0; i < row.size(); ++i) {
                auto& node = row[(offset + i) % row.size()];
                if (node.kind != K::Elite) { node.concealed = true; break; }
            }
        }
    }

    void encounters(int layer, std::span<const Encounter> pool) {
        // Deal a shuffled bag across the floor, preferring a different fight
        // from all incoming paths when several encounters remain available.
        std::array<int, std::size(core)> bag;
        int left = 0;
        for (auto& node : floors_[layer]) {
            if (node.kind != K::Combat) continue;
            if (!left) {
                left = static_cast<int>(pool.size());
                for (int i = 0; i < left; ++i) bag[i] = i;
                auto choices = std::span{bag}.first(left);
                shuffle(choices);
            }
            for (int i = left - 1; i > 0; --i) {
                const bool repeat = std::ranges::any_of(floors_[layer - 1], [&](const auto& parent) {
                    return parent.encounter == pool[bag[i]].id && std::ranges::find(parent.nextNodes, node.id) != parent.nextNodes.end();
                });
                if (!repeat) { std::swap(bag[i], bag[left - 1]); break; }
            }
            battle(node, pool[bag[--left]], K::Combat);
        }
    }

    std::mt19937_64 rng_;
    std::vector<MapNode> nodes_;
    std::array<Floor, kAct1BossLayer + 1> floors_{};
};
} // namespace

std::vector<MapNode> buildAct1Map(std::uint64_t seed) {
    return MapBuilder(seed).build();
}
} // namespace spire::game
