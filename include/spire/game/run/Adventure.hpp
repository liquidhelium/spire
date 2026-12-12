#pragma once

#include "spire/game/battle/BattleEngine.hpp"
#include "spire/game/battle/Card.hpp"
#include "spire/game/battle/Combatant.hpp"
#include "spire/game/battle/Relic.hpp"

#include <cstdint>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <vector>

namespace spire::game {

class ReactiveBruteAI final : public IEnemyAI {
public:
    ReactiveBruteAI(int normalDamage = 5,
                    int enragedDamage = 12,
                    std::string normalLabel = "轻击",
                    std::string enragedLabel = "狂暴重击");

    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine,
                                           const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine,
                              EnemyState& self,
                              const EnemyIntent& intent) override;
    bool refreshIntentOnStateChange(const BattleEngine& engine,
                                    const EnemyState& self,
                                    EnemyIntent& intent) override;

private:
    int normalDamage_;
    int enragedDamage_;
    std::string normalLabel_;
    std::string enragedLabel_;
};

enum class MapNodeKind {
    Combat,
    Boss,
};

enum class EncounterKind {
    CultistSolo,
    GoblinDuo,
    BruteSolo,
    Act1Boss,
};

enum class RunPhase {
    ChoosingNode,
    InBattle,
    ChoosingReward,
    Victory,
    Defeat,
};

[[nodiscard]] constexpr const char* toString(RunPhase phase) {
    switch (phase) {
    case RunPhase::ChoosingNode:
        return "ChoosingNode";
    case RunPhase::InBattle:
        return "InBattle";
    case RunPhase::ChoosingReward:
        return "ChoosingReward";
    case RunPhase::Victory:
        return "Victory";
    case RunPhase::Defeat:
        return "Defeat";
    }
    return "Unknown";
}

struct MapNode {
    int id = 0;
    int row = 0;
    int col = 0;
    std::string title;
    std::string subtitle;
    MapNodeKind kind = MapNodeKind::Combat;
    EncounterKind encounter = EncounterKind::CultistSolo;
    std::vector<int> nextNodes;
};

struct AdventureConfig {
    CharacterId character = CharacterId::BigFatFish;
    std::uint64_t seed = 2026ULL;
    std::optional<int> startingHp;
    std::optional<std::vector<std::string>> customStarterDeckIds = std::nullopt;
    std::optional<std::vector<std::string>> customStarterRelicIds = std::nullopt;
};

[[nodiscard]] constexpr int characterMaxHp(CharacterId id) { return id == CharacterId::BigFatFish ? 80 : 70; }
[[nodiscard]] std::vector<std::string> starterDeck(CharacterId id);
[[nodiscard]] const std::vector<std::string>& rewardPool(CharacterId id);
[[nodiscard]] std::vector<std::string> drawRewards(CharacterId id, const CardRegistry& registry, std::mt19937_64& rng);
[[nodiscard]] std::string formatDeckSummary(const CardRegistry& registry,
                                            const std::vector<std::string>& deckIds,
                                            std::size_t entriesPerLine = 0);

class AdventureRun {
public:
    explicit AdventureRun(AdventureConfig config);
    AdventureRun(const AdventureRun&) = delete;
    AdventureRun& operator=(const AdventureRun&) = delete;
    AdventureRun(AdventureRun&&) = delete;
    AdventureRun& operator=(AdventureRun&&) = delete;

    [[nodiscard]] std::vector<int> availableNextNodes() const;
    [[nodiscard]] bool canEnterNode(int nodeId) const;
    [[nodiscard]] BattleEngine* enterNode(int nodeId);
    [[nodiscard]] BattleEngine* activeBattle() { return activeBattle_.get(); }
    [[nodiscard]] const BattleEngine* activeBattle() const { return activeBattle_.get(); }
    bool finishActiveBattle();
    bool finishBattle(const BattleEngine& finishedEngine);
    bool selectRewardCard(std::size_t choiceIndex);
    bool skipReward();

    [[nodiscard]] RunPhase phase() const { return phase_; }
    [[nodiscard]] int hp() const { return hp_; }
    [[nodiscard]] int maxHp() const { return maxHp_; }
    [[nodiscard]] const char* heroName() const { return toDisplayName(config_.character); }
    [[nodiscard]] const AdventureConfig& config() const { return config_; }
    [[nodiscard]] const CardRegistry& registry() const { return registry_; }
    [[nodiscard]] const RelicRegistry& relicRegistry() const { return relicRegistry_; }
    [[nodiscard]] const std::vector<std::string>& masterDeck() const { return masterDeck_; }
    [[nodiscard]] const std::vector<std::string>& relicIds() const { return relicIds_; }
    [[nodiscard]] bool hasRelic(std::string_view relicId) const;
    bool addRelic(std::string_view relicId);
    [[nodiscard]] std::vector<std::string> availableRewardRelics() const;
    [[nodiscard]] std::vector<std::string> rollRelicRewards(std::size_t count = 1);
    [[nodiscard]] const std::vector<MapNode>& nodes() const { return nodes_; }
    [[nodiscard]] bool isNodeCompleted(int nodeId) const;
    [[nodiscard]] int completedNodeCount() const;
    [[nodiscard]] std::optional<int> activeNodeId() const { return activeNodeId_; }
    [[nodiscard]] std::string activeNodeTitle() const;
    [[nodiscard]] bool isActiveNodeBoss() const;
    [[nodiscard]] const std::vector<std::string>& rewardChoices() const { return rewardChoices_; }

private:
    void populateEncounter(BattleEngine& engine, EncounterKind encounter) const;
    void rollRewardChoices();

    AdventureConfig config_;
    CardRegistry registry_;
    RelicRegistry relicRegistry_;
    std::mt19937_64 rng_;
    std::vector<MapNode> nodes_;
    std::vector<bool> completed_;
    std::optional<int> activeNodeId_;
    std::optional<int> lastCompletedNodeId_;
    RunPhase phase_ = RunPhase::ChoosingNode;
    int hp_ = 80;
    int maxHp_ = 80;
    int battleIndex_ = 0;
    std::vector<std::string> masterDeck_;
    std::vector<std::string> relicIds_;
    std::vector<std::string> rewardChoices_;
    std::unique_ptr<BattleEngine> activeBattle_;
};

} // namespace spire::game
