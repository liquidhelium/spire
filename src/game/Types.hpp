#pragma once

#include <cstdint>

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
        return "消耗堆";
    }
    return "未知";
}

[[nodiscard]] constexpr const char* toDisplayName(StatusType status) {
    switch (status) {
    case StatusType::Poison:
        return "中毒";
    case StatusType::RetainBlock:
        return "保留护盾";
    case StatusType::Strength:
        return "力量";
    case StatusType::Weak:
        return "虚弱";
    case StatusType::Vulnerable:
        return "易伤";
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
    }
    return "未知错误";
}

} // namespace spire::game
