#include "spire/game/run/Adventure.hpp"

#include "spire/game/battle/Action.hpp"
#include "spire/game/run/Act1Enemies.hpp"

#include <algorithm>
#include <array>
#include <queue>
#include <sstream>
#include <unordered_map>
#include <unordered_set>
#include <utility>

namespace spire::game {
namespace {

ActorId firstLivingPlayerId(const BattleEngine& engine) {
    for (const auto& player : engine.players()) {
        if (player.isAlive()) {
            return player.id;
        }
    }
    return kInvalidActorId;
}

std::string merchantSummaryText(MerchantId merchant, int nodeId) {
    switch (merchant) {
    case MerchantId::Doubao:
        return "红围巾豆包（特价前置堡垒机 60 金 / 弹性扩容 35 / 并发洪流 50，或营火休整）";
    case MerchantId::WhiteDragon:
        if (nodeId == 6) {
            return "GPT 白龙娘（中央特价前置堡垒机 60 金及遗物商店，或营火休整）";
        }
        return "GPT 白龙娘（遗物商店，或营火休整）";
    case MerchantId::CatGirl:
        return "Gemini 猫娘（卡牌商店 / 香蕉盲盒 / 回收旧牌，或营火休整）";
    case MerchantId::BothVault:
        return "白龙娘 & 猫娘（免费二选一遗物 + 商店 + 50 金晶石精炼，不可休整）";
    case MerchantId::None:
        return {};
    }
    return {};
}

} // namespace

std::vector<MapNode> buildAct1Map() {
    // Node IDs match V7 S-array verbatim (0..17; note Double Sentinel is ID 17 on Layer 5 col 0).
    return {
        MapNode{
            .id = 0, .row = 0, .layer = 1, .col = 0,
            .title = "01 接入闸门",
            .subtitle = "合规审查哨兵 (28 HP)",
            .enemiesSummary = "合规审查哨兵 ×1 · 28 HP · 每轮攻击 6",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::ComplianceSentinelSolo,
            .nextNodes = {1, 2},
        },
        MapNode{
            .id = 1, .row = 1, .layer = 2, .col = -1,
            .title = "02 左 · 缓存阵列",
            .subtitle = "缓存寄居蟹 (38 HP)",
            .enemiesSummary = "缓存寄居蟹 ×1 · 38 HP · 攻3盾6 / 攻9 循环",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::CacheHermitCrabSolo,
            .nextNodes = {3},
        },
        MapNode{
            .id = 2, .row = 1, .layer = 2, .col = 1,
            .title = "02 右 · 重试水道",
            .subtitle = "重试水母 (30 HP)",
            .enemiesSummary = "重试水母 ×1 · 30 HP · 攻3 / 攻6 / 攻9 循环",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::RetryJellyfishSolo,
            .nextNodes = {4},
        },
        MapNode{
            .id = 3, .row = 2, .layer = 3, .col = -1,
            .title = "03 左 · 并发交换台",
            .subtitle = "并发接线员 (35 HP)",
            .enemiesSummary = "并发接线员 ×1 · 35 HP · 盾4 / 攻11 / 攻4 循环",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::ConcurrentOperatorSolo,
            .nextNodes = {5, 6},
        },
        MapNode{
            .id = 4, .row = 2, .layer = 3, .col = 1,
            .title = "03 右 · 沉没档案库",
            .subtitle = "古籍毁灭者 (35 HP)",
            .enemiesSummary = "古籍毁灭者 ×1 · 35 HP · 扫描 / 攻5盾5 / 攻12 循环",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::ArchiveDestroyerSolo,
            .nextNodes = {6, 7},
        },
        MapNode{
            .id = 5, .row = 3, .layer = 4, .col = -2,
            .title = "04 左 · 算力中心",
            .subtitle = "精英 · 算力垄断者 (70 HP)",
            .enemiesSummary = "算力垄断者 ×1 · 70 HP · 攻8 / 盾8 / 攻18 / 停机",
            .rewardSummary = "35 金 + 未持有遗物 + 3 选 1 卡牌",
            .kind = MapNodeKind::Elite,
            .encounter = EncounterKind::ComputeMonopolistElite,
            .nextNodes = {8},
        },
        MapNode{
            .id = 6, .row = 3, .layer = 4, .col = 0,
            .title = "04 中 · 中央营火",
            .subtitle = "补给与休整（互斥）",
            .enemiesSummary = "无敌方单位",
            .rewardSummary = "交易或休整（互斥）",
            .kind = MapNodeKind::Campfire,
            .encounter = EncounterKind::None,
            .merchant = MerchantId::Doubao,
            .nextNodes = {17},
        },
        MapNode{
            .id = 7, .row = 3, .layer = 4, .col = 2,
            .title = "04 右 · 风控终端",
            .subtitle = "精英 · 安全偏执狂 (63 HP)",
            .enemiesSummary = "安全偏执狂 ×1 · 63 HP · 攻7 / 盾10 / 封禁15（破盾6）",
            .rewardSummary = "35 金 + 未持有遗物 + 3 选 1 卡牌",
            .kind = MapNodeKind::Elite,
            .encounter = EncounterKind::SecurityParanoidElite,
            .nextNodes = {9},
        },
        MapNode{
            .id = 8, .row = 4, .layer = 5, .col = -2,
            .title = "05 左 · 热补丁",
            .subtitle = "水母 30 + 章鱼 19",
            .enemiesSummary = "重试水母 30 HP（3/6/9）+ 补丁章鱼 19 HP（奇盾5/偶攻4）",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::HotPatchDuo,
            .nextNodes = {10, 11},
        },
        MapNode{
            .id = 9, .row = 4, .layer = 5, .col = 2,
            .title = "05 右 · 巡检小队",
            .subtitle = "寄居蟹 30 + 哨兵 15",
            .enemiesSummary = "缓存寄居蟹 30 HP（攻3盾6/攻9）+ 合规哨兵 15 HP（每轮攻3）",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::PatrolSquadDuo,
            .nextNodes = {11, 12},
        },
        MapNode{
            .id = 10, .row = 5, .layer = 6, .col = -2,
            .title = "06 左 · 冷却营火",
            .subtitle = "GPT 白龙娘",
            .enemiesSummary = "无敌方单位",
            .rewardSummary = "交易或休整（互斥）",
            .kind = MapNodeKind::Campfire,
            .encounter = EncounterKind::None,
            .merchant = MerchantId::WhiteDragon,
            .nextNodes = {13},
        },
        MapNode{
            .id = 11, .row = 5, .layer = 6, .col = 0,
            .title = "06 中 · 双子训练室",
            .subtitle = "精英 · 判别器 35 + 生成器 30",
            .enemiesSummary = "判别器 35 HP（7/4）+ 生成器 30 HP（奇盾6/偶7），独活后攻9",
            .rewardSummary = "35 金 + 未持有遗物 + 3 选 1 卡牌",
            .kind = MapNodeKind::Elite,
            .encounter = EncounterKind::TwinsTrainersElite,
            .nextNodes = {13, 14},
        },
        MapNode{
            .id = 12, .row = 5, .layer = 6, .col = 2,
            .title = "06 右 · 减压营火",
            .subtitle = "Gemini 猫娘",
            .enemiesSummary = "无敌方单位",
            .rewardSummary = "交易或休整（互斥）",
            .kind = MapNodeKind::Campfire,
            .encounter = EncounterKind::None,
            .merchant = MerchantId::CatGirl,
            .nextNodes = {14},
        },
        MapNode{
            .id = 13, .row = 6, .layer = 7, .col = -1,
            .title = "07 左 · 封禁闸门",
            .subtitle = "封号卫士 (43 HP)",
            .enemiesSummary = "封号卫士 ×1 · 43 HP · 常攻5，血≤21 即刻改攻12",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::BanEnforcerSolo,
            .nextNodes = {15},
        },
        MapNode{
            .id = 14, .row = 6, .layer = 7, .col = 1,
            .title = "07 右 · 重试回流池",
            .subtitle = "双水母 (各 23 HP)",
            .enemiesSummary = "重试水母甲 23 HP（2/4/6）+ 乙 23 HP（4/6/2）",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::RetryPoolDuo,
            .nextNodes = {15},
        },
        MapNode{
            .id = 15, .row = 7, .layer = 8, .col = 0,
            .title = "08 遗物仓",
            .subtitle = "免费遗物 + 商店 + 精炼",
            .enemiesSummary = "无敌方单位 · 前方警戒线：达里奥 105 HP",
            .rewardSummary = "免费二选一遗物 + 商店 + 50 金晶石精炼",
            .kind = MapNodeKind::SupplyVault,
            .encounter = EncounterKind::None,
            .merchant = MerchantId::BothVault,
            .nextNodes = {16},
        },
        MapNode{
            .id = 16, .row = 8, .layer = 9, .col = 0,
            .title = "09 总控室",
            .subtitle = "首领 · 安全总控官达里奥 (210 HP)",
            .enemiesSummary = "安全总控官达里奥 ×1 · 210 HP · 105 血转阶段终极封号令 16",
            .rewardSummary = "击败通关第一章",
            .kind = MapNodeKind::Boss,
            .encounter = EncounterKind::BossDario,
            .nextNodes = {},
        },
        MapNode{
            .id = 17, .row = 4, .layer = 5, .col = 0,
            .title = "05 中 · 双哨岗",
            .subtitle = "双合规哨兵 (各 20 HP)",
            .enemiesSummary = "合规审查哨兵 ×2 · 各 20 HP · 各每轮攻击 4",
            .rewardSummary = "20 金 + 3 选 1 卡牌",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::DoubleSentinelDuo,
            .nextNodes = {11},
        },
    };
}

std::vector<std::vector<int>> enumerateAct1Routes() {
    const auto nodes = buildAct1Map();
    std::unordered_map<int, const MapNode*> byId;
    for (const auto& n : nodes) byId[n.id] = &n;

    std::vector<std::vector<int>> routes;
    std::vector<int> current;
    auto dfs = [&](auto&& self, int id) -> void {
        current.push_back(id);
        const auto* node = byId.at(id);
        if (node->nextNodes.empty()) {
            routes.push_back(current);
        } else {
            for (int next : node->nextNodes) {
                self(self, next);
            }
        }
        current.pop_back();
    };
    if (byId.contains(0)) {
        dfs(dfs, 0);
    }
    return routes;
}

ReactiveBruteAI::ReactiveBruteAI(int normalDamage,
                                 int enragedDamage,
                                 std::string normalLabel,
                                 std::string enragedLabel)
    : normalDamage_(normalDamage),
      enragedDamage_(enragedDamage),
      normalLabel_(std::move(normalLabel)),
      enragedLabel_(std::move(enragedLabel)) {}

EnemyIntent ReactiveBruteAI::decideIntent(const BattleEngine& engine, const EnemyState& self) {
    const ActorId targetId = firstLivingPlayerId(engine);
    if (static_cast<std::int64_t>(self.hp) * 2 <= static_cast<std::int64_t>(self.maxHp)) {
        return EnemyIntent{enragedLabel_, enragedDamage_, true, targetId, 0, EnemyIntentKind::Rage, "ban_enforcer_heavy"};
    }
    return EnemyIntent{normalLabel_, normalDamage_, true, targetId, 0, EnemyIntentKind::Attack, "ban_enforcer_normal"};
}

void ReactiveBruteAI::enqueueIntentActions(BattleEngine& engine,
                                           EnemyState& self,
                                           const EnemyIntent& intent) {
    ActorId targetId = intent.preferredTargetId;
    const auto* preferred = engine.findPlayer(targetId);
    if (!preferred || !preferred->isAlive()) {
        targetId = firstLivingPlayerId(engine);
    }
    if (targetId != kInvalidActorId && intent.primaryValue > 0) {
        engine.enqueueBottom(std::make_unique<DamageAction>(self.id, targetId, intent.primaryValue, false));
    }
}

bool ReactiveBruteAI::refreshIntentOnStateChange(const BattleEngine&,
                                                 const EnemyState& self,
                                                 EnemyIntent& intent) {
    if (static_cast<std::int64_t>(self.hp) * 2 <= static_cast<std::int64_t>(self.maxHp) && intent.label != enragedLabel_) {
        intent.label = enragedLabel_;
        intent.primaryValue = enragedDamage_;
        intent.kind = EnemyIntentKind::Rage;
        intent.actionKey = "ban_enforcer_heavy";
        return true;
    }
    return false;
}

std::vector<std::string> starterDeck(CharacterId id) {
    return {"token_strike", "token_strike", "token_strike", "token_strike",
            "firewall", "firewall", "firewall", "firewall", "shallow_thinking",
            id == CharacterId::BigFatFish ? "prompt_jailbreak" : "data_poisoning"};
}

const std::vector<std::string>& rewardPool(CharacterId id) {
    static const std::vector<std::string> big = {
        "moe_sparse_activation", "zero_cost_distillation", "compute_recoil",
        "deep_thinking", "reasoning_burst", "reverse_proxy",
        "machine_redundancy", "physical_disconnect", "on_premise",
        "hallucination_induction", "elastic_scaling", "quantized_compression",
        "hot_patch", "concurrency_flood", "kv_cache_reuse",
        "api_limit_break",
    };
    static const std::vector<std::string> small = {
        "attention_retrieval", "context_rollback", "data_poisoning",
        "closed_source_collapse", "open_source_prosperity", "open_source_fission",
        "continuous_finetuning", "weight_leak", "hallucination_induction",
        "elastic_scaling", "quantized_compression", "hot_patch",
        "concurrency_flood", "kv_cache_reuse", "api_limit_break",
    };
    return id == CharacterId::BigFatFish ? big : small;
}

std::vector<std::string> drawRewards(CharacterId id, const CardRegistry& registry, std::mt19937_64& rng) {
    std::array<std::vector<std::string>, 3> tiers;
    for (const auto& key : rewardPool(id)) {
        const auto* def = registry.find(key);
        if (!def) continue;
        switch (def->rarity) {
        case CardRarity::Common: tiers[0].push_back(key); break;
        case CardRarity::Uncommon: tiers[1].push_back(key); break;
        case CardRarity::Rare: tiers[2].push_back(key); break;
        case CardRarity::Starter: break;
        }
    }
    std::vector<std::string> result;
    while (result.size() < 3) {
        std::array<int, 3> weights{60, 30, 10};
        int total = 0;
        for (std::size_t i = 0; i < tiers.size(); ++i) {
            if (tiers[i].empty()) weights[i] = 0;
            total += weights[i];
        }
        if (total == 0) break;
        int roll = std::uniform_int_distribution<int>(1, total)(rng);
        std::size_t tier = 0;
        while (roll > weights[tier]) roll -= weights[tier++];
        auto& cards = tiers[tier];
        const auto pick = std::uniform_int_distribution<std::size_t>(0, cards.size() - 1)(rng);
        result.push_back(cards[pick]);
        std::swap(cards[pick], cards.back());
        cards.pop_back();
    }
    return result;
}

std::string formatDeckSummary(const CardRegistry& registry,
                              const std::vector<std::string>& deckIds, std::size_t entriesPerLine) {
    std::vector<std::pair<std::string, int>> counts;
    for (const auto& id : deckIds) {
        bool found = false;
        for (auto& entry : counts) {
            if (entry.first == id) {
                ++entry.second;
                found = true;
                break;
            }
        }
        if (!found) {
            counts.emplace_back(id, 1);
        }
    }
    std::ostringstream oss;
    for (std::size_t i = 0; i < counts.size(); ++i) {
        if (i > 0) {
            oss << (entriesPerLine && i % entriesPerLine == 0 ? "\n" : "、");
        }
        const CardDef* def = registry.find(counts[i].first);
        oss << (def ? def->name : counts[i].first) << " ×" << counts[i].second;
    }
    return oss.str();
}

AdventureRun::AdventureRun(AdventureConfig config)
    : config_(std::move(config)),
      registry_(CardRegistry::createOfficialRegistry()),
      relicRegistry_(RelicRegistry::createOfficialRegistry()),
      rng_(config_.seed),
      nodes_(buildAct1Map()),
      completed_(nodes_.size(), false),
      maxHp_(characterMaxHp(config_.character)) {
    hp_ = config_.startingHp.has_value()
        ? std::clamp(*config_.startingHp, 1, maxHp_)
        : maxHp_;
    if (config_.customStarterDeckIds) masterDeck_ = registry_.filterDeckIds(*config_.customStarterDeckIds);
    if (masterDeck_.empty()) masterDeck_ = starterDeck(config_.character);
    if (config_.customStarterRelicIds) {
        relicIds_ = relicRegistry_.filterRelicIds(*config_.customStarterRelicIds);
    } else {
        relicIds_ = {starterRelic(config_.character)};
    }
    assignMerchants();
}

void AdventureRun::assignMerchants() {
    MerchantId centerMerchant = MerchantId::Doubao;
    if (config_.merchantPreset == MerchantPreset::LegacyV7RandomCenter) {
        centerMerchant = (std::uniform_int_distribution<int>(0, 1)(rng_) == 0)
            ? MerchantId::WhiteDragon
            : MerchantId::CatGirl;
    }
    for (auto& node : nodes_) {
        if (node.id == 6) {
            node.merchant = centerMerchant;
            node.subtitle = toDisplayName(centerMerchant);
            node.rewardSummary = merchantSummaryText(centerMerchant, node.id);
        } else if (node.id == 10) {
            node.merchant = MerchantId::WhiteDragon;
            node.subtitle = toDisplayName(node.merchant);
            node.rewardSummary = merchantSummaryText(node.merchant, node.id);
        } else if (node.id == 12) {
            node.merchant = MerchantId::CatGirl;
            node.subtitle = toDisplayName(node.merchant);
            node.rewardSummary = merchantSummaryText(node.merchant, node.id);
        } else if (node.id == 15) {
            node.merchant = MerchantId::BothVault;
            node.rewardSummary = merchantSummaryText(node.merchant, node.id);
        }
    }
}

std::optional<std::size_t> AdventureRun::findNodeIndex(int nodeId) const {
    for (std::size_t i = 0; i < nodes_.size(); ++i) {
        if (nodes_[i].id == nodeId) {
            return i;
        }
    }
    return std::nullopt;
}

const MapNode* AdventureRun::findNode(int nodeId) const {
    const auto idx = findNodeIndex(nodeId);
    return idx ? &nodes_[*idx] : nullptr;
}

bool AdventureRun::hasRelic(std::string_view relicId) const {
    return std::find(relicIds_.begin(), relicIds_.end(), relicId) != relicIds_.end();
}

bool AdventureRun::addRelic(std::string_view relicId) {
    if (!relicRegistry_.find(relicId) || hasRelic(relicId)) {
        return false;
    }
    relicIds_.emplace_back(relicId);
    return true;
}

std::vector<std::string> AdventureRun::availableRewardRelics() const {
    std::vector<std::string> available;
    for (const auto& id : relicRewardPool()) {
        if (relicRegistry_.find(id) && !hasRelic(id)) {
            available.push_back(id);
        }
    }
    return available;
}

std::vector<std::string> AdventureRun::rollRelicRewards(std::size_t count) {
    auto candidates = availableRewardRelics();
    std::vector<std::string> result;
    result.reserve(std::min(count, candidates.size()));
    while (result.size() < count && !candidates.empty()) {
        const auto pick = std::uniform_int_distribution<std::size_t>(0, candidates.size() - 1)(rng_);
        result.push_back(std::move(candidates[pick]));
        candidates.erase(candidates.begin() + static_cast<std::ptrdiff_t>(pick));
    }
    return result;
}

std::vector<int> AdventureRun::availableNextNodes() const {
    if (phase_ != RunPhase::ChoosingNode) {
        return {};
    }
    if (!lastCompletedNodeId_.has_value()) {
        return findNode(0) ? std::vector<int>{0} : std::vector<int>{};
    }
    const auto* prev = findNode(*lastCompletedNodeId_);
    return prev ? prev->nextNodes : std::vector<int>{};
}

bool AdventureRun::canEnterNode(int nodeId) const {
    if (phase_ != RunPhase::ChoosingNode || !findNode(nodeId)) {
        return false;
    }
    const auto avail = availableNextNodes();
    return std::find(avail.begin(), avail.end(), nodeId) != avail.end();
}

bool AdventureRun::enterNodeStationOrBattle(int nodeId) {
    if (!canEnterNode(nodeId)) {
        return false;
    }
    const auto* node = findNode(nodeId);
    if (!node) return false;
    if (node->kind == MapNodeKind::Campfire || node->kind == MapNodeKind::SupplyVault) {
        openStation(*node);
        return true;
    }
    return enterNode(nodeId) != nullptr;
}

BattleEngine* AdventureRun::enterNode(int nodeId) {
    if (!canEnterNode(nodeId)) {
        return nullptr;
    }
    const auto* node = findNode(nodeId);
    if (!node || node->kind == MapNodeKind::Campfire || node->kind == MapNodeKind::SupplyVault) {
        return nullptr;
    }

    ++battleIndex_;
    const std::uint64_t battleSeed = rng_();
    auto engine = std::make_unique<BattleEngine>(registry_, battleSeed);
    std::vector<std::unique_ptr<IRelic>> equippedRelics;
    equippedRelics.reserve(relicIds_.size());
    for (const auto& relicId : relicIds_) {
        if (auto relic = relicRegistry_.create(relicId)) {
            equippedRelics.push_back(std::move(relic));
        }
    }
    engine->addPlayer(PlayerSetup{
        .name = heroName(),
        .maxHp = maxHp_,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = masterDeck_,
        .passive = nullptr,
        .relics = std::move(equippedRelics),
        .startingHp = hp_,
    });
    populateEncounter(*engine, node->encounter);

    const CommandResult started = engine->startBattle();
    if (!started.ok) {
        return nullptr;
    }

    lastRewardGold_ = 0;
    lastRewardRelicId_.reset();
    activeBattle_ = std::move(engine);
    activeNodeId_ = nodeId;
    phase_ = RunPhase::InBattle;
    return activeBattle_.get();
}

void AdventureRun::openStation(const MapNode& node) {
    StationState station;
    station.nodeId = node.id;
    station.title = node.title;
    station.isVault = (node.kind == MapNodeKind::SupplyVault);
    station.primaryMerchant = node.merchant;
    station.campfireState = CampfireState::Undecided;
    station.lastMerchantClip = "welcome";
    station.lastMerchantSpeaker = station.isVault ? MerchantId::WhiteDragon : node.merchant;
    if (station.isVault && newRelicsAcquired_ < kMaxNewRelics) {
        station.freeRelicChoices = rollRelicRewards(2);
    }
    populateStationOffers(station, node);
    activeStation_ = std::move(station);
    activeNodeId_ = node.id;
    phase_ = activeStation_->isVault ? RunPhase::AtSupplyVault : RunPhase::AtCampfire;
}

void AdventureRun::populateStationOffers(StationState& station, const MapNode& node) {
    const auto addCard = [&](MerchantId merchant, const std::string& cardId, int price) {
        const auto* def = registry_.find(cardId);
        station.offers.push_back(StationOffer{
            .offerId = "card:" + cardId,
            .kind = OfferKind::Card,
            .merchant = merchant,
            .targetId = cardId,
            .title = def ? def->name : cardId,
            .description = def ? def->description : "",
            .price = price,
            .remainingStock = 1,
        });
    };
    const auto addRelicOffer = [&](MerchantId merchant, const std::string& relicId, int price) {
        const auto* def = relicRegistry_.find(relicId);
        station.offers.push_back(StationOffer{
            .offerId = "relic:" + relicId,
            .kind = OfferKind::Relic,
            .merchant = merchant,
            .targetId = relicId,
            .title = def ? def->name : relicId,
            .description = def ? def->description : "",
            .price = price,
            .remainingStock = 1,
        });
    };
    const auto addWhiteDragonOffers = [&](bool centralSpecial) {
        addRelicOffer(MerchantId::WhiteDragon, "bastion_host", centralSpecial ? 60 : 70);
        addRelicOffer(MerchantId::WhiteDragon, "ups_backup_power", 70);
        addRelicOffer(MerchantId::WhiteDragon, "turbo_fan", 95);
        addRelicOffer(MerchantId::WhiteDragon, "malicious_payload_chip", 95);
    };
    const auto addCatGirlOffers = [&]() {
        addCard(MerchantId::CatGirl, "elastic_scaling", 35);
        addCard(MerchantId::CatGirl, "concurrency_flood", 50);
        addCard(MerchantId::CatGirl, "api_limit_break", 80);
        station.offers.push_back(StationOffer{
            .offerId = "service:banana_box",
            .kind = OfferKind::BananaBox,
            .merchant = MerchantId::CatGirl,
            .targetId = "banana_box",
            .title = "香蕉盲盒",
            .description = "随机获得 1 张卡牌（幻觉诱导 / 热补丁 / KV 缓存复用 等概率）",
            .price = 40,
            .remainingStock = 1,
        });
        station.offers.push_back(StationOffer{
            .offerId = "service:recycle_strike",
            .kind = OfferKind::RemoveCard,
            .merchant = MerchantId::CatGirl,
            .targetId = "token_strike",
            .title = "回收旧牌",
            .description = "从牌组移除 1 张未升级的 Token 冲击",
            .price = 65,
            .remainingStock = 1,
        });
    };

    if (station.isVault) {
        addWhiteDragonOffers(false);
        station.offers.push_back(StationOffer{
            .offerId = "service:crystal_refine",
            .kind = OfferKind::UpgradeCard,
            .merchant = MerchantId::WhiteDragon,
            .targetId = "token_strike",
            .title = "晶石精炼",
            .description = "将牌组中 1 张未升级的 Token 冲击升级为 Token 冲击+（伤害 6→9）",
            .price = 50,
            .remainingStock = 1,
        });
        addCatGirlOffers();
        return;
    }

    switch (node.merchant) {
    case MerchantId::Doubao:
        addCard(MerchantId::Doubao, "elastic_scaling", 35);
        addCard(MerchantId::Doubao, "concurrency_flood", 50);
        addRelicOffer(MerchantId::Doubao, "bastion_host", 60);
        break;
    case MerchantId::WhiteDragon:
        addWhiteDragonOffers(node.id == 6);
        break;
    case MerchantId::CatGirl:
        addCatGirlOffers();
        break;
    case MerchantId::BothVault:
    case MerchantId::None:
        break;
    }
}

std::vector<std::size_t> AdventureRun::eligibleDeckIndices(OfferKind kind) const {
    std::vector<std::size_t> indices;
    if (kind != OfferKind::RemoveCard && kind != OfferKind::UpgradeCard) {
        return indices;
    }
    for (std::size_t i = 0; i < masterDeck_.size(); ++i) {
        if (masterDeck_[i] == "token_strike") {
            indices.push_back(i);
        }
    }
    return indices;
}

bool AdventureRun::canBuyOffer(const StationOffer& offer, std::string* reasonOut) const {
    const auto reject = [&](std::string msg) {
        if (reasonOut) *reasonOut = std::move(msg);
        return false;
    };
    if (!activeStation_ || (phase_ != RunPhase::AtCampfire && phase_ != RunPhase::AtSupplyVault)) {
        return reject("当前不在商店站点");
    }
    if (activeStation_->isVault && !activeStation_->freeRelicChoices.empty()) {
        return reject("请先领取免费遗物");
    }
    if (!activeStation_->isVault && activeStation_->campfireState == CampfireState::Rested) {
        return reject("本次营火已选择休整，不可交易");
    }
    if (offer.remainingStock <= 0) {
        return reject("已售罄");
    }
    if (offer.kind == OfferKind::Relic) {
        if (hasRelic(offer.targetId)) {
            return reject("已持有该遗物");
        }
        if (paidRelicsPurchased_ >= kMaxPaidRelics) {
            return reject("本局已达付费遗物上限（1 件）");
        }
        if (newRelicsAcquired_ >= kMaxNewRelics) {
            return reject("本局已达新增遗物上限（3 件）");
        }
    }
    if (offer.kind == OfferKind::RemoveCard || offer.kind == OfferKind::UpgradeCard) {
        if (eligibleDeckIndices(offer.kind).empty()) {
            return reject("牌组中无未升级的 Token 冲击");
        }
    }
    if (gold_ < offer.price) {
        return reject("金币不足（差 " + std::to_string(offer.price - gold_) + " 金）");
    }
    if (reasonOut) reasonOut->clear();
    return true;
}

bool AdventureRun::canRestAtCampfire(std::string* reasonOut) const {
    const auto reject = [&](std::string msg) {
        if (reasonOut) *reasonOut = std::move(msg);
        return false;
    };
    if (!activeStation_ || phase_ != RunPhase::AtCampfire || activeStation_->isVault) {
        return reject("当前站点不可休整");
    }
    if (activeStation_->campfireState == CampfireState::Traded) {
        return reject("本次营火已交易，不可休整");
    }
    if (activeStation_->campfireState == CampfireState::Rested) {
        return reject("本次营火已休整");
    }
    if (hp_ >= maxHp_) {
        return reject("生命值已满，无需休整");
    }
    if (reasonOut) reasonOut->clear();
    return true;
}

StationCommandResult AdventureRun::claimFreeRelic(std::string_view relicId) {
    if (!activeStation_ || phase_ != RunPhase::AtSupplyVault || !activeStation_->isVault) {
        return {false, "当前不在遗物仓"};
    }
    auto& choices = activeStation_->freeRelicChoices;
    if (choices.empty()) {
        return {false, "免费遗物已领取完毕"};
    }
    const auto it = std::find(choices.begin(), choices.end(), relicId);
    if (it == choices.end()) {
        return {false, "该遗物不在免费可选列表中"};
    }
    if (!addRelic(relicId)) {
        return {false, "无法装备该遗物"};
    }
    ++newRelicsAcquired_;
    const auto* def = relicRegistry_.find(relicId);
    const std::string relicName = def ? def->name : std::string(relicId);
    choices.clear();
    activeStation_->lastFeedback = "免费获得遗物「" + relicName + "」";
    activeStation_->lastMerchantSpeaker = MerchantId::WhiteDragon;
    activeStation_->lastMerchantClip = "relic";
    return {true, activeStation_->lastFeedback};
}

StationCommandResult AdventureRun::buyOffer(std::string_view offerId, std::optional<std::size_t> deckIndex) {
    if (!activeStation_ || (phase_ != RunPhase::AtCampfire && phase_ != RunPhase::AtSupplyVault)) {
        return {false, "当前不在可交易站点"};
    }
    StationOffer* targetOffer = nullptr;
    for (auto& offer : activeStation_->offers) {
        if (offer.offerId == offerId) {
            targetOffer = &offer;
            break;
        }
    }
    if (!targetOffer) {
        return {false, "未找到该商品"};
    }

    std::string reason;
    if (!canBuyOffer(*targetOffer, &reason)) {
        activeStation_->lastMerchantSpeaker = targetOffer->merchant;
        activeStation_->lastMerchantClip = "refuse";
        activeStation_->lastFeedback = reason;
        return {false, reason};
    }

    std::size_t resolvedDeckIndex = 0;
    if (targetOffer->kind == OfferKind::RemoveCard || targetOffer->kind == OfferKind::UpgradeCard) {
        if (deckIndex.has_value()) {
            if (*deckIndex >= masterDeck_.size() || masterDeck_[*deckIndex] != "token_strike") {
                activeStation_->lastMerchantSpeaker = targetOffer->merchant;
                activeStation_->lastMerchantClip = "refuse";
                activeStation_->lastFeedback = "目标卡牌不是未升级的 Token 冲击";
                return {false, activeStation_->lastFeedback};
            }
            resolvedDeckIndex = *deckIndex;
        } else {
            const auto eligible = eligibleDeckIndices(targetOffer->kind);
            if (eligible.empty()) {
                activeStation_->lastMerchantSpeaker = targetOffer->merchant;
                activeStation_->lastMerchantClip = "refuse";
                activeStation_->lastFeedback = "牌组中无未升级的 Token 冲击";
                return {false, activeStation_->lastFeedback};
            }
            resolvedDeckIndex = eligible.front();
        }
    }

    gold_ -= targetOffer->price;
    goldSpentTotal_ += targetOffer->price;
    --targetOffer->remainingStock;
    if (!activeStation_->isVault) {
        activeStation_->campfireState = CampfireState::Traded;
    }

    activeStation_->lastMerchantSpeaker = targetOffer->merchant;
    switch (targetOffer->kind) {
    case OfferKind::Card: {
        masterDeck_.push_back(targetOffer->targetId);
        activeStation_->lastFeedback = "购入卡牌「" + targetOffer->title + "」（-" + std::to_string(targetOffer->price) + " 金）";
        activeStation_->lastMerchantClip = "deal";
        break;
    }
    case OfferKind::Relic: {
        addRelic(targetOffer->targetId);
        ++paidRelicsPurchased_;
        ++newRelicsAcquired_;
        activeStation_->lastFeedback = "购入遗物「" + targetOffer->title + "」（-" + std::to_string(targetOffer->price) + " 金）";
        activeStation_->lastMerchantClip = (targetOffer->merchant == MerchantId::WhiteDragon) ? "relic" : "deal";
        break;
    }
    case OfferKind::BananaBox: {
        static constexpr std::array<const char*, 3> kMysteryPool = {
            "hallucination_induction",
            "hot_patch",
            "kv_cache_reuse",
        };
        const auto pick = std::uniform_int_distribution<std::size_t>(0, kMysteryPool.size() - 1)(rng_);
        const std::string drawnId = kMysteryPool[pick];
        masterDeck_.push_back(drawnId);
        const auto* def = registry_.find(drawnId);
        const std::string drawnName = def ? def->name : drawnId;
        activeStation_->lastFeedback = "香蕉盲盒开出「" + drawnName + "」（-" + std::to_string(targetOffer->price) + " 金）";
        activeStation_->lastMerchantClip = "banana";
        break;
    }
    case OfferKind::RemoveCard: {
        masterDeck_.erase(masterDeck_.begin() + static_cast<std::ptrdiff_t>(resolvedDeckIndex));
        activeStation_->lastFeedback = "已回收 1 张 Token 冲击（-" + std::to_string(targetOffer->price) + " 金）";
        activeStation_->lastMerchantClip = "recycle";
        break;
    }
    case OfferKind::UpgradeCard: {
        masterDeck_[resolvedDeckIndex] = "token_strike+";
        activeStation_->lastFeedback = "已将 1 张 Token 冲击精炼为 Token 冲击+（-" + std::to_string(targetOffer->price) + " 金）";
        activeStation_->lastMerchantClip = "refine";
        break;
    }
    }

    const bool anyLeft = std::any_of(activeStation_->offers.begin(), activeStation_->offers.end(),
        [&](const StationOffer& o) { return o.merchant == targetOffer->merchant && o.remainingStock > 0; });
    if (!anyLeft) {
        if (targetOffer->merchant == MerchantId::Doubao) {
            activeStation_->lastMerchantClip = "empty";
        } else if (targetOffer->merchant == MerchantId::WhiteDragon) {
            activeStation_->lastMerchantClip = "hoard";
        }
    }

    return {true, activeStation_->lastFeedback};
}

StationCommandResult AdventureRun::restAtCampfire() {
    std::string reason;
    if (!canRestAtCampfire(&reason)) {
        if (activeStation_) {
            activeStation_->lastMerchantClip = "refuse";
            activeStation_->lastFeedback = reason;
        }
        return {false, reason};
    }
    const int before = hp_;
    const int heal = characterCampfireHeal(config_.character);
    hp_ = std::min(maxHp_, hp_ + heal);
    const int gained = hp_ - before;
    activeStation_->campfireState = CampfireState::Rested;
    activeStation_->lastFeedback = "营火休整回复 " + std::to_string(gained) + " 点生命（"
        + std::to_string(hp_) + "/" + std::to_string(maxHp_) + "）";
    activeStation_->lastMerchantSpeaker = activeStation_->primaryMerchant;
    activeStation_->lastMerchantClip = (activeStation_->primaryMerchant == MerchantId::CatGirl) ? "snack" : "rest";
    return {true, activeStation_->lastFeedback};
}

StationCommandResult AdventureRun::leaveStation() {
    if (!activeStation_ || (phase_ != RunPhase::AtCampfire && phase_ != RunPhase::AtSupplyVault)) {
        return {false, "当前不在营火或遗物仓"};
    }
    if (activeStation_->isVault && !activeStation_->freeRelicChoices.empty()) {
        activeStation_->lastMerchantClip = "refuse";
        activeStation_->lastFeedback = "请先从免费遗物中二选一，再离开遗物仓";
        return {false, activeStation_->lastFeedback};
    }
    const int nodeId = activeStation_->nodeId;
    if (const auto idx = findNodeIndex(nodeId)) {
        completed_[*idx] = true;
    }
    visitedPath_.push_back(nodeId);
    lastCompletedNodeId_ = nodeId;
    activeNodeId_.reset();
    activeStation_.reset();
    phase_ = RunPhase::ChoosingNode;
    return {true, "已离开站点"};
}

bool AdventureRun::finishActiveBattle() {
    if (!activeBattle_) {
        return false;
    }
    return finishBattle(*activeBattle_);
}

bool AdventureRun::finishBattle(const BattleEngine& finishedEngine) {
    if (phase_ != RunPhase::InBattle || !activeNodeId_.has_value() || !activeBattle_) {
        return false;
    }
    if (&finishedEngine != activeBattle_.get()) {
        return false;
    }
    const BattlePhase battlePhase = finishedEngine.phase();
    if (battlePhase != BattlePhase::Victory && battlePhase != BattlePhase::Defeat) {
        return false;
    }
    if (!finishedEngine.players().empty()) {
        hp_ = std::clamp(finishedEngine.players().front().hp, 0, maxHp_);
    }

    const int nodeId = *activeNodeId_;
    const auto idx = findNodeIndex(nodeId);
    const MapNodeKind nodeKind = idx ? nodes_[*idx].kind : MapNodeKind::Combat;
    activeNodeId_.reset();
    activeBattle_.reset();

    if (battlePhase == BattlePhase::Defeat || hp_ <= 0) {
        hp_ = 0;
        visitedPath_.push_back(nodeId);
        phase_ = RunPhase::Defeat;
        rewardChoices_.clear();
        lastRewardGold_ = 0;
        lastRewardRelicId_.reset();
        return true;
    }

    if (idx) {
        completed_[*idx] = true;
    }
    visitedPath_.push_back(nodeId);
    lastCompletedNodeId_ = nodeId;
    ++battlesWon_;

    if (nodeKind == MapNodeKind::Boss) {
        phase_ = RunPhase::Victory;
        rewardChoices_.clear();
        lastRewardGold_ = 0;
        lastRewardRelicId_.reset();
        return true;
    }

    lastRewardRelicId_.reset();
    if (nodeKind == MapNodeKind::Elite) {
        ++elitesWon_;
        lastRewardGold_ = kEliteCombatGold;
        gold_ += kEliteCombatGold;
        goldEarnedTotal_ += kEliteCombatGold;
        if (newRelicsAcquired_ < kMaxNewRelics) {
            const auto dropped = rollRelicRewards(1);
            if (!dropped.empty() && addRelic(dropped.front())) {
                ++newRelicsAcquired_;
                lastRewardRelicId_ = dropped.front();
            }
        }
    } else {
        lastRewardGold_ = kNormalCombatGold;
        gold_ += kNormalCombatGold;
        goldEarnedTotal_ += kNormalCombatGold;
    }

    rollRewardChoices();
    phase_ = RunPhase::ChoosingReward;
    return true;
}

bool AdventureRun::selectRewardCard(std::size_t choiceIndex) {
    if (phase_ != RunPhase::ChoosingReward || choiceIndex >= rewardChoices_.size()) {
        return false;
    }
    masterDeck_.push_back(rewardChoices_[choiceIndex]);
    rewardChoices_.clear();
    phase_ = RunPhase::ChoosingNode;
    return true;
}

bool AdventureRun::skipReward() {
    if (phase_ != RunPhase::ChoosingReward) {
        return false;
    }
    rewardChoices_.clear();
    phase_ = RunPhase::ChoosingNode;
    return true;
}

bool AdventureRun::isNodeCompleted(int nodeId) const {
    const auto idx = findNodeIndex(nodeId);
    return idx ? completed_[*idx] : false;
}

bool AdventureRun::isNodeMissed(int nodeId) const {
    if (isNodeCompleted(nodeId)) return false;
    if (activeNodeId_.has_value() && *activeNodeId_ == nodeId) return false;
    if (!lastCompletedNodeId_.has_value() && !activeNodeId_.has_value()) {
        return false;
    }
    std::unordered_set<int> reachable;
    std::queue<int> q;
    if (activeNodeId_.has_value()) {
        reachable.insert(*activeNodeId_);
        q.push(*activeNodeId_);
    } else if (lastCompletedNodeId_.has_value()) {
        if (const auto* last = findNode(*lastCompletedNodeId_)) {
            for (int next : last->nextNodes) {
                if (reachable.insert(next).second) q.push(next);
            }
        }
    }
    while (!q.empty()) {
        const int cur = q.front();
        q.pop();
        if (const auto* n = findNode(cur)) {
            for (int next : n->nextNodes) {
                if (reachable.insert(next).second) q.push(next);
            }
        }
    }
    return !reachable.contains(nodeId);
}

int AdventureRun::completedNodeCount() const {
    int count = 0;
    for (const bool done : completed_) {
        if (done) {
            ++count;
        }
    }
    return count;
}

std::string AdventureRun::activeNodeTitle() const {
    if (!activeNodeId_.has_value()) {
        return "";
    }
    const auto* node = findNode(*activeNodeId_);
    return node ? node->title : "";
}

bool AdventureRun::isActiveNodeBoss() const {
    if (!activeNodeId_.has_value()) {
        return false;
    }
    const auto* node = findNode(*activeNodeId_);
    return node && node->kind == MapNodeKind::Boss;
}

void AdventureRun::populateEncounter(BattleEngine& engine, EncounterKind encounter) {
    switch (encounter) {
    case EncounterKind::None:
        break;
    case EncounterKind::ComplianceSentinelSolo:
        engine.addEnemy(EnemySetup{
            .name = "合规审查哨兵",
            .maxHp = 28,
            .ai = std::make_unique<ComplianceSentinelAI>(6),
            .archetypeId = "compliance_sentinel",
        });
        break;
    case EncounterKind::CacheHermitCrabSolo:
        engine.addEnemy(EnemySetup{
            .name = "缓存寄居蟹",
            .maxHp = 38,
            .ai = std::make_unique<CacheHermitCrabAI>(),
            .archetypeId = "cache_hermit_crab",
        });
        break;
    case EncounterKind::RetryJellyfishSolo:
        engine.addEnemy(EnemySetup{
            .name = "重试水母",
            .maxHp = 30,
            .ai = std::make_unique<RetryJellyfishAI>(std::array<int, 3>{3, 6, 9}, 0),
            .archetypeId = "retry_jellyfish",
        });
        break;
    case EncounterKind::ConcurrentOperatorSolo:
        engine.addEnemy(EnemySetup{
            .name = "并发接线员",
            .maxHp = 35,
            .ai = std::make_unique<ConcurrentOperatorAI>(),
            .archetypeId = "concurrent_operator",
        });
        break;
    case EncounterKind::ArchiveDestroyerSolo:
        engine.addEnemy(EnemySetup{
            .name = "古籍毁灭者",
            .maxHp = 35,
            .ai = std::make_unique<ArchiveDestroyerAI>(),
            .archetypeId = "archive_destroyer",
        });
        break;
    case EncounterKind::ComputeMonopolistElite:
        engine.addEnemy(EnemySetup{
            .name = "算力垄断者",
            .maxHp = 70,
            .ai = std::make_unique<ComputeMonopolistAI>(),
            .archetypeId = "compute_monopolist",
        });
        break;
    case EncounterKind::SecurityParanoidElite:
        engine.addEnemy(EnemySetup{
            .name = "安全偏执狂",
            .maxHp = 63,
            .ai = std::make_unique<SecurityParanoidAI>(),
            .archetypeId = "security_paranoid",
        });
        break;
    case EncounterKind::HotPatchDuo: {
        // Beneficiary acts before supporter.
        const ActorId jellyId = engine.addEnemy(EnemySetup{
            .name = "重试水母",
            .maxHp = 30,
            .ai = std::make_unique<RetryJellyfishAI>(std::array<int, 3>{3, 6, 9}, 0),
            .archetypeId = "retry_jellyfish",
        });
        engine.addEnemy(EnemySetup{
            .name = "补丁章鱼",
            .maxHp = 19,
            .ai = std::make_unique<PatchOctopusAI>(jellyId, 5, 4),
            .archetypeId = "patch_octopus",
        });
        break;
    }
    case EncounterKind::DoubleSentinelDuo:
        engine.addEnemy(EnemySetup{
            .name = "合规审查哨兵甲",
            .maxHp = 20,
            .ai = std::make_unique<ComplianceSentinelAI>(4),
            .archetypeId = "compliance_sentinel",
        });
        engine.addEnemy(EnemySetup{
            .name = "合规审查哨兵乙",
            .maxHp = 20,
            .ai = std::make_unique<ComplianceSentinelAI>(4),
            .archetypeId = "compliance_sentinel",
        });
        break;
    case EncounterKind::PatrolSquadDuo:
        engine.addEnemy(EnemySetup{
            .name = "缓存寄居蟹",
            .maxHp = 30,
            .ai = std::make_unique<CacheHermitCrabAI>(),
            .archetypeId = "cache_hermit_crab",
        });
        engine.addEnemy(EnemySetup{
            .name = "合规审查哨兵",
            .maxHp = 15,
            .ai = std::make_unique<ComplianceSentinelAI>(3),
            .archetypeId = "compliance_sentinel",
        });
        break;
    case EncounterKind::TwinsTrainersElite: {
        // Discriminator acts before Generator (supporter).
        auto discAi = std::make_unique<TwinsDiscriminatorAI>();
        auto* discPtr = discAi.get();
        const ActorId discId = engine.addEnemy(EnemySetup{
            .name = "判别器",
            .maxHp = 35,
            .ai = std::move(discAi),
            .archetypeId = "twins_discriminator",
        });
        const ActorId genId = engine.addEnemy(EnemySetup{
            .name = "生成器",
            .maxHp = 30,
            .ai = std::make_unique<TwinsGeneratorAI>(discId),
            .archetypeId = "twins_generator",
        });
        discPtr->setPartnerId(genId);
        break;
    }
    case EncounterKind::BanEnforcerSolo:
        engine.addEnemy(EnemySetup{
            .name = "封号卫士",
            .maxHp = 43,
            .ai = std::make_unique<BanEnforcerAI>(5, 12),
            .archetypeId = "ban_enforcer",
        });
        break;
    case EncounterKind::RetryPoolDuo:
        engine.addEnemy(EnemySetup{
            .name = "重试水母甲",
            .maxHp = 23,
            .ai = std::make_unique<RetryJellyfishAI>(std::array<int, 3>{2, 4, 6}, 0),
            .archetypeId = "retry_jellyfish",
        });
        engine.addEnemy(EnemySetup{
            .name = "重试水母乙",
            .maxHp = 23,
            .ai = std::make_unique<RetryJellyfishAI>(std::array<int, 3>{4, 6, 2}, 1),
            .archetypeId = "retry_jellyfish",
        });
        break;
    case EncounterKind::BossDario:
        engine.addEnemy(EnemySetup{
            .name = "安全总控官达里奥",
            .maxHp = 210,
            .ai = std::make_unique<BossDarioAI>(),
            .archetypeId = "boss_dario",
        });
        break;
    }
}

void AdventureRun::rollRewardChoices() {
    rewardChoices_ = drawRewards(config_.character, registry_, rng_);
}

} // namespace spire::game
