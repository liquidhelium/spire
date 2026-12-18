#include "spire/session/LocalGameSession.hpp"
#include "spire/game/battle/Action.hpp"

#include <algorithm>
#include <utility>

namespace spire::session {

std::vector<CardView> battleCardViews(const std::vector<game::CardInstance>& cards, const game::BattleEngine& engine) {
    std::vector<CardView> result;
    for (const auto& card : cards) {
        if (!card.def) continue;
        const auto* player = engine.findPlayer(card.ownerId);
        result.push_back({.uid=card.uid,.ownerId=card.ownerId,.definitionId=card.def->id,.name=card.def->name,
            .description=game::formatCardDescription(*card.def,engine,card.ownerId,std::nullopt),.type=card.def->type,
            .target=card.def->target,.cost=card.effectiveCost(),.isXCost=card.def->isXCost,
            .affordable=player&&(card.def->isXCost||player->energy>=card.effectiveCost()),.rarity=card.def->rarity,
            .pool=card.def->pool,.artPath=card.def->artPath});
        const auto preview = [&](ActorId id) {
            result.back().targetPreviews.push_back({id, game::formatCardDescription(*card.def, engine, card.ownerId, id)});
        };
        if (card.def->target == game::TargetType::SingleEnemy) {
            for (const auto& enemy : engine.enemies()) if (enemy.isAlive()) preview(enemy.id);
        } else if (card.def->target == game::TargetType::SingleAlly) {
            for (const auto& ally : engine.players()) if (ally.isAlive()) preview(ally.id);
        } else if (card.def->target == game::TargetType::Self && player && player->isAlive()) {
            preview(card.ownerId);
        }
    }
    return result;
}

namespace {
CardView rewardView(const std::string& id, const game::CardRegistry& registry) {
    const auto* def=registry.find(id);
    return def?CardView{.definitionId=def->id,.name=def->name,.description=def->description,.type=def->type,.target=def->target,.cost=def->cost,.isXCost=def->isXCost,.rarity=def->rarity,.pool=def->pool,.artPath=def->artPath}:CardView{.definitionId=id,.name=id};
}

game::PlayerSetup makePlayer(const PlayerSetupView& view) {
    return {.name=view.name,.maxHp=view.maxHp,.maxEnergy=view.maxEnergy,.drawPerTurn=view.drawPerTurn,.starterDeckIds=view.deckIds};
}

} // namespace

LocalGameSession::LocalGameSession():registry_(game::CardRegistry::createOfficialRegistry()){}

RequestContext LocalGameSession::nextContext(ActorId playerId) {
    const auto id = nextRequestId_++;
    return {id, id, current_.scopeId, playerId};
}

void LocalGameSession::submit(RequestContext context, Request request) {
    if (inRequest_) { pending_.push_back({context,false,SessionError::ReentrancyNotAllowed,"结算中，请稍后操作",current_}); return; }
    struct Guard{bool& f;Guard(bool& v):f(v){f=true;}~Guard(){f=false;}} guard{inRequest_};
    const auto previousBattle = battleId_;
    const auto start = currentBattle() ? currentBattle()->eventLog().size() : 0;
    const auto pendingBefore = pending_.size();
    std::visit([this,&context](auto& command){process(context,command);},request);
    current_ = makeSnapshot(previousBattle == battleId_ ? start : 0);
    if (pending_.size() > pendingBefore && pending_.back().context.id==context.id) pending_.back().snapshot=current_;
    else pending_.push_back({context,true,SessionError::None,{},current_});
}

void LocalGameSession::process(RequestContext,StartAdventure start) {
    game::AdventureConfig cfg{start.character,start.seed,std::nullopt,start.customDeck};
    adventure_=std::make_unique<game::AdventureRun>(std::move(cfg));
    battle_.reset(); openingPlayers_.clear(); battleId_.clear();
    seed_=start.seed;playerIds_={1};++revision_;
}

void LocalGameSession::process(RequestContext,StartBattle start) {
    seed_=start.seed;adventure_.reset();battle_=std::make_unique<game::BattleEngine>(registry_,seed_);
    start.player.id = battle_->addPlayer(makePlayer(start.player));
    playerIds_ = {start.player.id};
    openingPlayers_ = {start.player};
    battleId_ = "battle-" + std::to_string(++battleNumber_);
    battle_->addEnemy({"狂暴怪",24,std::make_unique<game::ReactiveBruteAI>()});battle_->startBattle();++revision_;
}

void LocalGameSession::process(RequestContext,StartCoopBattle start) {
    seed_=start.seed;adventure_.reset();battle_=std::make_unique<game::BattleEngine>(registry_,seed_);
    playerIds_.clear();
    for (auto& player : start.players) {
        player.id = battle_->addPlayer(makePlayer(player));
        playerIds_.push_back(player.id);
    }
    openingPlayers_.assign(start.players.begin(), start.players.end());
    battleId_ = "battle-" + std::to_string(++battleNumber_);
    battle_->addEnemy({"巡逻兵",30,std::make_unique<game::BasicAttackEnemyAI>(7,"攻击")});
    battle_->addEnemy({"狂暴怪",24,std::make_unique<game::ReactiveBruteAI>()});battle_->startBattle();++revision_;
}

void LocalGameSession::process(RequestContext c,PlayCard p) {
    auto* battle=adventure_?adventure_->activeBattle():battle_.get();
    if(!battle){fail(c,SessionError::WrongPhase,"当前没有战斗");return;}
    auto r=battle->submitPlayCard({c.playerId,p.cardUid,p.targetId});if(!r.ok)fail(c,sessionError(r.error),r.debugMessage);else ++revision_;
}
void LocalGameSession::process(RequestContext c,EndTurn) {
    auto* battle=adventure_?adventure_->activeBattle():battle_.get();
    if(!battle){fail(c,SessionError::WrongPhase,"当前没有战斗");return;}
    auto r=battle->submitEndTurn({c.playerId});if(!r.ok)fail(c,sessionError(r.error),r.debugMessage);else ++revision_;
}
void LocalGameSession::process(RequestContext c,SelectCard s) {
    auto* battle=adventure_?adventure_->activeBattle():battle_.get();
    if(!battle){fail(c,SessionError::WrongPhase,"当前没有战斗");return;}
    auto r=battle->submitCardSelection({c.playerId,s.cardUid});if(!r.ok)fail(c,sessionError(r.error),r.debugMessage);else ++revision_;
}
void LocalGameSession::process(RequestContext c,EnterNode n) {
    if(!adventure_){fail(c,SessionError::WrongPhase,"当前没有冒险");return;}
    if(adventure_->phase()==game::RunPhase::InBattle&&adventure_->activeNodeId()==n.nodeId){++revision_;return;}
    if(!adventure_->enterNode(n.nodeId)){fail(c,SessionError::WrongPhase,"该节点当前不可进入");return;}
    const auto& hero = adventure_->activeBattle()->players().front();
    openingPlayers_ = {{hero.id, hero.name, adventure_->config().character, hero.maxHp,
                        hero.maxEnergy, hero.drawPerTurn, adventure_->masterDeck()}};
    playerIds_ = {hero.id};
    battleId_ = "battle-" + std::to_string(++battleNumber_);
    ++revision_;
}
void LocalGameSession::process(RequestContext c,ContinueAfterBattle) { if(!adventure_||!adventure_->finishActiveBattle()){fail(c,SessionError::WrongPhase,"战斗尚未结束");return;} battleId_.clear(); openingPlayers_.clear(); ++revision_; }
void LocalGameSession::process(RequestContext c,SelectReward r) { if(!adventure_||!adventure_->selectRewardCard(r.choice)){fail(c,SessionError::WrongPhase,"当前不能选择该奖励");return;} ++revision_; }
void LocalGameSession::process(RequestContext c,SkipReward) { if(!adventure_||!adventure_->skipReward()){fail(c,SessionError::WrongPhase,"当前不能跳过奖励");return;} ++revision_; }
void LocalGameSession::process(RequestContext c,RestartAdventure r) { if(!adventure_){fail(c,SessionError::WrongPhase,"当前没有冒险");return;} auto cfg=adventure_->config();cfg.seed=r.seed;adventure_=std::make_unique<game::AdventureRun>(cfg);seed_=r.seed;battleId_.clear();openingPlayers_.clear();++revision_; }

void LocalGameSession::fail(RequestContext c,SessionError e,std::string m) { pending_.push_back({c,false,e,std::move(m),current_}); }

GameSnapshot LocalGameSession::makeSnapshot(std::size_t start) const {
    GameSnapshot r;
    r.revision = revision_;
    r.connection=ConnectionState::Connected;r.seed=seed_;r.controlledPlayers=playerIds_;
    if(adventure_){
        r.mode=GameMode::SoloAdventure;r.phase=adventure_->phase();r.heroHp=adventure_->hp();r.heroMaxHp=adventure_->maxHp();
        r.completedNodes=adventure_->completedNodeCount();r.heroName=adventure_->heroName();
        r.players.push_back({1,r.heroName,adventure_->config().character,adventure_->maxHp(),3,5,adventure_->masterDeck()});
        for(const auto& n:adventure_->nodes())r.mapNodes.push_back({n.id,n.row,n.col,n.title,n.subtitle,n.kind,n.nextNodes,adventure_->canEnterNode(n.id),adventure_->isNodeCompleted(n.id),adventure_->phase()==game::RunPhase::InBattle&&adventure_->activeNodeId()==n.id});
        for(const auto& id:adventure_->rewardChoices())r.rewards.push_back(rewardView(id,adventure_->registry()));
        r.scopeId="adventure:"+std::to_string(seed_);
    }else if(battle_){r.mode=GameMode::StandaloneBattle;r.phase=game::RunPhase::InBattle;r.scopeId="battle:"+std::to_string(seed_);}
    if(const auto* e=currentBattle()){
        r.battleId = battleId_;
        r.battlePlayers = openingPlayers_;
        r.round=e->round();r.battlePhase=e->phase();
        for(const auto& p:e->players()){
            r.playerStatuses.push_back(p.statuses);
            r.hp.push_back(p.hp);r.maxHp.push_back(p.maxHp);r.energy.push_back(p.energy);r.maxEnergy.push_back(p.maxEnergy);r.playerBlocks.push_back(p.block);r.endedTurn.push_back(p.endedTurn);
            r.drawCounts.push_back(p.deck.drawPile().size());r.exhaustCounts.push_back(p.deck.exhaustPile().size());
        }
        for(const auto& en:e->enemies())r.enemies.push_back({en.id,en.name,en.hp,en.maxHp,en.block,en.statuses,{en.intent.label,e->previewDamage(en.id,en.intent.preferredTargetId,en.intent.primaryValue,false),en.intent.isAttack,en.intent.preferredTargetId}});
        if(const auto& s=e->pendingSelection()){
            SelectionView v{s->playerId,s->kind,s->sourcePile,{}};
            if(const auto* p=e->findPlayer(s->playerId)){
                const auto& pile=s->sourcePile==game::PileType::Hand?p->deck.hand():p->deck.discardPile();
                v.candidates=battleCardViews(pile,*e);
                std::erase_if(v.candidates,[&s](const auto& c){return std::find(s->candidates.begin(),s->candidates.end(),c.uid)==s->candidates.end();});
            }
            r.selection=std::move(v);
        }
        for(const auto& id:r.controlledPlayers){if(const auto* p=e->findPlayer(id)){
            const auto hand=battleCardViews(p->deck.hand(),*e);r.hand.insert(r.hand.end(),hand.begin(),hand.end());
            const auto discard=battleCardViews(p->deck.discardPile(),*e);r.discard.insert(r.discard.end(),discard.begin(),discard.end());
        }}
        const auto& log = e->eventLog();
        start = std::min(start, log.size());
        r.eventBegin = start;
        r.eventEnd = log.size();
        r.events.assign(log.begin() + static_cast<std::ptrdiff_t>(start), log.end());
    }
    return r;
}

GameSnapshot LocalGameSession::snapshot()const{return makeSnapshot(0);}
std::vector<Update> LocalGameSession::drainUpdates(){return std::exchange(pending_,{});}
void LocalGameSession::disconnect(){adventure_.reset();battle_.reset();battleId_.clear();openingPlayers_.clear();pending_.clear();current_={};}
} // namespace spire::session
