#pragma once

namespace spire::game {

enum class MapNodeKind {
    Combat,
    Elite,
    Campfire,
    SupplyVault,
    Boss,
    Unknown, // Unvisited, concealed room in the player's map view.
};

inline constexpr int kAct1BossLayer = 16;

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
    case MapNodeKind::Unknown: return "未知节点";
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

} // namespace spire::game
