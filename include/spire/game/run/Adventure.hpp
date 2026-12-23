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
#include <string_view>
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
    Elite,
    Campfire,
    SupplyVault,
    Boss,
};

enum class EncounterKind {
    None,
    ComplianceSentinelSolo,
    CacheHermitCrabSolo,
    RetryJellyfishSolo,
    ConcurrentOperatorSolo,
    ArchiveDestroyerSolo,
    ComputeMonopolistElite,
    SecurityParanoidElite,
    HotPatchDuo,
    DoubleSentinelDuo,
    PatrolSquadDuo,
    TwinsTrainersElite,
    BanEnforcerSolo,
    RetryPoolDuo,
    BossDario,
    BanGuardDuo,
    DestroyerOperatorDuo,
};

enum class MerchantPreset {
    DefaultDoubaoCenter,
    LegacyV7RandomCenter,
};

enum class MerchantId {
    None,
    Doubao,
    WhiteDragon,
    CatGirl,
    BothVault,
};

enum class CampfireState {
    Undecided,
    Traded,
    Rested,
};

enum class OfferKind {
    Card,
    Relic,
    BananaBox,
    RemoveCard,
    UpgradeCard,
};

enum class RewardTier { FirstBattle, NormalBattle, EliteBattle };

enum class RunPhase {
    ChoosingNode,
    InBattle,
    ChoosingReward,
    AtCampfire,
    AtSupplyVault,
    Victory,
    Defeat,
};

[[nodiscard]] constexpr const char* toString(RunPhase phase) {
    switch (phase) {
    case RunPhase::ChoosingNode: return "ChoosingNode";
    case RunPhase::InBattle: return "InBattle";
    case RunPhase::ChoosingReward: return "ChoosingReward";
    case RunPhase::AtCampfire: return "AtCampfire";
    case RunPhase::AtSupplyVault: return "AtSupplyVault";
    case RunPhase::Victory: return "Victory";
    case RunPhase::Defeat: return "Defeat";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toDisplayName(MapNodeKind kind) {
    switch (kind) {
    case MapNodeKind::Combat: return "普通战斗";
    case MapNodeKind::Elite: return "精英战斗";
    case MapNodeKind::Campfire: return "营火站点";
    case MapNodeKind::SupplyVault: return "遗物补给仓";
    case MapNodeKind::Boss: return "首领战斗";
    }
    return "未知";
}

[[nodiscard]] constexpr const char* toDisplayName(MerchantId merchant) {
    switch (merchant) {
    case MerchantId::None: return "无";
    case MerchantId::Doubao: return "红围巾豆包";
    case MerchantId::WhiteDragon: return "GPT 白龙娘";
    case MerchantId::CatGirl: return "Gemini 猫娘";
    case MerchantId::BothVault: return "白龙娘 & 猫娘";
    }
    return "未知";
}

[[nodiscard]] constexpr const char* toStableId(MerchantId merchant) {
    switch (merchant) {
    case MerchantId::None: return "none";
    case MerchantId::Doubao: return "merchant_doubao";
    case MerchantId::WhiteDragon: return "merchant_white_dragon";
    case MerchantId::CatGirl: return "merchant_cat_girl";
    case MerchantId::BothVault: return "merchant_both_vault";
    }
    return "none";
}

struct MapNode {
    int id = 0;
    int row = 0;   // 0-based layer (layer - 1)
    int layer = 1; // 1..11
    int col = 0;   // -2..+2
    std::string title;
    std::string subtitle;
    std::string enemiesSummary;
    std::string rewardSummary;
    MapNodeKind kind = MapNodeKind::Combat;
    EncounterKind encounter = EncounterKind::None;
    MerchantId merchant = MerchantId::None;
    std::vector<int> nextNodes;
};

struct StationOffer {
    std::string offerId;
    OfferKind kind = OfferKind::Card;
    MerchantId merchant = MerchantId::None;
    std::string targetId;
    std::string title;
    std::string description;
    int price = 0;
    int remainingStock = 1;
};

struct StationState {
    int nodeId = -1;
    std::string title;
    bool isVault = false;
    MerchantId primaryMerchant = MerchantId::None;
    CampfireState campfireState = CampfireState::Undecided;
    std::vector<std::string> freeRelicChoices;
    std::vector<StationOffer> offers;
    std::string lastFeedback;
    std::string lastMerchantClip;
    MerchantId lastMerchantSpeaker = MerchantId::None;
};

struct StationCommandResult {
    bool ok = false;
    std::string message;
};

struct AdventureConfig {
    CharacterId character = CharacterId::BigFatFish;
    std::uint64_t seed = 2026ULL;
    std::optional<int> startingHp;
    std::optional<std::vector<std::string>> customStarterDeckIds = std::nullopt;
    std::optional<std::vector<std::string>> customStarterRelicIds = std::nullopt;
    MerchantPreset merchantPreset = MerchantPreset::DefaultDoubaoCenter;
};

[[nodiscard]] constexpr int characterMaxHp(CharacterId id) { return id == CharacterId::BigFatFish ? 80 : 70; }
[[nodiscard]] constexpr int characterCampfireHeal(CharacterId id) { return id == CharacterId::BigFatFish ? 24 : 21; }
[[nodiscard]] std::vector<std::string> starterDeck(CharacterId id);
[[nodiscard]] const std::vector<std::string>& rewardPool(CharacterId id);
[[nodiscard]] std::vector<std::string> drawRewards(CharacterId id, const CardRegistry& registry,
                                                   std::mt19937_64& rng, RewardTier tier = RewardTier::NormalBattle);
[[nodiscard]] std::string formatDeckSummary(const CardRegistry& registry,
                                            const std::vector<std::string>& deckIds,
                                            std::size_t entriesPerLine = 0);

[[nodiscard]] std::vector<MapNode> buildAct1Map();
[[nodiscard]] std::vector<std::vector<int>> enumerateAct1Routes();

class AdventureRun {
public:
    static constexpr int kMaxPaidRelics = 1;
    static constexpr int kMaxNewRelics = 3;
    static constexpr int kNormalCombatGold = 20;
    static constexpr int kEliteCombatGold = 35;
    static constexpr int kRelicCompensation = 40;

    explicit AdventureRun(AdventureConfig config);
    AdventureRun(const AdventureRun&) = delete;
    AdventureRun& operator=(const AdventureRun&) = delete;
    AdventureRun(AdventureRun&&) = delete;
    AdventureRun& operator=(AdventureRun&&) = delete;

    [[nodiscard]] std::vector<int> availableNextNodes() const;
    [[nodiscard]] bool canEnterNode(int nodeId) const;
    [[nodiscard]] bool enterNodeStationOrBattle(int nodeId);
    [[nodiscard]] BattleEngine* enterNode(int nodeId);
    [[nodiscard]] BattleEngine* activeBattle() { return activeBattle_.get(); }
    [[nodiscard]] const BattleEngine* activeBattle() const { return activeBattle_.get(); }
    bool finishActiveBattle();
    bool finishBattle(const BattleEngine& finishedEngine);
    bool selectRewardCard(std::size_t choiceIndex);
    bool skipReward();

    // Campfire & Supply Vault commands
    StationCommandResult claimFreeRelic(std::string_view relicId);
    StationCommandResult buyOffer(std::string_view offerId, std::optional<std::size_t> deckIndex = std::nullopt);
    StationCommandResult restAtCampfire();
    StationCommandResult leaveStation();

    [[nodiscard]] bool canBuyOffer(const StationOffer& offer, std::string* reasonOut = nullptr) const;
    [[nodiscard]] bool canRestAtCampfire(std::string* reasonOut = nullptr) const;
    [[nodiscard]] std::vector<std::size_t> eligibleDeckIndices(OfferKind kind) const;

    [[nodiscard]] RunPhase phase() const { return phase_; }
    [[nodiscard]] int hp() const { return hp_; }
    [[nodiscard]] int maxHp() const { return maxHp_; }
    [[nodiscard]] int gold() const { return gold_; }
    [[nodiscard]] int paidRelicsPurchased() const { return paidRelicsPurchased_; }
    [[nodiscard]] int newRelicsAcquired() const { return newRelicsAcquired_; }
    [[nodiscard]] int cardRemovedCount() const { return cardRemovedCount_; }
    [[nodiscard]] int lastRewardGold() const { return lastRewardGold_; }
    [[nodiscard]] const std::optional<std::string>& lastRewardRelicId() const { return lastRewardRelicId_; }
    [[nodiscard]] const std::optional<StationState>& activeStation() const { return activeStation_; }
    [[nodiscard]] const std::vector<int>& visitedPath() const { return visitedPath_; }
    [[nodiscard]] int battlesWon() const { return battlesWon_; }
    [[nodiscard]] int elitesWon() const { return elitesWon_; }
    [[nodiscard]] int goldEarnedTotal() const { return goldEarnedTotal_; }
    [[nodiscard]] int goldSpentTotal() const { return goldSpentTotal_; }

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
    [[nodiscard]] const MapNode* findNode(int nodeId) const;
    [[nodiscard]] bool isNodeCompleted(int nodeId) const;
    [[nodiscard]] bool isNodeMissed(int nodeId) const;
    [[nodiscard]] int completedNodeCount() const;
    [[nodiscard]] std::optional<int> activeNodeId() const { return activeNodeId_; }
    [[nodiscard]] std::string activeNodeTitle() const;
    [[nodiscard]] bool isActiveNodeBoss() const;
    [[nodiscard]] const std::vector<std::string>& rewardChoices() const { return rewardChoices_; }

    // Test & diagnostics helper: populate any official encounter into an engine
    static void populateEncounter(BattleEngine& engine, EncounterKind encounter);

private:
    [[nodiscard]] std::optional<std::size_t> findNodeIndex(int nodeId) const;
    void assignMerchants();
    void openStation(const MapNode& node);
    void populateStationOffers(StationState& station, const MapNode& node);

    AdventureConfig config_;
    CardRegistry registry_;
    RelicRegistry relicRegistry_;
    std::mt19937_64 rng_;
    std::vector<MapNode> nodes_;
    std::vector<bool> completed_;
    std::vector<int> visitedPath_;
    std::optional<int> activeNodeId_;
    std::optional<int> lastCompletedNodeId_;
    RunPhase phase_ = RunPhase::ChoosingNode;
    int hp_ = 80;
    int maxHp_ = 80;
    int gold_ = 0;
    int paidRelicsPurchased_ = 0;
    int newRelicsAcquired_ = 0;
    int cardRemovedCount_ = 0;
    int lastRewardGold_ = 0;
    std::optional<std::string> lastRewardRelicId_;
    int battleIndex_ = 0;
    int battlesWon_ = 0;
    int elitesWon_ = 0;
    int goldEarnedTotal_ = 0;
    int goldSpentTotal_ = 0;
    std::vector<std::string> masterDeck_;
    std::vector<std::string> relicIds_;
    std::vector<std::string> rewardChoices_;
    std::optional<StationState> activeStation_;
    std::unique_ptr<BattleEngine> activeBattle_;
};

} // namespace spire::game
