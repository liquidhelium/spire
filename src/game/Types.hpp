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

} // namespace spire::game
