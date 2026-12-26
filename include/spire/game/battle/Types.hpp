#pragma once

#include <cstdint>
#include <limits>
#include <stdexcept>

namespace spire::game {

using ActorId = std::uint32_t;
inline constexpr ActorId kInvalidActorId = 0;

using CardInstanceId = std::uint64_t;
inline constexpr CardInstanceId kInvalidCardInstanceId = 0;

enum class Team {
    Player,
    Enemy,
};

enum class CardType {
    Attack,
    Skill,
    Power,
    Status,
    Curse,
};

enum class CardDisposition : std::uint8_t { Discard, Exhaust, Power };

enum class TargetType {
    None,
    Self,
    SingleEnemy,
    AllEnemies,
    SingleAlly,
    AllAllies,
};

[[nodiscard]] constexpr bool requiresExplicitTarget(TargetType type) {
    return type == TargetType::SingleEnemy || type == TargetType::SingleAlly;
}

enum class PileType {
    Draw,
    Hand,
    Discard,
    Exhaust,
};

enum class StatusType {
    Poison,
    RetainBlock,
    Strength,
    Weak,
    Vulnerable,
    StrengthPerTurn,
    PoisonAllEnemiesPerTurn,
    ThornsThisTurn,
    WeightLeak,
    BlockOnExhaust,
};

enum class BattlePhase {
    NotStarted,
    PlayerTurn,
    EnemyTurn,
    Victory,
    Defeat,
};

enum class TriggerTiming {
    OnBattleStart,
    OnTurnStart,
    OnCardPlayed,
    OnAfterDamageTaken,
    OnBlockGained,
    OnStatusApplied,
    OnTurnEnd,
    OnCardExhausted,
    OnBattleEnd,
};

enum class CommandError {
    None,
    BattleNotActive,
    NotPlayerTurn,
    InvalidPlayer,
    PlayerDead,
    PlayerAlreadyEndedTurn,
    CardNotInHand,
    CardNotOwnedByPlayer,
    NotEnoughEnergy,
    MissingTarget,
    UnexpectedTarget,
    InvalidTarget,
    TargetDead,
    TargetWrongTeam,
    ReentrancyNotAllowed,
    PendingSelectionRequired,
    NoPendingSelection,
    InvalidSelection,
};

[[nodiscard]] constexpr const char* toString(Team team) {
    switch (team) {
    case Team::Player:
        return "Player";
    case Team::Enemy:
        return "Enemy";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toString(CardType type) {
    switch (type) {
    case CardType::Attack:
        return "Attack";
    case CardType::Skill:
        return "Skill";
    case CardType::Power:
        return "Power";
    case CardType::Status:
        return "Status";
    case CardType::Curse:
        return "Curse";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toString(TargetType type) {
    switch (type) {
    case TargetType::None:
        return "None";
    case TargetType::Self:
        return "Self";
    case TargetType::SingleEnemy:
        return "SingleEnemy";
    case TargetType::AllEnemies:
        return "AllEnemies";
    case TargetType::SingleAlly:
        return "SingleAlly";
    case TargetType::AllAllies:
        return "AllAllies";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toString(PileType pile) {
    switch (pile) {
    case PileType::Draw:
        return "Draw";
    case PileType::Hand:
        return "Hand";
    case PileType::Discard:
        return "Discard";
    case PileType::Exhaust:
        return "Exhaust";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toString(StatusType status) {
    switch (status) {
    case StatusType::Poison:
        return "Poison";
    case StatusType::RetainBlock:
        return "RetainBlock";
    case StatusType::Strength:
        return "Strength";
    case StatusType::Weak:
        return "Weak";
    case StatusType::Vulnerable:
        return "Vulnerable";
    case StatusType::StrengthPerTurn: return "StrengthPerTurn";
    case StatusType::PoisonAllEnemiesPerTurn: return "PoisonAllEnemiesPerTurn";
    case StatusType::ThornsThisTurn: return "ThornsThisTurn";
    case StatusType::WeightLeak: return "WeightLeak";
    case StatusType::BlockOnExhaust: return "BlockOnExhaust";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toString(BattlePhase phase) {
    switch (phase) {
    case BattlePhase::NotStarted:
        return "NotStarted";
    case BattlePhase::PlayerTurn:
        return "PlayerTurn";
    case BattlePhase::EnemyTurn:
        return "EnemyTurn";
    case BattlePhase::Victory:
        return "Victory";
    case BattlePhase::Defeat:
        return "Defeat";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toString(TriggerTiming timing) {
    switch (timing) {
    case TriggerTiming::OnBattleStart:
        return "OnBattleStart";
    case TriggerTiming::OnTurnStart:
        return "OnTurnStart";
    case TriggerTiming::OnCardPlayed:
        return "OnCardPlayed";
    case TriggerTiming::OnAfterDamageTaken:
        return "OnAfterDamageTaken";
    case TriggerTiming::OnBlockGained:
        return "OnBlockGained";
    case TriggerTiming::OnStatusApplied:
        return "OnStatusApplied";
    case TriggerTiming::OnTurnEnd:
        return "OnTurnEnd";
    case TriggerTiming::OnCardExhausted: return "OnCardExhausted";
    case TriggerTiming::OnBattleEnd: return "OnBattleEnd";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toString(CommandError error) {
    switch (error) {
    case CommandError::None:
        return "None";
    case CommandError::BattleNotActive:
        return "BattleNotActive";
    case CommandError::NotPlayerTurn:
        return "NotPlayerTurn";
    case CommandError::InvalidPlayer:
        return "InvalidPlayer";
    case CommandError::PlayerDead:
        return "PlayerDead";
    case CommandError::PlayerAlreadyEndedTurn:
        return "PlayerAlreadyEndedTurn";
    case CommandError::CardNotInHand:
        return "CardNotInHand";
    case CommandError::CardNotOwnedByPlayer:
        return "CardNotOwnedByPlayer";
    case CommandError::NotEnoughEnergy:
        return "NotEnoughEnergy";
    case CommandError::MissingTarget:
        return "MissingTarget";
    case CommandError::UnexpectedTarget:
        return "UnexpectedTarget";
    case CommandError::InvalidTarget:
        return "InvalidTarget";
    case CommandError::TargetDead:
        return "TargetDead";
    case CommandError::TargetWrongTeam:
        return "TargetWrongTeam";
    case CommandError::ReentrancyNotAllowed:
        return "ReentrancyNotAllowed";
    case CommandError::PendingSelectionRequired: return "PendingSelectionRequired";
    case CommandError::NoPendingSelection: return "NoPendingSelection";
    case CommandError::InvalidSelection: return "InvalidSelection";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toDisplayName(CardType type) {
    switch (type) {
    case CardType::Attack:
        return "攻击";
    case CardType::Skill:
        return "技能";
    case CardType::Power:
        return "能力";
    case CardType::Status:
        return "状态";
    case CardType::Curse:
        return "诅咒";
    }
    return "未知";
}

[[nodiscard]] constexpr const char* toDisplayName(TargetType type) {
    switch (type) {
    case TargetType::None:
        return "无目标";
    case TargetType::Self:
        return "自身";
    case TargetType::SingleEnemy:
        return "单体敌人";
    case TargetType::AllEnemies:
        return "全体敌人";
    case TargetType::SingleAlly:
        return "单体队友";
    case TargetType::AllAllies:
        return "全体队友";
    }
    return "未知";
}

[[nodiscard]] constexpr const char* toDisplayName(PileType pile) {
    switch (pile) {
    case PileType::Draw:
        return "抽牌堆";
    case PileType::Hand:
        return "手牌";
    case PileType::Discard:
        return "弃牌堆";
    case PileType::Exhaust:
        return "量化堆";
    }
    return "未知";
}

[[nodiscard]] constexpr const char* toDisplayName(StatusType status) {
    switch (status) {
    case StatusType::Poison:
        return "幻觉";
    case StatusType::RetainBlock:
        return "保留护盾";
    case StatusType::Strength:
        return "算力";
    case StatusType::Weak:
        return "虚弱";
    case StatusType::Vulnerable:
        return "易伤";
    case StatusType::StrengthPerTurn: return "每回合算力";
    case StatusType::PoisonAllEnemiesPerTurn: return "每回合群体幻觉";
    case StatusType::ThornsThisTurn: return "反向代理";
    case StatusType::WeightLeak: return "权重泄露";
    case StatusType::BlockOnExhaust: return "量化护盾";
    }
    return "未知";
}

[[nodiscard]] constexpr const char* toDisplayName(BattlePhase phase) {
    switch (phase) {
    case BattlePhase::NotStarted:
        return "未开始";
    case BattlePhase::PlayerTurn:
        return "玩家回合";
    case BattlePhase::EnemyTurn:
        return "敌方回合";
    case BattlePhase::Victory:
        return "胜利";
    case BattlePhase::Defeat:
        return "战败";
    }
    return "未知";
}

[[nodiscard]] constexpr const char* toDisplayName(CommandError error) {
    switch (error) {
    case CommandError::None:
        return "无";
    case CommandError::BattleNotActive:
        return "战斗未在进行中";
    case CommandError::NotPlayerTurn:
        return "当前不是玩家回合";
    case CommandError::InvalidPlayer:
        return "无效的玩家";
    case CommandError::PlayerDead:
        return "该玩家已阵亡";
    case CommandError::PlayerAlreadyEndedTurn:
        return "该玩家已结束回合";
    case CommandError::CardNotInHand:
        return "该卡牌不在手牌中";
    case CommandError::CardNotOwnedByPlayer:
        return "该卡牌不属于当前玩家";
    case CommandError::NotEnoughEnergy:
        return "能量不足";
    case CommandError::MissingTarget:
        return "未选择目标";
    case CommandError::UnexpectedTarget:
        return "该卡牌不需要指定目标";
    case CommandError::InvalidTarget:
        return "无效的目标";
    case CommandError::TargetDead:
        return "目标已阵亡";
    case CommandError::TargetWrongTeam:
        return "目标阵营不合法";
    case CommandError::ReentrancyNotAllowed:
        return "结算中，请稍后操作";
    case CommandError::PendingSelectionRequired: return "请先完成选牌操作";
    case CommandError::NoPendingSelection: return "当前没有待完成的选牌";
    case CommandError::InvalidSelection: return "无效的选牌目标";
    }
    return "未知错误";
}

enum class CardRarity { Starter, Common, Uncommon, Rare };

[[nodiscard]] constexpr const char* toString(CardRarity value) {
    switch (value) {
    case CardRarity::Starter: return "Starter";
    case CardRarity::Common: return "Common";
    case CardRarity::Uncommon: return "Uncommon";
    case CardRarity::Rare: return "Rare";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toDisplayName(CardRarity value) {
    switch (value) {
    case CardRarity::Starter: return "初始";
    case CardRarity::Common: return "普通";
    case CardRarity::Uncommon: return "罕见";
    case CardRarity::Rare: return "稀有";
    }
    return "未知";
}

enum class CardPool { BigFatFish, SmallFatFish, Shared };

[[nodiscard]] constexpr const char* toString(CardPool value) {
    switch (value) {
    case CardPool::BigFatFish: return "BigFatFish";
    case CardPool::SmallFatFish: return "SmallFatFish";
    case CardPool::Shared: return "Shared";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toDisplayName(CardPool value) {
    switch (value) {
    case CardPool::BigFatFish: return "大肥鱼";
    case CardPool::SmallFatFish: return "小肥鱼";
    case CardPool::Shared: return "共用";
    }
    return "未知";
}

enum class CharacterId { BigFatFish, SmallFatFish };

struct CharacterProfile {
    int maxHp;
    const char* signatureCard;
    const char* starterRelic;
    int maxEnergy = 3;
    int drawPerTurn = 5;
};

[[nodiscard]] constexpr CharacterProfile characterProfile(CharacterId id) {
    switch (id) {
    case CharacterId::BigFatFish: return {80, "prompt_jailbreak", "auto_backup"};
    case CharacterId::SmallFatFish: return {70, "data_poisoning", "preload_cache"};
    }
    throw std::invalid_argument("Unknown character");
}

[[nodiscard]] constexpr const char* toString(CharacterId value) {
    switch (value) {
    case CharacterId::BigFatFish: return "BigFatFish";
    case CharacterId::SmallFatFish: return "SmallFatFish";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toDisplayName(CharacterId value) {
    switch (value) {
    case CharacterId::BigFatFish: return "大肥鱼";
    case CharacterId::SmallFatFish: return "小肥鱼";
    }
    return "未知";
}

[[nodiscard]] constexpr const char* toDisplayName(TriggerTiming value) {
    switch (value) {
    case TriggerTiming::OnBattleStart: return "战斗开始";
    case TriggerTiming::OnTurnStart: return "回合开始";
    case TriggerTiming::OnCardPlayed: return "打出卡牌";
    case TriggerTiming::OnAfterDamageTaken: return "受到伤害";
    case TriggerTiming::OnBlockGained: return "获得护盾";
    case TriggerTiming::OnStatusApplied: return "施加状态";
    case TriggerTiming::OnTurnEnd: return "回合结束";
    case TriggerTiming::OnCardExhausted: return "量化卡牌";
    case TriggerTiming::OnBattleEnd: return "战斗结束";
    }
    return "未知";
}

[[nodiscard]] constexpr int clampAmount(std::int64_t n) {
    constexpr auto limit = std::numeric_limits<int>::max();
    return n < 0 ? 0 : n > limit ? limit : static_cast<int>(n);
}

struct StatusEntry {
    StatusType type = StatusType::Poison;
    int stacks = 0;
};

enum class EnemyIntentKind {
    Attack,
    HeavyAttack,
    Defend,
    AttackDefend,
    AllyDefend,
    Charge,
    Stun,
    Buff,
    Debuff,
    Rage,
};

enum class SelectionKind { ExhaustHand, UpgradeHand, RecoverDiscard };

enum class DamagePattern { Fixed, CurrentBlock, RepeatIfPoisoned, EnergyRounds };
enum class DamageKind { Attack, Effect, Piercing };

} // namespace spire::game
