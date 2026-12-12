#include "spire/game/run/Adventure.hpp"

#include "spire/game/battle/Action.hpp"

#include <algorithm>
#include <array>
#include <sstream>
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

std::vector<MapNode> buildAct1Map() {
    return {
        MapNode{
            .id = 0,
            .row = 0,
            .col = 0,
            .title = "1. 起始遭遇",
            .subtitle = "巡逻兵 (22 血, 6 攻)",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::CultistSolo,
            .nextNodes = {1, 2},
        },
        MapNode{
            .id = 1,
            .row = 1,
            .col = 0,
            .title = "2A. 上路·双小怪",
            .subtitle = "两名巡逻兵 (各 16 血, 4 攻)",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::GoblinDuo,
            .nextNodes = {3},
        },
        MapNode{
            .id = 2,
            .row = 1,
            .col = 1,
            .title = "2B. 下路·狂暴怪",
            .subtitle = "狂暴怪 (24 血, 半血 5->12)",
            .kind = MapNodeKind::Combat,
            .encounter = EncounterKind::BruteSolo,
            .nextNodes = {3},
        },
        MapNode{
            .id = 3,
            .row = 2,
            .col = 0,
            .title = "3. 第一章首领",
            .subtitle = "守关首领 (40 血, 半血 7->11)",
            .kind = MapNodeKind::Boss,
            .encounter = EncounterKind::Act1Boss,
            .nextNodes = {},
        },
    };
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
    const ActorId targetId = firstLivingPlayerId(engine);
    if (static_cast<std::int64_t>(self.hp) * 2 <= static_cast<std::int64_t>(self.maxHp)) {
        return EnemyIntent{enragedLabel_, enragedDamage_, true, targetId};
    }
    return EnemyIntent{normalLabel_, normalDamage_, true, targetId};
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
        return nodes_.empty() ? std::vector<int>{} : std::vector<int>{0};
    }
    const int prev = *lastCompletedNodeId_;
    if (prev < 0 || static_cast<std::size_t>(prev) >= nodes_.size()) {
        return {};
    }
    return nodes_[static_cast<std::size_t>(prev)].nextNodes;
}

bool AdventureRun::canEnterNode(int nodeId) const {
    if (phase_ != RunPhase::ChoosingNode) {
        return false;
    }
    if (nodeId < 0 || static_cast<std::size_t>(nodeId) >= nodes_.size()) {
        return false;
    }
    const auto avail = availableNextNodes();
    return std::find(avail.begin(), avail.end(), nodeId) != avail.end();
}

BattleEngine* AdventureRun::enterNode(int nodeId) {
    if (!canEnterNode(nodeId)) {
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
    populateEncounter(*engine, nodes_[static_cast<std::size_t>(nodeId)].encounter);

    const CommandResult started = engine->startBattle();
    if (!started.ok) {
        return nullptr;
    }

    activeBattle_ = std::move(engine);
    activeNodeId_ = nodeId;
    phase_ = RunPhase::InBattle;
    return activeBattle_.get();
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
    activeNodeId_.reset();
    activeBattle_.reset();

    if (battlePhase == BattlePhase::Defeat || hp_ <= 0) {
        hp_ = 0;
        phase_ = RunPhase::Defeat;
        rewardChoices_.clear();
        return true;
    }

    completed_[static_cast<std::size_t>(nodeId)] = true;
    lastCompletedNodeId_ = nodeId;

    if (nodes_[static_cast<std::size_t>(nodeId)].kind == MapNodeKind::Boss) {
        phase_ = RunPhase::Victory;
        rewardChoices_.clear();
        return true;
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
    if (nodeId < 0 || static_cast<std::size_t>(nodeId) >= completed_.size()) {
        return false;
    }
    return completed_[static_cast<std::size_t>(nodeId)];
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
    const std::size_t idx = static_cast<std::size_t>(*activeNodeId_);
    return idx < nodes_.size() ? nodes_[idx].title : "";
}

bool AdventureRun::isActiveNodeBoss() const {
    if (!activeNodeId_.has_value()) {
        return false;
    }
    const std::size_t idx = static_cast<std::size_t>(*activeNodeId_);
    return idx < nodes_.size() && nodes_[idx].kind == MapNodeKind::Boss;
}

void AdventureRun::populateEncounter(BattleEngine& engine, EncounterKind encounter) const {
    switch (encounter) {
    case EncounterKind::CultistSolo:
        engine.addEnemy(EnemySetup{
            .name = "巡逻兵",
            .maxHp = 22,
            .ai = std::make_unique<BasicAttackEnemyAI>(6, "攻击"),
        });
        break;
    case EncounterKind::GoblinDuo:
        engine.addEnemy(EnemySetup{
            .name = "巡逻兵甲",
            .maxHp = 16,
            .ai = std::make_unique<BasicAttackEnemyAI>(4, "攻击"),
        });
        engine.addEnemy(EnemySetup{
            .name = "巡逻兵乙",
            .maxHp = 16,
            .ai = std::make_unique<BasicAttackEnemyAI>(4, "攻击"),
        });
        break;
    case EncounterKind::BruteSolo:
        engine.addEnemy(EnemySetup{
            .name = "狂暴怪",
            .maxHp = 24,
            .ai = std::make_unique<ReactiveBruteAI>(5, 12, "轻击", "狂暴重击"),
        });
        break;
    case EncounterKind::Act1Boss:
        engine.addEnemy(EnemySetup{
            .name = "守关首领",
            .maxHp = 40,
            .ai = std::make_unique<ReactiveBruteAI>(7, 11, "重击", "猛击"),
        });
        break;
    }
}

void AdventureRun::rollRewardChoices() {
    rewardChoices_ = drawRewards(config_.character, registry_, rng_);
}

} // namespace spire::game
