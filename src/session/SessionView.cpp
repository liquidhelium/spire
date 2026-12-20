#include "spire/session/GameSession.hpp"
#include "spire/game/battle/BattleEngine.hpp"
#include "spire/game/battle/Card.hpp"

#include <algorithm>
#include <sstream>

namespace spire::session {

std::string_view toString(SessionError error) {
    switch (error) {
    case SessionError::None:return "无";
    case SessionError::WrongPhase:return "当前阶段不允许该操作";
    case SessionError::PlayerNotReady:return "玩家尚未准备";
    case SessionError::PlayerBusy:return "玩家正在处理另一项请求";
    case SessionError::InvalidRequest:return "无效请求";
    case SessionError::UnknownEncounter:return "未知遭遇";
    case SessionError::ReentrancyNotAllowed:return "结算中，请稍后操作";
    case SessionError::InvalidPlayer:return "无效的玩家";
    case SessionError::PlayerDead:return "该玩家已阵亡";
    case SessionError::PlayerAlreadyEndedTurn:return "该玩家已结束回合";
    case SessionError::CardNotInHand:return "该卡牌不在手牌中";
    case SessionError::CardNotOwnedByPlayer:return "该卡牌不属于当前玩家";
    case SessionError::NotEnoughEnergy:return "能量不足";
    case SessionError::MissingTarget:return "未选择目标";
    case SessionError::UnexpectedTarget:return "该卡牌不需要指定目标";
    case SessionError::InvalidTarget:return "无效的目标";
    case SessionError::TargetDead:return "目标已阵亡";
    case SessionError::TargetWrongTeam:return "目标阵营不合法";
    case SessionError::PendingSelectionRequired:return "请先完成选牌操作";
    case SessionError::NoPendingSelection:return "当前没有待完成的选牌";
    case SessionError::InvalidSelection:return "无效的选牌目标";
    case SessionError::NotPlayerTurn:return "当前不是玩家回合";
    case SessionError::BattleNotActive:return "战斗未在进行中";
    case SessionError::StationActionRejected:return "站点操作不可执行";
    }
    return "未知错误";
}

SessionError sessionError(game::CommandError error) {
    switch (error) {
    case game::CommandError::None:return SessionError::None;
    case game::CommandError::ReentrancyNotAllowed:return SessionError::ReentrancyNotAllowed;
    case game::CommandError::InvalidPlayer:return SessionError::InvalidPlayer;
    case game::CommandError::PlayerDead:return SessionError::PlayerDead;
    case game::CommandError::PlayerAlreadyEndedTurn:return SessionError::PlayerAlreadyEndedTurn;
    case game::CommandError::CardNotInHand:return SessionError::CardNotInHand;
    case game::CommandError::CardNotOwnedByPlayer:return SessionError::CardNotOwnedByPlayer;
    case game::CommandError::NotEnoughEnergy:return SessionError::NotEnoughEnergy;
    case game::CommandError::MissingTarget:return SessionError::MissingTarget;
    case game::CommandError::UnexpectedTarget:return SessionError::UnexpectedTarget;
    case game::CommandError::InvalidTarget:return SessionError::InvalidTarget;
    case game::CommandError::TargetDead:return SessionError::TargetDead;
    case game::CommandError::TargetWrongTeam:return SessionError::TargetWrongTeam;
    case game::CommandError::PendingSelectionRequired:return SessionError::PendingSelectionRequired;
    case game::CommandError::NoPendingSelection:return SessionError::NoPendingSelection;
    case game::CommandError::InvalidSelection:return SessionError::InvalidSelection;
    case game::CommandError::NotPlayerTurn:return SessionError::NotPlayerTurn;
    case game::CommandError::BattleNotActive:return SessionError::BattleNotActive;
    }
    return SessionError::InvalidRequest;
}

const EnemyView* findEnemy(const GameSnapshot& snapshot, ActorId id) {
    for (const auto& enemy : snapshot.enemies) if (enemy.id == id) return &enemy;
    return nullptr;
}

PageRange pageRange(std::size_t count, std::size_t pageSize, std::size_t page) {
    if (!count || !pageSize) return {1, 0, 0};
    const auto last = (count - 1) / pageSize;
    const auto start = std::min(page, last) * pageSize;
    return {last + 1, start, std::min(pageSize, count - start)};
}

std::string_view selectionTitle(game::SelectionKind kind) {
    switch (kind) {
    case game::SelectionKind::ExhaustHand: return "选择一张手牌量化（消耗）";
    case game::SelectionKind::UpgradeHand: return "选择一张手牌升级至本场战斗结束";
    case game::SelectionKind::RecoverDiscard: return "选择一张弃牌放到抽牌堆顶";
    }
    return "请选择一张卡牌";
}

std::string formatBattleEvent(const game::BattleEvent& event, const GameSnapshot& snapshot) {
    const auto actor = [&](ActorId id) -> std::string {
        for (const auto& p : snapshot.battlePlayers) if (p.id == id) return p.name;
        if (const auto* e = findEnemy(snapshot,id)) return e->name;
        return "未知角色";
    };
    static const game::CardRegistry registry = game::CardRegistry::createOfficialRegistry();
    const auto card = [&]() -> std::string_view {
        if (const auto* def = registry.find(event.cardDefId)) return def->name;
        return event.cardDefId;
    };
    std::ostringstream out;
    using enum game::BattleEventType;
    switch (event.type) {
    case BattleStarted:out<<"战斗开始";break;
    case BattleEnded:out<<(event.flag?"战斗胜利":"战斗失败");break;
    case TurnStarted:out<<(event.detail=="PlayerTurn"?"玩家回合开始":"敌方回合开始");break;
    case TurnEnded:out<<(event.detail=="PlayerTurn"?"玩家回合结束":"敌方回合结束");break;
    case PlayerEndedTurn:out<<actor(event.sourceId)<<"结束行动";break;
    case EnergyChanged:out<<actor(event.targetId)<<"能量变化 "<<std::showpos<<event.value<<std::noshowpos<<"，剩余 "<<event.secondaryValue;break;
    case DeckShuffled:out<<actor(event.targetId)<<"重新洗牌（"<<event.value<<" 张）";break;
    case CardDrawn:out<<actor(event.targetId)<<"抽到「"<<card()<<"」";break;
    case HandFull:out<<actor(event.targetId)<<"手牌已满";break;
    case CardPlayed:out<<actor(event.sourceId)<<"打出「"<<card()<<"」";break;
    case CardMoved:out<<actor(event.targetId)<<"：「"<<card()<<"」从"<<game::toDisplayName(event.fromPile)<<"移至"<<game::toDisplayName(event.toPile);break;
    case PowerRemoved:out<<actor(event.sourceId)<<"的能力牌「"<<card()<<"」生效，移出本场战斗";break;
    case CardUpgraded:out<<actor(event.sourceId)<<"将手牌升级为「"<<card()<<"」";break;
    case CardCopied:out<<actor(event.sourceId)<<"将「"<<card()<<"」的复制放入弃牌堆";break;
    case DamageDealt:out<<actor(event.sourceId)<<"对"<<actor(event.targetId)<<"造成 "<<event.value<<" 点伤害（格挡 "<<event.secondaryValue<<"，失去生命 "<<event.tertiaryValue<<"）";break;
    case BlockGained:out<<actor(event.targetId)<<"获得 "<<event.value<<" 点护盾";break;
    case BlockCleared:out<<actor(event.targetId)<<"清除 "<<event.value<<" 点护盾";break;
    case StatusApplied:out<<actor(event.targetId)<<"获得 "<<event.value<<" 层"<<game::toDisplayName(event.status);break;
    case StatusTriggered:out<<actor(event.targetId)<<"触发"<<game::toDisplayName(event.status)<<"（"<<event.value<<" 层）";break;
    case StatusDecayed:out<<actor(event.targetId)<<"的"<<game::toDisplayName(event.status)<<"衰减";break;
    case RelicTriggered:
        out << actor(event.sourceId) << "触发遗物";
        if (!event.detail.empty()) out << "「" << event.detail << "」";
        if (event.value > 0) out << "（" << event.value << "）";
        break;
    case PassiveTriggered:out<<actor(event.sourceId)<<"触发被动效果";break;
    case EnemyIntentUpdated:out<<actor(event.sourceId)<<"更新意图："<<event.detail;break;
    case EnemyActed:out<<actor(event.sourceId)<<"行动："<<event.detail;break;
    case ActorDied:out<<actor(event.targetId)<<"已阵亡";break;
    case CommandRejected:out<<"操作被拒绝："<<game::toDisplayName(event.error);break;
    }
    return out.str();
}

std::vector<CardView> deckCards(const GameSnapshot& snapshot) {
    const auto registry = game::CardRegistry::createOfficialRegistry();
    std::vector<CardView> cards;
    for (const auto& id : snapshot.players.empty()?std::vector<std::string>{}:snapshot.players.front().deckIds) {
        if (const auto* def=registry.find(id)) cards.push_back({.definitionId=def->id,.name=def->name,.description=def->description,.type=def->type,.target=def->target,.cost=def->cost,.isXCost=def->isXCost,.rarity=def->rarity,.pool=def->pool,.artPath=def->artPath});
    }
    return cards;
}

std::string formatDeck(const GameSnapshot& snapshot) {
    std::vector<std::pair<std::string,int>> counts;
    for (const auto& id : snapshot.players.empty()?std::vector<std::string>{}:snapshot.players.front().deckIds) {
        if (auto it=std::ranges::find(counts,id,&std::pair<std::string,int>::first);it!=counts.end()) ++it->second; else counts.emplace_back(id,1);
    }
    const auto registry = game::CardRegistry::createOfficialRegistry();
    std::ostringstream out;
    for (std::size_t i=0;i<counts.size();++i) { if(i)out<<"、"; if(const auto* def=registry.find(counts[i].first))out<<def->name;else out<<counts[i].first; out<<" ×"<<counts[i].second; }
    return out.str();
}
} // namespace spire::session
