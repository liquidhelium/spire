#include "spire/game/battle/BattleEvent.hpp"

#include "spire/game/battle/BattleEngine.hpp"

#include <algorithm>
#include <sstream>

namespace spire::game {

namespace {
// Keep the wire/debug text ASCII even when a display name is embedded in detail.
std::string debugText(const std::string& text) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : text) {
        if (c < 0x80) out += static_cast<char>(c);
        else { out += "\\x"; out += hex[c >> 4]; out += hex[c & 15]; }
    }
    return out;
}

const char* intentDisplay(const BattleEvent& event) {
    if (std::any_of(event.detail.begin(), event.detail.end(), [](unsigned char c) { return c >= 0x80; }))
        return event.detail.c_str();
    return event.flag || event.detail == "Attack" ? "攻击" : "行动";
}
} // namespace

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
        oss << " card=" << debugText(event.cardDefId);
    }
    switch (event.type) {
    case BattleEventType::DamageDealt:
        oss << " raw=" << event.value
            << " blocked=" << event.secondaryValue
            << " hpLost=" << event.tertiaryValue
            << (event.flag ? " piercing" : event.damageKind == DamageKind::Effect ? " effect" : "");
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
        oss << " (" << debugText(event.detail) << ")";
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
    case PowerRemoved: out << actor(e.sourceId) << "的能力牌「" << card() << "」生效，移出本场战斗"; break;
    case CardUpgraded: out << actor(e.sourceId) << "将手牌升级为「" << card() << "」"; break;
    case CardCopied: out << actor(e.sourceId) << "将「" << card() << "」的复制放入弃牌堆"; break;
    case CardMoved:
        out << actor(e.targetId) << "：「" << card() << "」从" << toDisplayName(e.fromPile) << "移至" << toDisplayName(e.toPile);
        break;
    case DamageDealt:
        out << actor(e.sourceId) << "对" << actor(e.targetId) << "造成 " << e.value << (e.flag ? " 点穿透伤害" : e.damageKind == DamageKind::Effect ? " 点效果伤害" : " 点伤害")
            << "（格挡 " << e.secondaryValue << "，失去生命 " << e.tertiaryValue << "）";
        break;
    case BlockGained: out << actor(e.sourceId) << "使" << actor(e.targetId) << "获得 " << e.value << " 点护盾"; break;
    case BlockCleared: out << actor(e.targetId) << "清除 " << e.value << " 点护盾"; break;
    case StatusApplied: out << actor(e.sourceId) << "向" << actor(e.targetId) << "施加 " << e.value << " 层" << toDisplayName(e.status); break;
    case StatusTriggered: out << actor(e.targetId) << "触发" << toDisplayName(e.status) << "（" << e.value << " 层）"; break;
    case StatusDecayed: out << actor(e.targetId) << "的" << toDisplayName(e.status) << "衰减，剩余 " << e.secondaryValue << " 层"; break;
    case RelicTriggered:
        out << actor(e.sourceId) << "触发遗物";
        if (!e.detail.empty()) {
            out << "「" << e.detail << "」";
        }
        if (e.value != 0) {
            out << "（" << e.value << "）";
        }
        break;
    case PassiveTriggered: out << actor(e.sourceId) << "触发被动效果"; break;
    case EnemyIntentUpdated:
    case EnemyActed:
        out << actor(e.sourceId) << (e.type == EnemyActed ? "行动：" : "更新意图：")
            << intentDisplay(e) << "（基础值 " << e.value << "）";
        if (e.targetId != kInvalidActorId) out << "，目标：" << actor(e.targetId);
        break;
    case ActorDied: out << actor(e.targetId) << "已阵亡"; break;
    case CommandRejected: out << "操作被拒绝：" << toDisplayName(e.error); break;
    }
    return out.str();
}

} // namespace spire::game
