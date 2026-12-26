#include "spire/game/run/Adventure.hpp"

#include "spire/game/run/Act1Enemies.hpp"

#include <algorithm>
#include <array>
#include <sstream>
#include <unordered_map>
#include <utility>

namespace spire::game {
namespace {

std::mt19937_64 shopRng(const AdventureConfig& config, int nodeId, MerchantId merchant, int slot) {
    const auto mix = [](std::uint64_t x) {
        x += 0x9e3779b97f4a7c15ULL;
        x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
        x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
        return x ^ (x >> 31);
    };
    auto seed = mix(config.seed);
    for (int key : {nodeId, static_cast<int>(merchant), slot, static_cast<int>(config.character)}) {
        seed = mix(seed ^ static_cast<std::uint64_t>(key));
    }
    return std::mt19937_64(seed);
}

} // namespace

ReactiveBruteAI::ReactiveBruteAI(int normalDamage,
                                 int enragedDamage,
                                 std::string normalLabel,
                                 std::string enragedLabel)
    : normalDamage_(normalDamage),
      enragedDamage_(enragedDamage),
      normalLabel_(std::move(normalLabel)),
      enragedLabel_(std::move(enragedLabel)) {}

EnemyIntent ReactiveBruteAI::decideIntent(const BattleEngine& engine, const EnemyState& self) {
    const ActorId targetId = resolveLivingPlayerTarget(engine);
    if (self.hp <= self.maxHp / 2) {
        return {enragedLabel_, AttackIntent{targetId, enragedDamage_, 1, AttackIntent::Style::Rage}, "ban_enforcer_heavy"};
    }
    return {normalLabel_, AttackIntent{targetId, normalDamage_}, "ban_enforcer_normal"};
}

std::optional<EnemyIntent> ReactiveBruteAI::refreshIntentOnStateChange(const BattleEngine&,
                                                                     const EnemyState& self) {
    const auto* attack = std::get_if<AttackIntent>(&self.intent.payload);
    if (self.hp > self.maxHp / 2 || !attack || attack->style == AttackIntent::Style::Rage) {
        return std::nullopt;
    }
    return EnemyIntent{enragedLabel_, AttackIntent{attack->targetId, enragedDamage_, 1, AttackIntent::Style::Rage},
                       "ban_enforcer_heavy"};
}

std::vector<std::string> starterDeck(CharacterId id) {
    if (id == CharacterId::BigFatFish) {
        return {"token_strike", "token_strike", "token_strike",
                "firewall", "firewall", "firewall", "firewall",
                "prompt_jailbreak", "compute_recoil", "moe_sparse_activation"};
    }
    return {"token_strike", "token_strike", "token_strike", "token_strike",
            "firewall", "firewall", "firewall", "shallow_thinking",
            "data_poisoning", "closed_source_collapse"};
}

const std::vector<std::string>& rewardPool(CharacterId id) {
    static const std::vector<std::string> big = {
        "moe_sparse_activation", "zero_cost_distillation", "compute_recoil",
        "deep_thinking", "reasoning_burst", "reverse_proxy",
        "machine_redundancy", "physical_disconnect", "on_premise",
        "quantized_compression", "elastic_scaling",
        "hot_patch", "concurrency_flood", "kv_cache_reuse",
        "api_limit_break",
    };
    static const std::vector<std::string> small = {
        "attention_retrieval", "context_rollback", "data_poisoning",
        "closed_source_collapse", "open_source_prosperity", "open_source_fission",
        "continuous_finetuning", "weight_leak", "hallucination_induction",
        "elastic_scaling", "hot_patch", "concurrency_flood",
        "api_limit_break",
    };
    return id == CharacterId::BigFatFish ? big : small;
}

std::vector<std::string> drawRewards(CharacterId id, const CardRegistry& registry,
                                     std::mt19937_64& rng, RewardTier tier) {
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
        auto weights = tier == RewardTier::EliteBattle ? std::array{55, 35, 10}
            : tier == RewardTier::FirstBattle ? std::array{70, 30, 0} : std::array{68, 32, 0};
        int total = 0;
        for (std::size_t i = 0; i < tiers.size(); ++i) {
            if (tiers[i].empty()) weights[i] = 0;
            total += weights[i];
        }
        if (total == 0) {
            if (tiers[2].empty()) break;
            weights[2] = 1;
            total = 1;
        }
        int roll = std::uniform_int_distribution<int>(1, total)(rng);
        std::size_t bucket = 0;
        while (roll > weights[bucket]) roll -= weights[bucket++];
        auto& cards = tiers[bucket];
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
      nodes_(buildAct1Map(config_.seed)),
      completed_(nodes_.size(), false),
      missed_(nodes_.size(), false),
      maxHp_(characterProfile(config_.character).maxHp) {
    hp_ = config_.startingHp.has_value()
        ? std::clamp(*config_.startingHp, 1, maxHp_)
        : maxHp_;
    if (config_.customStarterDeckIds) masterDeck_ = registry_.filterDeckIds(*config_.customStarterDeckIds);
    if (masterDeck_.empty()) masterDeck_ = starterDeck(config_.character);
    if (config_.customStarterRelicIds) {
        relicIds_ = relicRegistry_.filterRelicIds(*config_.customStarterRelicIds);
    } else {
        relicIds_.emplace_back(characterProfile(config_.character).starterRelic);
    }
}

const MapNode* AdventureRun::findNode(int nodeId) const {
    return nodeId >= 0 && static_cast<std::size_t>(nodeId) < nodes_.size() ? &nodes_[nodeId] : nullptr;
}

void AdventureRun::enterBranch(int nodeId) {
    activeNodeId_ = nodeId;
    nodes_[nodeId].concealed = false;
    // A single forward pass marks the reachable suffix, including branches
    // that merge back later. Taking a snapshot never has to walk the graph.
    std::fill(missed_.begin(), missed_.end(), true);
    missed_[nodeId] = false;
    for (std::size_t i = nodeId; i < nodes_.size(); ++i) {
        if (!missed_[i]) for (int next : nodes_[i].nextNodes) missed_[next] = false;
    }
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
    const auto heroPool = config_.character == CharacterId::BigFatFish ? CardPool::BigFatFish : CardPool::SmallFatFish;
    for (const auto& id : relicRewardPool()) {
        const auto* def = relicRegistry_.find(id);
        if (def && !hasRelic(id) && (def->pool == CardPool::Shared || def->pool == heroPool)) {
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
    if (lastCompletedNodeId_) return nodes_[*lastCompletedNodeId_].nextNodes;
    std::vector<int> starts;
    for (const auto& node : nodes_) {
        if (node.layer != 1) break;
        starts.push_back(node.id);
    }
    return starts;
}

bool AdventureRun::canEnterNode(int nodeId) const {
    const auto* node = findNode(nodeId);
    if (phase_ != RunPhase::ChoosingNode || !node) return false;
    if (!lastCompletedNodeId_) return node->layer == 1;
    const auto& exits = nodes_[*lastCompletedNodeId_].nextNodes;
    return std::ranges::find(exits, nodeId) != exits.end();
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

    const std::uint64_t battleSeed = rng_();
    auto engine = std::make_unique<BattleEngine>(registry_, battleSeed);
    std::vector<std::unique_ptr<IRelic>> equippedRelics;
    equippedRelics.reserve(relicIds_.size());
    for (const auto& relicId : relicIds_) {
        if (auto relic = relicRegistry_.create(relicId)) {
            equippedRelics.push_back(std::move(relic));
        }
    }
    const auto profile = characterProfile(config_.character);
    engine->addPlayer(PlayerSetup{
        .name = heroName(),
        .maxHp = maxHp_,
        .maxEnergy = profile.maxEnergy,
        .drawPerTurn = profile.drawPerTurn,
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
    enterBranch(nodeId);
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
    if (station.freeRelicChoices.empty()) {
        if (station.isVault) {
            gold_ += kRelicCompensation;
            goldEarnedTotal_ += kRelicCompensation;
            station.lastFeedback = "无可领取的免费遗物，补偿 +40 金";
        }
        populateStationOffers(station, node);
    }
    activeStation_ = std::move(station);
    enterBranch(node.id);
    phase_ = activeStation_->isVault ? RunPhase::AtSupplyVault : RunPhase::AtCampfire;
}

void AdventureRun::populateStationOffers(StationState& station, const MapNode& node) {
    if (!station.isVault) {
        station.offers.push_back(StationOffer{
            .offerId = "service:campfire_upgrade",
            .kind = OfferKind::UpgradeCard,
            .merchant = node.merchant,
            .title = "营火免费精炼",
            .description = "免费升级牌组中任意 1 张未升级卡牌（与休整二选一）",
            .price = 0,
            .remainingStock = 1,
        });
    }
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
    const auto addRandomCard = [&](MerchantId merchant, CardRarity rarity, int slot, int price) {
        std::vector<std::string> candidates;
        const auto heroPool = config_.character == CharacterId::BigFatFish
            ? CardPool::BigFatFish : CardPool::SmallFatFish;
        for (const auto* def : registry_.listCards(false)) {
            if (!def || def->upgraded || def->pool != heroPool || def->rarity != rarity) continue;
            const auto& id = def->id;
            const bool listed = std::any_of(station.offers.begin(), station.offers.end(), [&](const StationOffer& offer) {
                return offer.merchant == merchant && offer.kind == OfferKind::Card && offer.targetId == id;
            });
            if (!listed) candidates.push_back(id);
        }
        if (candidates.empty()) return;
        auto rng = shopRng(config_, node.id, merchant, slot);
        const auto pick = std::uniform_int_distribution<std::size_t>(0, candidates.size() - 1)(rng);
        addCard(merchant, candidates[pick], price);
    };
    if (node.merchant == MerchantId::Doubao) {
        addCard(node.merchant, "elastic_scaling", 40);
        addCard(node.merchant, "concurrency_flood", 60);
        if (!hasRelic("bastion_host")) addRelicOffer(node.merchant, "bastion_host", 85);
        addRandomCard(node.merchant, CardRarity::Common, 0, 40);
    }
    if (station.isVault || node.merchant == MerchantId::WhiteDragon) {
        auto relics = availableRewardRelics();
        auto rng = shopRng(config_, node.id, MerchantId::WhiteDragon, 0);
        std::shuffle(relics.begin(), relics.end(), rng);
        static const std::unordered_map<std::string, int> prices{
            {"bastion_host", 85}, {"turbo_fan", 70}, {"ups_backup_power", 105}, {"malicious_payload_chip", 100},
        };
        int listed = 0;
        for (const auto& id : relics) {
            const auto price = prices.find(id);
            if (price == prices.end()) continue;
            addRelicOffer(MerchantId::WhiteDragon, id, price->second);
            if (++listed == 2) break;
        }
    }
    if (station.isVault || node.merchant == MerchantId::CatGirl) {
        addCard(MerchantId::CatGirl, "elastic_scaling", 40);
        addCard(MerchantId::CatGirl, "concurrency_flood", 60);
        addRandomCard(MerchantId::CatGirl, CardRarity::Common, 0, 40);
        addRandomCard(MerchantId::CatGirl, CardRarity::Uncommon, 1, 65);
        station.offers.push_back(StationOffer{
            .offerId = "service:banana_box",
            .kind = OfferKind::BananaBox,
            .merchant = MerchantId::CatGirl,
            .targetId = "banana_box",
            .title = "香蕉盲盒",
            .description = config_.character == CharacterId::BigFatFish
                ? "等概率获得热补丁、量化压缩或 KV 缓存复用 1 张"
                : "等概率获得热补丁、幻觉诱导或注意力检索 1 张",
            .price = 35,
            .remainingStock = 1,
        });
        station.offers.push_back(StationOffer{
            .offerId = "service:recycle_strike",
            .kind = OfferKind::RemoveCard,
            .merchant = MerchantId::CatGirl,
            .title = "回收旧牌",
            .description = "从牌组移除任意 1 张卡牌（全章限 1 次）",
            .price = 75,
            .remainingStock = cardRemovedCount_ >= 1 ? 0 : 1,
        });
    }
    if (station.isVault) {
        station.offers.push_back(StationOffer{
            .offerId = "service:crystal_refine",
            .kind = OfferKind::UpgradeCard,
            .merchant = MerchantId::WhiteDragon,
            .title = "晶石精炼",
            .description = "升级牌组中任意 1 张未升级卡牌（限 1 次）",
            .price = 75,
            .remainingStock = 1,
        });
    }
}

std::vector<std::size_t> AdventureRun::eligibleDeckIndices(OfferKind kind) const {
    std::vector<std::size_t> indices;
    if (kind != OfferKind::RemoveCard && kind != OfferKind::UpgradeCard) {
        return indices;
    }
    for (std::size_t i = 0; i < masterDeck_.size(); ++i) {
        const auto* def = registry_.find(masterDeck_[i]);
        if (kind == OfferKind::RemoveCard || (def && !def->upgradedId.empty() && registry_.find(def->upgradedId))) {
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
    if (offer.offerId == "service:campfire_upgrade" &&
        (activeStation_->isVault || activeStation_->campfireState != CampfireState::Undecided)) {
        return reject("本次营火已休整或免费升级");
    }
    if (offer.kind == OfferKind::RemoveCard && cardRemovedCount_ >= 1) {
        return reject("本章已完成 1 次回收旧牌");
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
            return reject(offer.kind == OfferKind::RemoveCard ? "牌组中无可回收的卡牌" : "牌组中无可升级的卡牌");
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
    if (activeStation_->campfireState != CampfireState::Undecided) {
        return reject(activeStation_->campfireState == CampfireState::Rested
            ? "本次营火已休整" : "本次营火已免费升级，不可休整");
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
    const auto* node = findNode(activeStation_->nodeId);
    if (!node) return {false, "找不到遗物仓节点"};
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
    populateStationOffers(*activeStation_, *node);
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
        const auto eligible = eligibleDeckIndices(targetOffer->kind);
        // canBuyOffer 已确认存在候选牌，未指定目标时默认选择首张。
        resolvedDeckIndex = deckIndex.value_or(eligible.front());
        if (std::find(eligible.begin(), eligible.end(), resolvedDeckIndex) == eligible.end()) {
            activeStation_->lastMerchantSpeaker = targetOffer->merchant;
            activeStation_->lastMerchantClip = "refuse";
            const auto* def = resolvedDeckIndex < masterDeck_.size() ? registry_.find(masterDeck_[resolvedDeckIndex]) : nullptr;
            activeStation_->lastFeedback = def ? "「" + def->name + "」不可升级" : "无效的牌组位置";
            return {false, activeStation_->lastFeedback};
        }
    }

    gold_ -= targetOffer->price;
    goldSpentTotal_ += targetOffer->price;
    --targetOffer->remainingStock;
    const bool freeUpgrade = targetOffer->offerId == "service:campfire_upgrade";
    if (freeUpgrade) {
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
        static constexpr std::array<const char*, 3> kBigMysteryPool = {
            "hot_patch", "quantized_compression", "kv_cache_reuse",
        };
        static constexpr std::array<const char*, 3> kSmallMysteryPool = {
            "hot_patch", "hallucination_induction", "attention_retrieval",
        };
        const auto& mysteryPool = config_.character == CharacterId::BigFatFish
            ? kBigMysteryPool : kSmallMysteryPool;
        auto rng = shopRng(config_, activeStation_->nodeId, targetOffer->merchant, 2);
        const auto pick = std::uniform_int_distribution<std::size_t>(0, mysteryPool.size() - 1)(rng);
        const std::string drawnId = mysteryPool[pick];
        masterDeck_.push_back(drawnId);
        const auto* def = registry_.find(drawnId);
        const std::string drawnName = def ? def->name : drawnId;
        activeStation_->lastFeedback = "香蕉盲盒开出「" + drawnName + "」（-" + std::to_string(targetOffer->price) + " 金）";
        activeStation_->lastMerchantClip = "banana";
        break;
    }
    case OfferKind::RemoveCard: {
        const auto& id = masterDeck_[resolvedDeckIndex];
        const auto* def = registry_.find(id);
        activeStation_->lastFeedback = "已回收「" + (def ? def->name : id) + "」（-" + std::to_string(targetOffer->price) + " 金）";
        masterDeck_.erase(masterDeck_.begin() + static_cast<std::ptrdiff_t>(resolvedDeckIndex));
        ++cardRemovedCount_;
        activeStation_->lastMerchantClip = "recycle";
        break;
    }
    case OfferKind::UpgradeCard: {
        auto& id = masterDeck_[resolvedDeckIndex];
        const auto* def = registry_.find(id);
        id = def->upgradedId;
        activeStation_->lastFeedback = "已将「" + def->name + "」精炼为「" + registry_.find(id)->name + "」"
            + (freeUpgrade ? "（免费）" : "（-" + std::to_string(targetOffer->price) + " 金）");
        activeStation_->lastMerchantClip = targetOffer->merchant == MerchantId::Doubao ? "upgrade"
            : targetOffer->merchant == MerchantId::CatGirl ? "deal" : "refine";
        break;
    }
    }

    const bool anyLeft = std::any_of(activeStation_->offers.begin(), activeStation_->offers.end(),
        [&](const StationOffer& o) { return o.merchant == targetOffer->merchant && o.remainingStock > 0; });
    if (!anyLeft && !freeUpgrade) {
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
        activeStation_->lastFeedback = "请先领取 1 件免费遗物，再离开遗物仓";
        return {false, activeStation_->lastFeedback};
    }
    const int nodeId = activeStation_->nodeId;
    completed_[nodeId] = true;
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
    const MapNodeKind nodeKind = nodes_[nodeId].kind;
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

    completed_[nodeId] = true;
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
    auto tier = nodes_[nodeId].layer == 1 ? RewardTier::FirstBattle : RewardTier::NormalBattle;
    if (nodeKind == MapNodeKind::Elite) {
        ++elitesWon_;
        lastRewardGold_ = kEliteCombatGold;
        tier = RewardTier::EliteBattle;
        if (newRelicsAcquired_ < kMaxNewRelics) {
            const auto dropped = rollRelicRewards(1);
            if (!dropped.empty() && addRelic(dropped.front())) {
                ++newRelicsAcquired_;
                lastRewardRelicId_ = dropped.front();
            }
        }
        if (!lastRewardRelicId_) lastRewardGold_ += kRelicCompensation;
    } else {
        lastRewardGold_ = kNormalCombatGold;
    }
    gold_ += lastRewardGold_;
    goldEarnedTotal_ += lastRewardGold_;
    rewardChoices_ = drawRewards(config_.character, registry_, rng_, tier);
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
    return findNode(nodeId) && completed_[nodeId];
}

bool AdventureRun::isNodeMissed(int nodeId) const {
    return findNode(nodeId) && missed_[nodeId] && !completed_[nodeId];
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
            .maxHp = 42,
            .ai = std::make_unique<ComplianceSentinelAI>(std::array<int, 3>{10, 9, 12}),
            .archetypeId = "compliance_sentinel",
        });
        break;
    case EncounterKind::CacheHermitCrabSolo:
        engine.addEnemy(EnemySetup{
            .name = "缓存寄居蟹",
            .maxHp = 44,
            .ai = std::make_unique<CacheHermitCrabAI>(7, 7, 13),
            .archetypeId = "cache_hermit_crab",
        });
        break;
    case EncounterKind::RetryJellyfishSolo:
        engine.addEnemy(EnemySetup{
            .name = "重试水母",
            .maxHp = 41,
            .ai = std::make_unique<RetryJellyfishAI>(std::array<int, 3>{6, 10, 16}, 0),
            .archetypeId = "retry_jellyfish",
        });
        break;
    case EncounterKind::ConcurrentOperatorSolo:
        engine.addEnemy(EnemySetup{
            .name = "并发接线员",
            .maxHp = 48,
            .ai = std::make_unique<ConcurrentOperatorAI>(6, 2, 6, 9, 0),
            .archetypeId = "concurrent_operator",
        });
        break;
    case EncounterKind::ArchiveDestroyerSolo:
        engine.addEnemy(EnemySetup{
            .name = "古籍毁灭者",
            .maxHp = 46,
            .ai = std::make_unique<ArchiveDestroyerAI>(9, 6, 17, 1),
            .archetypeId = "archive_destroyer",
        });
        break;
    case EncounterKind::ComputeMonopolistElite:
        engine.addEnemy(EnemySetup{
            .name = "算力垄断者",
            .maxHp = 90,
            .ai = std::make_unique<ComputeMonopolistAI>(),
            .archetypeId = "compute_monopolist",
        });
        break;
    case EncounterKind::SecurityParanoidElite:
        engine.addEnemy(EnemySetup{
            .name = "安全偏执狂",
            .maxHp = 86,
            .ai = std::make_unique<SecurityParanoidAI>(),
            .archetypeId = "security_paranoid",
        });
        break;
    case EncounterKind::HotPatchDuo: {
        // Beneficiary acts before supporter.
        const ActorId jellyId = engine.addEnemy(EnemySetup{
            .name = "重试水母",
            .maxHp = 34,
            .ai = std::make_unique<RetryJellyfishAI>(std::array<int, 3>{6, 9, 13}, 0),
            .archetypeId = "retry_jellyfish",
        });
        engine.addEnemy(EnemySetup{
            .name = "补丁章鱼",
            .maxHp = 22,
            .ai = std::make_unique<PatchOctopusAI>(jellyId, 7, 6, 7),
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
            .maxHp = 36,
            .ai = std::make_unique<CacheHermitCrabAI>(6, 6, 11),
            .archetypeId = "cache_hermit_crab",
        });
        engine.addEnemy(EnemySetup{
            .name = "合规审查哨兵",
            .maxHp = 22,
            .ai = std::make_unique<ComplianceSentinelAI>(5),
            .archetypeId = "compliance_sentinel",
        });
        break;
    case EncounterKind::TwinsTrainersElite: {
        // Discriminator acts before Generator (supporter).
        auto discAi = std::make_unique<TwinsDiscriminatorAI>();
        auto* discPtr = discAi.get();
        const ActorId discId = engine.addEnemy(EnemySetup{
            .name = "判别器",
            .maxHp = 50,
            .ai = std::move(discAi),
            .archetypeId = "twins_discriminator",
        });
        const ActorId genId = engine.addEnemy(EnemySetup{
            .name = "生成器",
            .maxHp = 46,
            .ai = std::make_unique<TwinsGeneratorAI>(discId),
            .archetypeId = "twins_generator",
        });
        discPtr->setPartnerId(genId);
        break;
    }
    case EncounterKind::BanEnforcerSolo:
        engine.addEnemy(EnemySetup{
            .name = "封号卫士",
            .maxHp = 64,
            .ai = std::make_unique<BanEnforcerAI>(10, 17),
            .archetypeId = "ban_enforcer",
        });
        break;
    case EncounterKind::RetryPoolDuo:
        engine.addEnemy(EnemySetup{
            .name = "重试水母甲",
            .maxHp = 34,
            .ai = std::make_unique<RetryJellyfishAI>(std::array<int, 3>{4, 7, 10}, 0),
            .archetypeId = "retry_jellyfish",
        });
        engine.addEnemy(EnemySetup{
            .name = "重试水母乙",
            .maxHp = 32,
            .ai = std::make_unique<RetryJellyfishAI>(std::array<int, 3>{8, 10, 5}, 0),
            .archetypeId = "retry_jellyfish",
        });
        break;
    case EncounterKind::BanGuardDuo: {
        const ActorId enforcerId = engine.addEnemy(EnemySetup{
            .name = "封号卫士",
            .maxHp = 44,
            .ai = std::make_unique<BanEnforcerAI>(9, 15),
            .archetypeId = "ban_enforcer",
        });
        engine.addEnemy(EnemySetup{
            .name = "补丁章鱼",
            .maxHp = 26,
            .ai = std::make_unique<PatchOctopusAI>(enforcerId, 8, 7, 8),
            .archetypeId = "patch_octopus",
        });
        break;
    }
    case EncounterKind::DestroyerOperatorDuo:
        engine.addEnemy(EnemySetup{
            .name = "古籍毁灭者",
            .maxHp = 37,
            .ai = std::make_unique<ArchiveDestroyerAI>(7, 5, 11, 1),
            .archetypeId = "archive_destroyer",
        });
        engine.addEnemy(EnemySetup{
            .name = "并发接线员",
            .maxHp = 34,
            .ai = std::make_unique<ConcurrentOperatorAI>(5, 1, 3, 8, 2),
            .archetypeId = "concurrent_operator",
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

} // namespace spire::game
