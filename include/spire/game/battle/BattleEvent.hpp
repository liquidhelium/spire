#pragma once

#include "spire/game/battle/Types.hpp"

#include <string>

namespace spire::game {

class BattleEngine;

enum class BattleEventType {
    BattleStarted,
    BattleEnded,
    TurnStarted,
    TurnEnded,
    PlayerEndedTurn,
    EnergyChanged,
    DeckShuffled,
    CardDrawn,
    HandFull,
    CardPlayed,
    CardMoved,
    PowerRemoved,
    CardUpgraded,
    CardCopied,
    DamageDealt,
    BlockGained,
    BlockCleared,
    StatusApplied,
    StatusTriggered,
    StatusDecayed,
    RelicTriggered,
    PassiveTriggered,
    EnemyIntentUpdated,
    EnemyActed,
    ActorDied,
    CommandRejected,
};

[[nodiscard]] constexpr const char* toString(BattleEventType type) {
    switch (type) {
    case BattleEventType::BattleStarted:
        return "BattleStarted";
    case BattleEventType::BattleEnded:
        return "BattleEnded";
    case BattleEventType::TurnStarted:
        return "TurnStarted";
    case BattleEventType::TurnEnded:
        return "TurnEnded";
    case BattleEventType::PlayerEndedTurn:
        return "PlayerEndedTurn";
    case BattleEventType::EnergyChanged:
        return "EnergyChanged";
    case BattleEventType::DeckShuffled:
        return "DeckShuffled";
    case BattleEventType::CardDrawn:
        return "CardDrawn";
    case BattleEventType::HandFull:
        return "HandFull";
    case BattleEventType::CardPlayed:
        return "CardPlayed";
    case BattleEventType::PowerRemoved: return "PowerRemoved";
    case BattleEventType::CardUpgraded: return "CardUpgraded";
    case BattleEventType::CardCopied: return "CardCopied";
    case BattleEventType::CardMoved:
        return "CardMoved";
    case BattleEventType::DamageDealt:
        return "DamageDealt";
    case BattleEventType::BlockGained:
        return "BlockGained";
    case BattleEventType::BlockCleared:
        return "BlockCleared";
    case BattleEventType::StatusApplied:
        return "StatusApplied";
    case BattleEventType::StatusTriggered:
        return "StatusTriggered";
    case BattleEventType::StatusDecayed:
        return "StatusDecayed";
    case BattleEventType::RelicTriggered:
        return "RelicTriggered";
    case BattleEventType::PassiveTriggered:
        return "PassiveTriggered";
    case BattleEventType::EnemyIntentUpdated:
        return "EnemyIntentUpdated";
    case BattleEventType::EnemyActed:
        return "EnemyActed";
    case BattleEventType::ActorDied:
        return "ActorDied";
    case BattleEventType::CommandRejected:
        return "CommandRejected";
    }
    return "Unknown";
}

struct BattleEvent {
    BattleEventType type = BattleEventType::BattleStarted;
    int round = 0;
    ActorId sourceId = kInvalidActorId;
    ActorId targetId = kInvalidActorId;
    CardInstanceId cardUid = kInvalidCardInstanceId;
    std::string cardDefId;
    PileType fromPile = PileType::Draw;
    PileType toPile = PileType::Draw;
    StatusType status = StatusType::Poison;
    DamageKind damageKind = DamageKind::Attack;
    int value = 0;
    int secondaryValue = 0;
    int tertiaryValue = 0;
    bool flag = false;
    CommandError error = CommandError::None;
    std::string detail;
};

[[nodiscard]] std::string formatEvent(const BattleEvent& event);
[[nodiscard]] std::string formatEventDisplay(const BattleEvent& event, const BattleEngine& engine);

} // namespace spire::game
