#include "game/BattleEvent.hpp"

#include "game/BattleEngine.hpp"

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

std::string formatEventDisplay(const BattleEvent& e, const BattleEngine& engine) {
    const auto actor = [&](ActorId id) -> std::string {
        if (const auto* a = engine.findActor(id); a && !a->name.empty()) {
            return a->name;
        }
        return id == kInvalidActorId ? "未知角色" : "未知角色#" + std::to_string(id);
    };
    const auto card = [&]() -> std::string {
        if (const auto* def = engine.findCardDefinition(e.cardDefId); def && !def->name.empty()) {
            return def->name;
        }
        return e.cardUid == kInvalidCardInstanceId ? "未知卡牌" : "未知卡牌#" + std::to_string(e.cardUid);
    };
    std::ostringstream out;
    if (e.round > 0) {
        out << "第" << e.round << "回合：";
    }
    using enum BattleEventType;
    switch (e.type) {
    case BattleStarted: out << "战斗开始"; break;
    case BattleEnded: out << (e.flag ? "战斗胜利" : "战斗失败"); break;
    case TurnStarted:
    case TurnEnded:
        out << (e.detail == "PlayerTurn" ? "玩家回合" : e.detail == "EnemyTurn" ? "敌方回合" : "回合")
            << (e.type == TurnStarted ? "开始" : "结束");
        break;
    case PlayerEndedTurn: out << actor(e.sourceId) << "结束行动"; break;
    case EnergyChanged: out << actor(e.targetId) << "能量变化 " << std::showpos << e.value << std::noshowpos << "，剩余 " << e.secondaryValue; break;
    case DeckShuffled: out << actor(e.targetId) << "重新洗牌（" << e.value << " 张）"; break;
    case CardDrawn: out << actor(e.targetId) << "抽到「" << card() << "」"; break;
    case HandFull: out << actor(e.targetId) << "手牌已满（" << e.value << " 张）"; break;
    case CardPlayed:
        out << actor(e.sourceId) << "打出「" << card() << "」";
        if (e.targetId != kInvalidActorId) out << "，目标：" << actor(e.targetId);
        break;
    case CardMoved:
        out << actor(e.targetId) << "：「" << card() << "」从" << toDisplayName(e.fromPile) << "移至" << toDisplayName(e.toPile);
        break;
    case DamageDealt:
        out << actor(e.sourceId) << "对" << actor(e.targetId) << "造成 " << e.value << (e.flag ? " 点穿透伤害" : " 点伤害")
            << "（格挡 " << e.secondaryValue << "，失去生命 " << e.tertiaryValue << "）";
        break;
    case BlockGained: out << actor(e.sourceId) << "使" << actor(e.targetId) << "获得 " << e.value << " 点护盾"; break;
    case BlockCleared: out << actor(e.targetId) << "清除 " << e.value << " 点护盾"; break;
    case StatusApplied: out << actor(e.sourceId) << "向" << actor(e.targetId) << "施加 " << e.value << " 层" << toDisplayName(e.status); break;
    case StatusTriggered: out << actor(e.targetId) << "触发" << toDisplayName(e.status) << "（" << e.value << " 层）"; break;
    case StatusDecayed: out << actor(e.targetId) << "的" << toDisplayName(e.status) << "衰减，剩余 " << e.secondaryValue << " 层"; break;
    case RelicTriggered: out << actor(e.sourceId) << "触发遗物"; break;
    case PassiveTriggered: out << actor(e.sourceId) << "触发被动效果"; break;
    case EnemyIntentUpdated:
    case EnemyActed:
        out << actor(e.sourceId) << (e.type == EnemyActed ? "行动：" : "更新意图：")
            << (e.detail.empty() || e.detail == "Attack" ? "攻击" : e.detail) << "（基础值 " << e.value << "）";
        if (e.targetId != kInvalidActorId) out << "，目标：" << actor(e.targetId);
        break;
    case ActorDied: out << actor(e.targetId) << "已阵亡"; break;
    case CommandRejected: out << "操作被拒绝：" << toDisplayName(e.error); break;
    }
    return out.str();
}

} // namespace spire::game
