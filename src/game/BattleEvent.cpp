#include "game/BattleEvent.hpp"

#include <sstream>

namespace spire::game {

std::string formatEvent(const BattleEvent& event) {
    std::ostringstream oss;
    oss << "[R" << event.round << "][" << toString(event.type) << "]";
    if (event.sourceId != kInvalidActorId) {
        oss << " src=" << event.sourceId;
    }
    if (event.targetId != kInvalidActorId) {
        oss << " dst=" << event.targetId;
    }
    if (event.cardUid != kInvalidCardInstanceId) {
        oss << " cardUid=" << event.cardUid;
    }
    if (!event.cardDefId.empty()) {
        oss << " card=" << event.cardDefId;
    }
    switch (event.type) {
    case BattleEventType::DamageDealt:
        oss << " raw=" << event.value
            << " blocked=" << event.secondaryValue
            << " hpLost=" << event.tertiaryValue
            << (event.flag ? " piercing" : "");
        break;
    case BattleEventType::CardMoved:
        oss << " " << toString(event.fromPile) << "->" << toString(event.toPile);
        break;
    case BattleEventType::StatusApplied:
    case BattleEventType::StatusTriggered:
    case BattleEventType::StatusDecayed:
        oss << " status=" << toString(event.status) << " val=" << event.value;
        break;
    case BattleEventType::BattleEnded:
        oss << (event.flag ? " Victory" : " Defeat");
        break;
    case BattleEventType::CommandRejected:
        oss << " err=" << toString(event.error);
        break;
    default:
        if (event.value != 0) {
            oss << " val=" << event.value;
        }
        break;
    }
    if (!event.detail.empty()) {
        oss << " (" << event.detail << ")";
    }
    return oss.str();
}

} // namespace spire::game
