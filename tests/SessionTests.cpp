#include "scenes/BattleMotionPlan.hpp"
#include <cmath>
#include "spire/session/LocalGameSession.hpp"
#include "spire/net/RemoteGameSession.hpp"

#include <algorithm>
#include <array>
#include <utility>
#include <cstdint>
#include <iostream>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace {
using namespace spire;

void requireSession(bool condition,const char* message){if(!condition)throw std::runtime_error(message);}

std::vector<std::uint8_t> payload(const std::vector<std::uint8_t>& frame){
    net::FrameBuffer buffer;buffer.append(std::span(frame).first(frame.size()/2));requireSession(!buffer.next(),"partial frame decoded");
    buffer.append(std::span(frame).subspan(frame.size()/2));auto result=buffer.next();
    requireSession(result.has_value(),"complete frame missing");return std::move(*result);
}

class CaptureConnection final : public net::IConnection {
public:
    void send(std::span<const std::uint8_t> bytes)override{frames.emplace_back(bytes.begin(),bytes.end());}
    void close()override{open=false;}
    bool connected()const override{return open;}
    std::vector<std::vector<std::uint8_t>> frames;
    bool open=true;
};

int availableNode(const session::GameSnapshot& state) {
    const auto it = std::ranges::find_if(state.mapNodes, &session::MapNodeView::available);
    requireSession(it != state.mapNodes.end(), "no available node");
    return it->id;
}

bool sameMap(const session::GameSnapshot& a, const session::GameSnapshot& b) {
    return std::ranges::equal(a.mapNodes, b.mapNodes, [](const auto& x, const auto& y) {
        return x.id == y.id && x.layer == y.layer && x.row == y.row && x.col == y.col
            && x.nextNodes == y.nextNodes && x.kind == y.kind && x.merchant == y.merchant
            && x.title == y.title && x.subtitle == y.subtitle && x.enemiesSummary == y.enemiesSummary
            && x.rewardSummary == y.rewardSummary && x.available == y.available && x.completed == y.completed
            && x.inProgress == y.inProgress && x.missed == y.missed;
    });
}

void localAdventureUsesSessionCommands(){
    session::LocalGameSession session;
    session.submit({1,1,"",1},session::StartAdventure{game::CharacterId::SmallFatFish});
    auto updates=session.drainUpdates();requireSession(updates.size()==1&&updates[0].accepted,"adventure start rejected");
    const auto& map=updates.front().snapshot;
    session.submit({2,2,map.scopeId,1},session::EnterNode{availableNode(map)});
    auto snapshot=session.snapshot();
    requireSession(snapshot.phase==game::RunPhase::InBattle,"node did not start battle");
    requireSession(!snapshot.hand.empty()&&!snapshot.enemies.empty(),"battle view missing");
    requireSession(snapshot.battlePlayers.at(0).character==game::CharacterId::SmallFatFish,"adventure character missing");
    const auto& card = snapshot.hand.front();
    const auto target = card.target == game::TargetType::SingleEnemy ? std::optional{snapshot.enemies.front().id} : std::nullopt;
    session.submit({3,3,snapshot.scopeId,1},session::PlayCard{card.uid,target});
    requireSession(session.drainUpdates().back().accepted,"adventure card command rejected");
}

void coopSnapshotContainsBothHands(){
    session::LocalGameSession session;
    const std::array players{session::PlayerSetupView::forSeat(1, game::CharacterId::BigFatFish),
                             session::PlayerSetupView::forSeat(2, game::CharacterId::SmallFatFish)};
    session.submit({1,1,"",1},session::StartCoopBattle{players,7});
    const auto snapshot=session.snapshot();
    requireSession(std::count_if(snapshot.hand.begin(),snapshot.hand.end(),[](const auto& c){return c.ownerId==1;})==5,"P1 hand missing");
    requireSession(std::count_if(snapshot.hand.begin(),snapshot.hand.end(),[](const auto& c){return c.ownerId==2;})==7,
                   "preload cache did not grant P2 two extra cards");
    requireSession(snapshot.maxHp == std::vector<int>{80, 70}, "coop ignored character starting HP");
    for (const auto& p : players) session.submit(session.nextContext(p.id), session::EndTurn{});
    requireSession(session.snapshot().hand.size() == 10, "starter draw bonus repeated on turn two");
}

void coopSnapshotAllowsSameCharacter(){
    session::LocalGameSession session;
    const std::array players{session::PlayerSetupView::forSeat(1, game::CharacterId::SmallFatFish),
                             session::PlayerSetupView::forSeat(2, game::CharacterId::SmallFatFish)};
    session.submit({1,1,"",1},session::StartCoopBattle{players,8});
    const auto snapshot=session.snapshot();
    requireSession(snapshot.battlePlayers.size()==2
        &&snapshot.battlePlayers[0].character==game::CharacterId::SmallFatFish
        &&snapshot.battlePlayers[1].character==game::CharacterId::SmallFatFish,"duplicate coop character missing");
    for (const auto& p : players) {
        requireSession(std::ranges::count(snapshot.hand, p.id, &session::CardView::ownerId) == 7,
                       "same-character teammates must each receive their own relic bonus");
    }
}

bool nearMotionDelay(float actual,float expected){
    return std::abs(actual-expected)<0.001f;
}

game::BattleEvent motionEvent(game::BattleEventType type){
    game::BattleEvent event;event.type=type;return event;
}

void battleMotionPlanUsesOnlyNewPlayedCards(){
    session::GameSnapshot before;
    before.battlePlayers.push_back({.id=1});
    before.hand.push_back({.uid=10,.ownerId=1,.definitionId="token_strike",.type=game::CardType::Attack});
    before.hand.push_back({.uid=11,.ownerId=1,.definitionId="firewall+",.type=game::CardType::Skill});
    before.hand.push_back({.uid=12,.ownerId=1,.definitionId="shallow_thinking",.type=game::CardType::Skill});
    auto old=motionEvent(game::BattleEventType::CardPlayed);old.sourceId=1;old.cardUid=10;
    before.events.push_back(old);

    auto after=before;
    auto addPlayed=[&](game::CardInstanceId uid){
        auto event=motionEvent(game::BattleEventType::CardPlayed);event.sourceId=1;event.cardUid=uid;
        after.events.push_back(event);
    };
    addPlayed(10);addPlayed(11);addPlayed(12);

    before.eventEnd=before.events.size();
    after.eventEnd=after.events.size();
    const auto plan=battleui::motionPlan(before,after);
    requireSession(plan.size()==3,"motion plan included old card events");
    after.eventBegin=before.eventEnd;
    after.events.erase(after.events.begin(),after.events.begin()+static_cast<std::ptrdiff_t>(after.eventBegin));
    requireSession(battleui::motionPlan(before,after).size()==3,"delta omitted new card events");
    requireSession(battleui::motionPlan(after,after).empty(),"delta replayed old card events");
    requireSession(plan[0].id==1&&plan[0].pose==battleui::Pose::Attack&&nearMotionDelay(plan[0].delay,0.0f),"attack card pose missing");
    requireSession(plan[1].id==1&&plan[1].pose==battleui::Pose::Guard&&nearMotionDelay(plan[1].delay,0.34f),"firewall pose missing");
    requireSession(plan[2].id==1&&plan[2].pose==battleui::Pose::Skill&&nearMotionDelay(plan[2].delay,0.68f),"skill card pose missing");
}

void battleMotionPlanSpacesEnemiesAndPreservesMultiHits(){
    session::GameSnapshot before;
    before.battlePlayers.push_back({.id=1});
    auto after=before;

    auto enemyActed=[&](game::ActorId id){
        auto event=motionEvent(game::BattleEventType::EnemyActed);event.sourceId=id;event.flag=true;
        after.events.push_back(event);
    };
    auto damage=[&](game::ActorId source,game::ActorId target,int value,int blocked,int hpLost){
        auto event=motionEvent(game::BattleEventType::DamageDealt);
        event.sourceId=source;event.targetId=target;event.value=value;
        event.secondaryValue=blocked;event.tertiaryValue=hpLost;
        after.events.push_back(event);
    };
    enemyActed(2);damage(2,1,10,0,4);
    enemyActed(3);damage(3,1,7,7,0);damage(3,1,5,0,5);

    before.eventEnd=before.events.size();
    after.eventEnd=after.events.size();
    const auto plan=battleui::motionPlan(before,after);
    requireSession(plan.size()==5,"enemy motion cue count mismatch");
    requireSession(plan[0].id==2&&plan[0].pose==battleui::Pose::Attack&&nearMotionDelay(plan[0].delay,0.0f),"first enemy action missing");
    requireSession(plan[1].id==1&&plan[1].pose==battleui::Pose::Hurt&&nearMotionDelay(plan[1].delay,0.15f),"enemy damage did not hurt player");
    requireSession(plan[2].id==3&&plan[2].pose==battleui::Pose::Attack&&nearMotionDelay(plan[2].delay,0.36f),"enemy actions are not spaced");
    requireSession(plan[3].id==1&&plan[3].pose==battleui::Pose::Guard&&nearMotionDelay(plan[3].delay,0.51f),"fully blocked player did not guard");
    requireSession(plan[4].id==1&&plan[4].pose==battleui::Pose::Hurt&&nearMotionDelay(plan[4].delay,0.85f),"multi-hit hurt was compressed");
}

void battleMotionPlanChainsDefeatsWithoutReplay(){
    session::GameSnapshot before;
    before.battlePlayers.push_back({.id=1});
    auto after=before;

    auto event=[&](game::BattleEventType type){
        auto result=motionEvent(type);after.events.push_back(result);return &after.events.back();
    };
    auto acted=event(game::BattleEventType::EnemyActed);acted->sourceId=2;acted->flag=true;
    auto hit=event(game::BattleEventType::DamageDealt);
    hit->sourceId=2;hit->targetId=1;hit->value=5;hit->tertiaryValue=5;
    auto died=event(game::BattleEventType::ActorDied);died->targetId=1;
    event(game::BattleEventType::StatusTriggered);
    auto blast=event(game::BattleEventType::DamageDealt);
    blast->sourceId=1;blast->targetId=2;blast->value=10;blast->tertiaryValue=10;
    auto chainedDeath=event(game::BattleEventType::ActorDied);chainedDeath->targetId=2;
    auto duplicateDeath=event(game::BattleEventType::ActorDied);duplicateDeath->targetId=2;

    before.eventEnd=before.events.size();
    after.eventEnd=after.events.size();
    const auto plan=battleui::motionPlan(before,after);
    requireSession(plan.size()==5,"death chain cue count mismatch");
    requireSession(plan[1].id==1&&plan[1].pose==battleui::Pose::Hurt&&nearMotionDelay(plan[1].delay,0.15f),"killing hit did not hurt first");
    requireSession(plan[2].id==1&&plan[2].pose==battleui::Pose::Defeat&&nearMotionDelay(plan[2].delay,0.40f),"player defeat did not follow hurt");
    requireSession(plan[3].id==2&&plan[3].pose==battleui::Pose::Hurt&&nearMotionDelay(plan[3].delay,0.40f),"chain damage cue missing");
    requireSession(plan[4].id==2&&plan[4].pose==battleui::Pose::Defeat&&nearMotionDelay(plan[4].delay,0.65f),"chain defeat did not follow hurt");
}

session::GameSnapshot command(session::LocalGameSession& local, session::Request request,
                              game::ActorId owner = 1, bool accepted = true) {
    const auto before = local.snapshot();
    const auto id = before.revision + 1;
    local.submit({id, id, before.scopeId, owner}, std::move(request));
    auto updates = local.drainUpdates();
    requireSession(updates.size() == 1 && updates.front().accepted == accepted, "unexpected command outcome");
    const auto& delta = updates.front().snapshot;
    const auto full = local.snapshot();
    requireSession(delta.revision == full.revision && full.revision == before.revision + (accepted ? 1u : 0u),
                   "revision mismatch");
    requireSession(full.eventBegin == 0 && full.eventEnd == full.events.size() && delta.eventEnd == full.eventEnd
        && delta.battleId == full.battleId && delta.eventBegin == (before.battleId == full.battleId ? before.eventEnd : 0)
        && delta.eventEnd == delta.eventBegin + delta.events.size(), "event range mismatch");
    for (std::size_t i = 0; i < delta.events.size(); ++i) {
        const auto& event = full.events.at(static_cast<std::size_t>(delta.eventBegin) + i);
        requireSession(event.type == delta.events[i].type && event.cardUid == delta.events[i].cardUid
            && event.sourceId == delta.events[i].sourceId, "event slice mismatch");
    }
    return delta;
}

const session::CardView& handCard(const session::GameSnapshot& state, std::string_view id) {
    const auto it = std::ranges::find(state.hand, id, &session::CardView::definitionId);
    requireSession(it != state.hand.end(), "expected card missing");
    return *it;
}

void checkCodec(const session::GameSnapshot& state) {
    const auto bytes = net::MessageCodec::encode(net::UpdateMessage{1, {.accepted = true, .snapshot = state}});
    const auto decoded = net::MessageCodec::decode(bytes);
    requireSession(decoded && std::holds_alternative<net::UpdateMessage>(*decoded)
        && net::MessageCodec::encode(*decoded) == bytes, "update round trip failed");
    const auto& copy = std::get<net::UpdateMessage>(*decoded).update.snapshot;
    requireSession(copy.battleId == state.battleId && copy.eventBegin == state.eventBegin && copy.eventEnd == state.eventEnd
        && copy.playerBlocks == state.playerBlocks && copy.playerStatuses.size() == state.playerStatuses.size()
        && copy.hand.size() == state.hand.size() && sameMap(copy, state), "snapshot fields lost");
    for (std::size_t i = 0; i < state.playerStatuses.size(); ++i) {
        requireSession(std::ranges::equal(copy.playerStatuses[i], state.playerStatuses[i], [](const auto& a, const auto& b) {
            return a.type == b.type && a.stacks == b.stacks;
        }), "status mismatch");
    }
    for (std::size_t i = 0; i < state.hand.size(); ++i) {
        requireSession(copy.hand[i].disposition == state.hand[i].disposition
            && copy.hand[i].description == state.hand[i].description && std::ranges::equal(
            copy.hand[i].targetPreviews, state.hand[i].targetPreviews, [](const auto& a, const auto& b) {
                return a.targetId == b.targetId && a.description == b.description;
            }), "card preview mismatch");
    }
}

void dynamicBattleViews() {
    session::LocalGameSession local;
    session::PlayerSetupView first{1, "甲", game::CharacterId::BigFatFish, 80, 7, 6,
        {"firewall", "deep_thinking+", "prompt_jailbreak", "token_strike", "compute_recoil", "concurrency_flood"}};
    session::PlayerSetupView second{2, "乙", game::CharacterId::SmallFatFish, 70, 3, 1, {"reverse_proxy"}};
    auto state = command(local, session::StartCoopBattle{{first, second}, 81});
    const auto enemy = state.enemies.at(0).id;
    const auto play = [&](const std::string& id, std::optional<game::ActorId> target = std::nullopt) {
        const auto& card = handCard(state, id);
        state = command(local, session::PlayCard{card.uid, target}, card.ownerId);
    };
    requireSession(handCard(state, "firewall").targetPreviews.at(0).targetId == 1, "self preview missing");
    requireSession(handCard(state, "concurrency_flood").description.find("×7") != std::string::npos, "initial X cost");
    play("reverse_proxy");
    play("firewall");
    requireSession(state.playerBlocks == std::vector<int>{5, 12} && state.playerStatuses.at(0).empty()
        && state.playerStatuses.at(1).at(0).type == game::StatusType::ThornsThisTurn
        && state.playerStatuses[1][0].stacks == 3, "block or player status out of order");
    requireSession(handCard(state, "compute_recoil").targetPreviews.at(0).description.find("造成 5 ") != std::string::npos,
                   "current block missing from preview");
    play("deep_thinking+");
    requireSession(std::ranges::any_of(state.playerStatuses.at(0), [](const auto& entry) {
        return entry.type == game::StatusType::Strength && entry.stacks == 1;
    }), "strength missing");
    play("prompt_jailbreak", enemy);
    const auto& strike = handCard(state, "token_strike");
    const auto& targets = strike.targetPreviews;
    requireSession(targets.size() == 2 && targets[0].targetId == enemy && targets[1].targetId == state.enemies.at(1).id
        && targets[0].description.find("造成 10(") != std::string::npos && targets[1].description == strike.description
        && strike.description.find("造成 7(") != std::string::npos, "strength or vulnerable preview incorrect");
    const auto& flood = handCard(state, "concurrency_flood");
    requireSession(flood.isXCost && flood.targetPreviews.empty() && flood.description.find("×2") != std::string::npos,
                   "X cost energy stale");
    checkCodec(state);
}

void weakAndLivingTargets() {
    // Standalone enemies cannot apply Weak to a player. Exercise the session projection directly.
    const auto registry = game::CardRegistry::createOfficialRegistry();
    game::BattleEngine engine(registry, 17);
    const auto owner = engine.addPlayer({.name="甲"});
    const auto ally = engine.addPlayer({.name="乙"});
    const auto enemy = engine.addEnemy({"敌人", 30, std::make_unique<game::BasicAttackEnemyAI>(7, "攻击")});
    engine.findPlayer(owner)->addStatus(game::StatusType::Weak, 1);
    auto support = *registry.find("firewall");
    support.target = game::TargetType::SingleAlly;
    const std::vector<game::CardInstance> cards{{1, owner, registry.find("token_strike"), {}}, {2, owner, &support, {}},
        {3, owner, registry.find("deep_thinking+"), {}}, {4, owner, registry.find("physical_disconnect"), {}},
        {5, owner, registry.find("quantized_compression"), {}}};
    session::GameSnapshot state;
    state.hand = session::battleCardViews(cards, engine);
    requireSession(state.hand.at(0).targetPreviews.at(0).description.find("造成 4(") != std::string::npos, "weak preview");
    requireSession(state.hand.at(1).targetPreviews.at(1).targetId == ally, "ally omitted");
    requireSession(state.hand.at(2).disposition == game::CardDisposition::Power
        && state.hand.at(3).disposition == game::CardDisposition::Exhaust
        && state.hand.at(4).disposition == game::CardDisposition::Discard,
        "a selectable exhaust effect must not exhaust the played card");
    checkCodec(state);
    engine.findPlayer(ally)->hp = 0;
    engine.findEnemy(enemy)->hp = 0;
    const auto views = session::battleCardViews(cards, engine);
    requireSession(views.at(0).targetPreviews.empty() && views.at(1).targetPreviews.size() == 1
        && views[1].targetPreviews[0].targetId == owner, "dead target included");
}

void eventSlicesAndRestart() {
    session::LocalGameSession local;
    session::PlayerSetupView hero{1, "测试", game::CharacterId::SmallFatFish, 77, 3, 2, {"firewall", "token_strike"}};
    const auto opening = command(local, session::StartBattle{hero, 22});
    requireSession(!opening.battleId.empty() && !opening.events.empty(), "opening log missing");
    const auto block = command(local, session::PlayCard{handCard(opening, "firewall").uid, {}});
    const auto strike = command(local, session::PlayCard{handCard(block, "token_strike").uid, block.enemies.at(0).id});
    requireSession(!block.events.empty() && !strike.events.empty() && strike.battleId == opening.battleId, "empty action slice");
    const auto rejected = command(local, session::PlayCard{}, 1, false);
    requireSession(rejected.events.size() == 1 && rejected.events[0].type == game::BattleEventType::CommandRejected,
                   "rejection duplicated or lost");
    requireSession(command(local, session::EnterNode{}, 1, false).events.empty(), "replayed stale events");
    const auto next = command(local, session::StartBattle{rejected.battlePlayers.at(0), rejected.seed});
    requireSession(next.battleId != opening.battleId && next.eventBegin == 0 && next.eventEnd == opening.eventEnd,
                   "same-seed restart reused log");
    const auto map = command(local, session::StartAdventure{hero.character, 22, hero.deckIds});
    const auto entry = availableNode(map);
    const auto battle = command(local, session::EnterNode{entry});
    requireSession(battle.battlePlayers.at(0).character == hero.character && battle.battlePlayers[0].deckIds == hero.deckIds
        && !battle.battleId.empty() && battle.battleId != next.battleId, "adventure setup missing");
    const auto duplicate = command(local, session::EnterNode{entry});
    requireSession(duplicate.events.empty() && duplicate.battleId == battle.battleId, "duplicate entry reset log");
    const auto reset = command(local, session::RestartAdventure{22});
    requireSession(reset.battleId.empty() && reset.battlePlayers.empty() && reset.events.empty(), "battle survived reset");
    requireSession(sameMap(map, reset), "same-seed restart changed map or retained progress");
    const auto replay = command(local, session::EnterNode{entry});
    requireSession(replay.battleId != battle.battleId, "battle ID reused");
    requireSession(replay.enemies.at(0).archetypeId == battle.enemies.at(0).archetypeId
        && std::ranges::equal(replay.hand, battle.hand, [](const auto& a, const auto& b) {
            return a.uid == b.uid && a.definitionId == b.definitionId;
        }), "same-seed replay changed enemy or opening hand");
}

void adventureRespectsMapEdges() {
    session::LocalGameSession local;
    const auto map = command(local, session::StartAdventure{game::CharacterId::BigFatFish, 73,
        std::vector<std::string>{"physical_disconnect+", "physical_disconnect+"}});
    checkCodec(map);
    const auto& nodes = map.mapNodes;
    const auto secondCount = std::ranges::count(nodes, 2, &session::MapNodeView::layer);
    requireSession(secondCount >= 3 && std::ranges::all_of(nodes, [](const auto& n) {
        return n.available == (n.layer == 1);
    }), "initial availability must match the first layer");
    // Non-crossing routes leave some second-layer nodes out of reach of at least one entrance.
    const auto start = std::ranges::find_if(nodes, [&](const auto& n) {
        return n.available && !n.nextNodes.empty() && n.nextNodes.size() < static_cast<std::size_t>(secondCount);
    });
    requireSession(start != nodes.end(), "missing entrance with a restricted route");
    const auto connected = [&](int id) { return std::ranges::find(start->nextNodes, id) != start->nextNodes.end(); };
    const auto blocked = std::ranges::find_if(nodes, [&](const auto& n) { return n.layer == 2 && !connected(n.id); });
    requireSession(blocked != nodes.end(), "missing off-route second-layer node");
    const auto skip = command(local, session::EnterNode{start->nextNodes.front()}, 1, false);
    requireSession(sameMap(map, skip) && skip.battleId.empty(), "skipping the entrance changed the map");
    auto fight = command(local, session::EnterNode{start->id});
    requireSession(fight.phase == game::RunPhase::InBattle && fight.enemies.size() == 1, "invalid opening fight");
    for (int turn = 0; turn < 2; ++turn) {
        fight = command(local, session::PlayCard{handCard(fight, "physical_disconnect+").uid, fight.enemies.front().id});
        if (turn == 0) fight = command(local, session::EndTurn{});
    }
    requireSession(fight.battlePhase == game::BattlePhase::Victory, "opening fight not won");
    const auto rewards = command(local, session::ContinueAfterBattle{});
    requireSession(rewards.phase == game::RunPhase::ChoosingReward && rewards.gold == 20 && rewards.rewards.size() == 3,
                   "first victory rewards missing");
    const auto branch = command(local, session::SkipReward{});
    requireSession(branch.visitedPath == std::vector<int>{start->id} && std::ranges::all_of(branch.mapNodes,
        [&](const auto& n) { return n.available == connected(n.id); }), "unconnected route made available");
    const auto denied = command(local, session::EnterNode{blocked->id}, 1, false);
    requireSession(sameMap(branch, denied) && denied.visitedPath == branch.visitedPath && denied.battleId.empty(),
                   "off-route request advanced the run");
    const auto next = command(local, session::EnterNode{start->nextNodes.front()});
    requireSession(next.phase == game::RunPhase::InBattle && next.battleId != fight.battleId,
                   "connected node unavailable after rejection");
}

void localModeChangesAndStaleCommands() {
    session::LocalGameSession local;
    const session::PlayerSetupView hero{1, "甲", game::CharacterId::BigFatFish, 80, 3, 2, {"token_strike", "firewall"}};
    const auto coop = command(local, session::StartCoopBattle{{hero, hero}, 42});
    const auto stale = local.nextContext(1);
    const auto restart = command(local, session::StartCoopBattle{{hero, hero}, 42});
    requireSession(restart.scopeId == coop.scopeId && restart.battleId != coop.battleId, "restart did not isolate battle");

    local.submit(stale, session::EndTurn{});
    local.submit(local.nextContext(2), session::EndTurn{});
    const auto updates = local.drainUpdates();
    requireSession(updates.size() == 2 && !updates[0].accepted && updates[0].error == session::SessionError::InvalidRequest
        && updates[0].context == stale && updates[0].snapshot.revision == restart.revision
        && updates[0].snapshot.events.empty() && !updates[0].snapshot.endedTurn.at(1), "stale operation changed new battle");
    requireSession(updates[1].accepted && updates[1].snapshot.revision == restart.revision + 1
        && updates[1].snapshot.round == 1 && !updates[1].snapshot.endedTurn.at(0)
        && updates[1].snapshot.endedTurn.at(1), "queued response did not reflect its own command");

    const auto adventure = command(local, session::StartAdventure{hero.character, 42});
    requireSession(adventure.controlledPlayers == std::vector<game::ActorId>{1} && adventure.battlePlayers.empty()
        && adventure.hand.empty() && !adventure.mapNodes.empty(), "coop state leaked into adventure");
    local.submit(local.nextContext(1), session::EnterNode{availableNode(adventure)});
    local.disconnect();
    const auto idle = local.snapshot();
    requireSession(idle.connection == session::ConnectionState::Disconnected && idle.battleId.empty()
        && idle.scopeId.empty() && idle.controlledPlayers.empty() && idle.players.empty() && idle.mapNodes.empty()
        && idle.events.empty() && local.drainUpdates().empty(), "disconnect retained a previous game");
    const auto solo = command(local, session::StartBattle{hero, 42});
    requireSession(solo.connection == session::ConnectionState::Connected && solo.battleId != coop.battleId
        && solo.battlePlayers.size() == 1 && solo.hand.size() == 2 && solo.mapNodes.empty(), "reopened into wrong mode");
}

void coopSetupsAndRestart() {
    constexpr std::array characters{game::CharacterId::BigFatFish, game::CharacterId::SmallFatFish};
    for (const auto a : characters) for (const auto b : characters) {
        session::LocalGameSession local;
        const std::array players{
            session::PlayerSetupView{1, "甲", a, 75, 4, 4, game::starterDeck(a)},
            session::PlayerSetupView{2, "乙", b, 68, 5, 5, game::starterDeck(b)}};
        const auto first = command(local, session::StartCoopBattle{players, 789});
        const auto ended = command(local, session::EndTurn{});
        const auto restart = command(local, session::StartCoopBattle{
            {ended.battlePlayers.at(0), ended.battlePlayers.at(1)}, ended.seed});
        for (const auto* state : {&first, &restart}) {
            requireSession(state->seed == 789 && state->battlePlayers.size() == 2, "coop setup incomplete");
            for (std::size_t i = 0; i < players.size(); ++i) {
                const auto& got = state->battlePlayers[i];
                const auto& want = players[i];
                requireSession(got.id == want.id && got.name == want.name && got.character == want.character
                    && got.deckIds == want.deckIds && got.maxHp == want.maxHp && got.maxEnergy == want.maxEnergy
                    && got.drawPerTurn == want.drawPerTurn, "coop setup changed");
            }
        }
        requireSession(first.battleId != restart.battleId && std::ranges::equal(first.hand, restart.hand,
            [](const auto& x, const auto& y) {
                return x.uid == y.uid && x.ownerId == y.ownerId && x.definitionId == y.definitionId;
            }), "restart changed deal");
    }
}

void selectionOwnerAndVictory() {
    session::LocalGameSession local;
    const session::PlayerSetupView first{1, "甲", game::CharacterId::SmallFatFish, 70, 3, 1, {"physical_disconnect"}};
    const session::PlayerSetupView second{2, "乙", game::CharacterId::BigFatFish, 80, 4, 2,
        {"hot_patch", "physical_disconnect"}};
    const auto opening = command(local, session::StartCoopBattle{{first, second}, 99});
    const auto paused = command(local, session::PlayCard{handCard(opening, "hot_patch").uid, {}}, 2);
    requireSession(paused.selection && paused.selection->playerId == 2 && paused.selection->candidates.size() == 1,
                   "selection owner or candidates missing");
    checkCodec(paused);
    const auto uid = paused.selection->candidates.front().uid;
    const auto denied = command(local, session::SelectCard{uid}, 1, false);
    requireSession(denied.events.empty() && denied.selection.has_value(), "wrong player completed selection");
    const auto ready = command(local, session::SelectCard{uid}, paused.selection->playerId);
    requireSession(!ready.selection && handCard(ready, "physical_disconnect+").uid == uid, "upgrade failed");
    const auto oneLeft = command(local, session::PlayCard{uid, ready.enemies.at(0).id}, 2);
    const auto& strike = handCard(oneLeft, "physical_disconnect");
    requireSession(strike.targetPreviews.size() == 1 && strike.targetPreviews[0].targetId == ready.enemies.at(1).id,
                   "defeated enemy still targeted");
    const auto won = command(local, session::PlayCard{strike.uid, strike.targetPreviews.front().targetId});
    requireSession(won.battlePhase == game::BattlePhase::Victory, "expected victory");
    const auto again = command(local, session::StartCoopBattle{{won.battlePlayers.at(0), won.battlePlayers.at(1)}, won.seed});
    requireSession(again.battlePhase == game::BattlePhase::PlayerTurn && again.seed == opening.seed
        && again.battlePlayers.at(0).deckIds == first.deckIds && again.battlePlayers.at(1).deckIds == second.deckIds
        && again.battlePlayers[0].character == first.character && again.battlePlayers[1].character == second.character,
        "post-victory restart retained upgraded or exhausted cards");
}

void modalPageRanges() {
    for (const std::size_t count : {0u, 1u, 10u, 11u, 20u, 21u, 43u}) {
        const auto last = session::pageRange(count, 10, 999);
        requireSession(last.pages == (count ? (count + 9) / 10 : 1) && last.start + last.shown == count,
                       "page clamp incorrect");
        std::size_t visited = 0;
        for (std::size_t page = 0; page < last.pages; ++page) {
            const auto range = session::pageRange(count, 10, page);
            requireSession(range.start == visited && range.shown <= 10, "overlap or page overflow");
            visited += range.shown;
        }
        requireSession(visited == count, "missing candidates");
    }
}

void chineseSessionText() {
    using enum game::SelectionKind;
    requireSession(session::selectionTitle(ExhaustHand) == "选择一张手牌量化（消耗）"
        && session::selectionTitle(UpgradeHand) == "选择一张手牌升级至本场战斗结束"
        && session::selectionTitle(RecoverDiscard) == "选择一张弃牌放到抽牌堆顶", "selection title incorrect");
    game::BattleEvent event;
    event.type = game::BattleEventType::CardPlayed;
    event.cardDefId = "firewall";
    const auto text = session::formatBattleEvent(event, {});
    requireSession(text.find("防火墙") != std::string::npos && text.find("firewall") == std::string::npos, "raw card ID");
    event.cardDefId = "custom_card";
    requireSession(session::formatBattleEvent(event, {}).find("custom_card") != std::string::npos, "missing fallback");
    event.type = game::BattleEventType::RelicTriggered;
    event.detail = "测试遗物"; event.value = 2;
    requireSession(session::formatBattleEvent(event, {}).find("触发遗物「测试遗物」（2）") != std::string::npos, "relic text");
}

using Bytes = std::vector<std::uint8_t>;

template<typename T>
T decodeMessage(const Bytes& bytes) {
    auto message = net::MessageCodec::decode(bytes);
    requireSession(message && std::holds_alternative<T>(*message), "unexpected wire message");
    return std::get<T>(std::move(*message));
}

net::UpdateMessage latest(const CaptureConnection& connection) {
    requireSession(!connection.frames.empty(), "missing frame");
    return decodeMessage<net::UpdateMessage>(payload(connection.frames.back()));
}

Bytes requestBytes(session::RequestContext context, session::Request request) {
    return net::MessageCodec::encode(net::RequestMessage{std::move(context), std::move(request)});
}

net::RequestMessage roundTripRequest(session::RequestContext context, session::Request request) {
    return decodeMessage<net::RequestMessage>(requestBytes(std::move(context), std::move(request)));
}

void attackOrderAcrossSessionModes() {
    for (bool vulnerableFirst : {false, true}) {
        session::LocalGameSession solo;
        const auto map = command(solo, session::StartAdventure{game::CharacterId::BigFatFish, 42,
            std::vector<std::string>{"prompt_jailbreak", "token_strike"}});
        auto single = command(solo, session::EnterNode{availableNode(map)});

        net::HostGameSession host;
        host.setBattleOnlyPolicy(true);
        auto guest = std::make_shared<CaptureConnection>();
        host.attach(2, guest);
        session::PlayerSetupView first, second;
        first.deckIds = {"prompt_jailbreak"};
        second.deckIds = {"token_strike"};
        auto shared = host.startAuthoritativeBattle({{first, second}, 42});

        for (bool opening : {true, false}) {
            const bool applyVulnerable = opening == vulnerableFirst;
            const auto card = applyVulnerable ? "prompt_jailbreak" : "token_strike";
            const int expected = applyVulnerable ? 8 : (vulnerableFirst ? 9 : 6);
            const auto soloHp = single.enemies.front().hp;
            single = command(solo, session::PlayCard{handCard(single, card).uid, single.enemies.front().id});
            requireSession(soloHp - single.enemies.front().hp == expected, "adventure ignored attack order");

            const auto coopHp = shared.enemies.front().hp;
            const auto& instance = handCard(shared, card);
            const session::RequestContext ctx{1, 1, shared.scopeId, instance.ownerId, shared.battleId};
            const session::PlayCard play{instance.uid, shared.enemies.front().id};
            if (applyVulnerable) host.submitLocal(1, ctx, play);
            else host.receive(2, roundTripRequest(ctx, play));
            const auto reply = latest(*guest);
            shared = host.snapshot();
            requireSession(reply.update.accepted && reply.update.context == ctx
                && coopHp - shared.enemies.front().hp == expected
                && reply.update.snapshot.enemies.front().hp == shared.enemies.front().hp,
                "host and guest disagree on attack order or damage");
        }
    }
}

void sessionContexts() {
    session::LocalGameSession local;
    auto first = local.nextContext(1);
    requireSession(first.id == 1 && first.sequence == 1 && first.scopeId.empty(), "initial context");
    local.submit(first, session::StartAdventure{});
    auto next = local.nextContext(1);
    const auto map = local.snapshot();
    requireSession(next.id == 2 && next.sequence == 2 && next.scopeId == map.scopeId, "local context stale");
    local.submit(next, session::EnterNode{availableNode(map)});
    const auto battle = local.nextContext(1);
    requireSession(local.drainUpdates().size() == 2 && battle.id == 3 && battle.scopeId == local.snapshot().scopeId,
                   "opening and battle contexts collided");
}

void clientIdentityAndReceipts() {
    auto a = std::make_shared<CaptureConnection>();
    auto b = std::make_shared<CaptureConnection>();
    net::HostGameSession host;
    host.attach(1, a); host.attach(2, b);
    requireSession(latest(*a).sequence == 1 && latest(*b).sequence > 1, "attach sequence");
    session::PlayerSetupView player;
    player.deckIds = {"firewall", "token_strike"};
    const auto opening = roundTripRequest({1, 0, "setup", 1}, session::StartCoopBattle{{player, player}, 33});
    host.receive(1, opening);
    const auto one = latest(*a), two = latest(*b);
    const auto& p1 = one.update.snapshot;
    const auto& p2 = two.update.snapshot;
    requireSession(one.sequence > 2 && two.sequence > 2 && p1.revision == 1 && p2.revision == 1, "sequence zero opening");
    requireSession(p1.controlledPlayers == std::vector<game::ActorId>{1} && p2.controlledPlayers == std::vector<game::ActorId>{2}
        && p1.hand.size() == 2 && p2.hand.size() == 2 && std::ranges::all_of(p1.hand, [](const auto& c){ return c.ownerId == 1; })
        && std::ranges::all_of(p2.hand, [](const auto& c){ return c.ownerId == 2; }), "private hands shared");
    host.receive(1, opening);
    requireSession(b->frames.size() == 2 && latest(*a).update.snapshot.revision == 1, "opening replayed");
    const auto first = roundTripRequest({2, 1, p1.scopeId, 1}, session::PlayCard{handCard(p1, "firewall").uid, {}});
    const auto second = roundTripRequest({2, 1, p2.scopeId, 2}, session::PlayCard{handCard(p2, "firewall").uid, {}});
    host.receive(1, first);
    const auto intermediate = latest(*b);
    requireSession(intermediate.update.snapshot.discard.empty(), "private discard shared");
    host.receive(2, second);
    const auto after = latest(*b);
    requireSession(after.sequence > intermediate.sequence && after.update.snapshot.revision == 3
        && after.update.snapshot.playerBlocks == std::vector<int>{5, 5} && after.update.snapshot.discard.size() == 1
        && after.update.snapshot.discard.front().ownerId == 2, "same client IDs collided");
    const auto beforeReplay = b->frames.size();
    host.receive(1, first);
    const auto replay = latest(*a);
    requireSession(b->frames.size() == beforeReplay && replay.update.accepted && replay.update.context.id == 2
        && replay.update.snapshot.revision == 3 && replay.update.snapshot.hand.size() == 1
        && replay.update.snapshot.hand.front().ownerId == 1, "duplicate broadcast or stale state");
    auto observer = std::make_shared<CaptureConnection>();
    host.attach(3, observer);
    const auto view = latest(*observer).update.snapshot;
    requireSession(std::ranges::none_of(view.events, [](const auto& event) {
        return event.type == game::BattleEventType::CardDrawn && event.cardUid != game::kInvalidCardInstanceId;
    }), "draw log exposed private cards");
    requireSession(view.controlledPlayers.empty() && view.hand.empty() && view.discard.empty() && view.eventBegin == 0
        && view.eventEnd > 0 && view.events.size() == view.eventEnd, "late observer snapshot");
    const auto bad = roundTripRequest({3, 2, p1.scopeId, 1}, session::PlayCard{});
    host.receive(1, bad);
    const auto rejection = latest(*a);
    host.receive(2, roundTripRequest({3, 2, p2.scopeId, 2}, session::EndTurn{}));
    const auto count = b->frames.size();
    host.receive(1, bad);
    const auto receipt = latest(*a);
    requireSession(!receipt.update.accepted && receipt.update.error == rejection.update.error
        && receipt.update.message == rejection.update.message && receipt.update.snapshot.revision == 4
        && b->frames.size() == count, "rejection receipt changed");
}

void remoteOrderingAndRestarts() {
    auto uplink = std::make_shared<CaptureConnection>();
    auto downlink = std::make_shared<CaptureConnection>();
    net::HostGameSession host;
    net::RemoteGameSession remote(uplink);
    host.attach(1, downlink);
    remote.receive(latest(*downlink));
    requireSession(remote.drainUpdates().size() == 1, "attach dropped");
    const auto send = [&](session::Request request, std::uint64_t id) {
        auto context = remote.nextContext(1);
        requireSession(context.id == id && context.sequence == id && context.scopeId == remote.snapshot().scopeId,
                       "remote request context");
        context.scopeId = "setup";
        remote.submit(context, std::move(request));
        requireSession(uplink->frames.size() == id, "opening scope rejected");
        host.receive(1, decodeMessage<net::RequestMessage>(payload(uplink->frames.back())));
        remote.receive(latest(*downlink));
        const auto updates = remote.drainUpdates();
        requireSession(updates.size() == 1 && updates.front().accepted && remote.snapshot().revision == id, "restart dropped");
    };
    send(session::StartAdventure{}, 1);
    const auto initial = remote.snapshot();
    send(session::RestartAdventure{88}, 2);
    const auto changed = remote.snapshot();
    requireSession(changed.scopeId == "adventure:88" && changed.seed == 88 && !sameMap(initial, changed)
        && sameMap(changed, host.snapshot()), "new seed or map not synchronized");
    send(session::RestartAdventure{88}, 3);
    requireSession(sameMap(changed, remote.snapshot()), "remote same-seed restart changed the map");
    auto old = latest(*downlink);
    remote.receive(latest(*downlink));
    remote.receive(decodeMessage<net::UpdateMessage>(payload(downlink->frames.at(1))));
    requireSession(remote.drainUpdates().empty() && remote.snapshot().revision == 3, "old sequence accepted");
    ++old.sequence;
    old.update.snapshot.revision = 1;
    remote.receive(decodeMessage<net::UpdateMessage>(net::MessageCodec::encode(old)));
    requireSession(remote.snapshot().revision == 3 && remote.drainUpdates().empty(), "snapshot regression");
    auto stale = remote.nextContext(1);
    stale.scopeId = initial.scopeId;
    remote.submit(stale, session::EnterNode{availableNode(changed)});
    requireSession(!remote.drainUpdates().at(0).accepted && uplink->frames.size() == 3, "wrong scope request sent");
}

void boundedReceipts() {
    net::HostGameSession host;
    auto peer = std::make_shared<CaptureConnection>();
    host.attach(1, peer);
    const auto opening = roundTripRequest({1, 1, "", 1}, session::StartAdventure{});
    host.receive(1, opening);
    const auto map = latest(*peer).update.snapshot;
    const auto& scope = map.scopeId;
    for (std::uint64_t id = 2; id <= 257; ++id)
        host.receive(1, roundTripRequest({id, id, scope, 1}, session::EndTurn{}));
    host.receive(1, opening);
    requireSession(latest(*peer).update.snapshot.revision == 2, "FIFO eviction missing");
    host.receive(1, roundTripRequest({2, 2, scope, 1}, session::EnterNode{availableNode(map)}));
    requireSession(latest(*peer).update.accepted, "old generation receipt reused");
}

void protocolEnvelope() {
    const net::Hello hello{"你好"};
    auto bytes = net::MessageCodec::encode(hello);
    requireSession(bytes.at(0) == net::protocolVersion && decodeMessage<net::Hello>(bytes).playerName == "你好",
                   "valid hello rejected");
    bytes[0] = 5;
    requireSession(!net::MessageCodec::decode(bytes), "old version accepted");
    bytes[0] = static_cast<std::uint8_t>(net::protocolVersion); bytes[4] = 255;
    requireSession(!net::MessageCodec::decode(bytes), "invalid message kind");
    bytes = net::MessageCodec::encode(hello);
    bytes.back() = 2;
    requireSession(!net::MessageCodec::decode(bytes), "invalid boolean");

    // Independent fixture: version, kind, id, sequence, name, context, flags and EndTurn tag.
    const Bytes endTurn{
        6,0,0,0, 1, 7,0,0,0,0,0,0,0, 9,0,0,0,0,0,0,0, 0,0,0,0,
        7,0,0,0,0,0,0,0, 9,0,0,0,0,0,0,0, 0,0,0,0, 1,0,0,0, 0,0,0,0,
        1,4,0
    };
    requireSession(requestBytes({7,9,"",1}, session::EndTurn{}) == endTurn
        && std::holds_alternative<session::EndTurn>(decodeMessage<net::RequestMessage>(endTurn).request),
        "EndTurn layout changed");
    // v6: StartAdventure ends after the optional deck and the envelope's hasUpdate flag.
    Bytes adventure(endTurn.begin(), endTurn.end() - 2);
    adventure.insert(adventure.end(), {0, 1,0,0,0, 42,0,0,0,0,0,0,0, 1, 1,0,0,0, 1,0,0,0,'x', 0});
    const session::StartAdventure start{game::CharacterId::SmallFatFish, 42, std::vector<std::string>{"x"}};
    requireSession(requestBytes({7,9,"",1}, start) == adventure, "StartAdventure layout changed");
    const auto decoded = decodeMessage<net::RequestMessage>(adventure);
    const auto& setup = std::get<session::StartAdventure>(decoded.request);
    requireSession(setup.character == start.character && setup.seed == start.seed && setup.customDeck == start.customDeck,
                   "StartAdventure fields lost");
    auto bad = endTurn;
    bad[4] = 3;
    requireSession(!net::MessageCodec::decode(bad), "hello with request");
    bad[4] = 2;
    requireSession(!net::MessageCodec::decode(bad), "wrong payload");
    bad = endTurn;
    bad.back() = 1;
    requireSession(!net::MessageCodec::decode(bad), "two payload flags");
    bad = endTurn;
    bad[5] = 8;
    requireSession(!net::MessageCodec::decode(bad), "mismatched request id accepted");
    bad = endTurn;
    bad[13] = 8;
    requireSession(!net::MessageCodec::decode(bad), "mismatched sequence accepted");
    bad = endTurn;
    bad[bad.size() - 2] = 255;
    requireSession(!net::MessageCodec::decode(bad), "unknown request tag accepted");
    bad = net::MessageCodec::encode(net::Hello{});
    bad[4] = 2;
    requireSession(!net::MessageCodec::decode(bad), "missing update");
    bad = net::MessageCodec::encode(net::UpdateMessage{9, {.context = {7, 1, "", 1}}});
    bad[25] = 8;
    requireSession(!net::MessageCodec::decode(bad), "mismatched update context accepted");
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(net::Hello{std::string(65537, 'a')})),
                   "oversized text");
    auto reward = requestBytes({}, session::SelectReward{9});
    requireSession(net::MessageCodec::decode(reward).has_value(), "reward rejected");
    if constexpr (sizeof(std::size_t) < sizeof(std::uint64_t)) {
        reward.at(reward.size() - 2) = 1;
        requireSession(!net::MessageCodec::decode(reward), "reward index truncated");
    }
}

void protocolListBounds() {
    auto bytes = requestBytes({}, session::StartAdventure{game::CharacterId::BigFatFish, 1, std::vector<std::string>{"x"}});
    requireSession(net::MessageCodec::decode(bytes).has_value(), "valid list rejected");
    // The trailing fields are count(4), len(4)+'x'(1), and hasUpdate(1).
    const auto count = bytes.size() - 10;
    auto truncated = bytes;
    truncated.resize(count + 2);
    requireSession(!net::MessageCodec::decode(truncated), "truncated count accepted");
    for (std::size_t i = 0; i < 4; ++i) bytes.at(count + i) = 0xff;
    requireSession(!net::MessageCodec::decode(bytes), "huge list accepted");
    net::WireMessage message{net::UpdateMessage{}};
    auto& state = std::get<net::UpdateMessage>(message).update.snapshot;
    state.players.resize(4);
    for (auto& player : state.players) player.deckIds.resize(4095);
    requireSession(net::MessageCodec::decode(net::MessageCodec::encode(message)).has_value(), "budget boundary rejected");
    state.players.front().deckIds.emplace_back();
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(message)), "nested budget ignored");
    state.players.resize(1); state.players.front().deckIds.resize(4097);
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(message)), "list limit ignored");
}

void protocolSnapshotChecks() {
    net::WireMessage message{net::UpdateMessage{}};
    auto& state = std::get<net::UpdateMessage>(message).update.snapshot;
    const auto invalid = [&](const auto& mutate) {
        auto copy = std::get<net::UpdateMessage>(message);
        mutate(copy.update.snapshot);
        requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(copy)), "invalid snapshot accepted");
    };
    invalid([](auto& s) { s.hp.push_back(1); });
    invalid([](auto& s) { s.maxHp.push_back(1); });
    invalid([](auto& s) { s.playerBlocks.push_back(1); });
    invalid([](auto& s) { s.playerStatuses.emplace_back(); });
    invalid([](auto& s) { s.energy.push_back(1); });
    invalid([](auto& s) { s.maxEnergy.push_back(1); });
    invalid([](auto& s) { s.endedTurn.push_back(false); });
    invalid([](auto& s) { s.drawCounts.push_back(1); });
    invalid([](auto& s) { s.exhaustCounts.push_back(1); });
    invalid([](auto& s) { s.eventBegin = 2; });
    invalid([](auto& s) { s.eventEnd = 1; });
    invalid([](auto& s) { s.hand.emplace_back().target = static_cast<game::TargetType>(99); });
    invalid([](auto& s) { s.hand.emplace_back().disposition = static_cast<game::CardDisposition>(99); });
    invalid([](auto& s) { s.hand.emplace_back().disposition = game::CardDisposition::Power; });
    invalid([](auto& s) { s.hand.emplace_back().type = game::CardType::Power; });
    invalid([](auto& s) { s.selection.emplace().kind = static_cast<game::SelectionKind>(-1); });
    state.eventBegin = 4; state.eventEnd = 5; state.events.emplace_back();
    state.goldSpentTotal = 123;
    const auto bytes = net::MessageCodec::encode(message);
    const auto decoded = decodeMessage<net::UpdateMessage>(bytes);
    requireSession(decoded.update.snapshot.goldSpentTotal == 123 && bytes.at(bytes.size() - 4) == 123,
                   "v6 snapshot must end with total gold spent");
    invalid([](auto& s) { s.events.front().type = static_cast<game::BattleEventType>(100); });
}

void frameBoundaries() {
    net::FrameBuffer buffer;
    const Bytes pair{2, 0, 0, 0, 7, 8, 1, 0, 0, 0, 9};
    buffer.append(std::span(pair).first(5));
    requireSession(!buffer.next() && !buffer.failed(), "partial payload");
    buffer.append(std::span(pair).subspan(5));
    requireSession(buffer.next() == Bytes{7, 8} && buffer.next() == Bytes{9} && !buffer.next(), "frame split");
    for (const auto& bad : {Bytes{0, 0, 0, 0}, Bytes{1, 0, 16, 0}}) {
        buffer.append(bad);
        requireSession(!buffer.next() && buffer.failed(), "bad frame header accepted");
        buffer.append(pair);
        requireSession(!buffer.next() && buffer.failed(), "frame failure not latched");
        buffer.reset();
        buffer.append(pair);
        requireSession(!buffer.failed() && buffer.next() == Bytes{7, 8} && buffer.next() == Bytes{9}, "coalesced frames");
    }
}

void hostRemoteRoundTripAndBroadcast(){
    auto hostConnection=std::make_shared<CaptureConnection>();
    auto observerConnection=std::make_shared<CaptureConnection>();
    auto clientConnection=std::make_shared<CaptureConnection>();
    net::HostGameSession host;host.attach(1,hostConnection);host.attach(2,observerConnection);
    net::RemoteGameSession remote(clientConnection);
    session::PlayerSetupView player;player.id=1;player.name="Remote";player.deckIds=game::starterDeck(game::CharacterId::BigFatFish);
    auto opening = remote.nextContext(1);
    opening.sequence = 0;
    remote.submit(opening,session::StartBattle{player,9});
    requireSession(clientConnection->frames.size()==1,"client request not sent");
    const auto openingBytes=payload(clientConnection->frames[0]);
    const auto decoded = decodeMessage<net::RequestMessage>(openingBytes);
    requireSession(std::holds_alternative<session::StartBattle>(decoded.request) && decoded.context.playerId == 1,
                   "request codec rejected StartBattle");
    host.receive(1, decoded);
    requireSession(hostConnection->frames.size()==2,"host response not sent");
    requireSession(observerConnection->frames.size()==2,"host did not broadcast snapshot");
    remote.receive(latest(*hostConnection));
    const auto updates=remote.drainUpdates();
    requireSession(updates.size()==1&&updates[0].accepted,"remote update rejected");
    requireSession(remote.snapshot().hand.size()==5&&remote.snapshot().scopeId=="battle:9","remote snapshot not synchronized");
    const auto action = remote.nextContext(1);
    requireSession(action.id == 2 && action.sequence == 2 && action.scopeId == "battle:9", "battle context reset");
    remote.submit(action, session::EndTurn{});
    host.receive(1, decodeMessage<net::RequestMessage>(payload(clientConnection->frames.back())));
    remote.receive(latest(*hostConnection));
    requireSession(remote.snapshot().revision == 2 && remote.snapshot().round == 2, "first battle command lost");
}
}

int runSessionTests(int& registered) {
    struct Test { const char* name; void(*run)(); };
    const Test tests[]{
        {"localAdventureUsesSessionCommands", localAdventureUsesSessionCommands},
        {"coopSnapshotAllowsSameCharacter", coopSnapshotAllowsSameCharacter},
        {"battleMotionPlanUsesOnlyNewPlayedCards", battleMotionPlanUsesOnlyNewPlayedCards},
        {"battleMotionPlanSpacesEnemiesAndPreservesMultiHits", battleMotionPlanSpacesEnemiesAndPreservesMultiHits},
        {"battleMotionPlanChainsDefeatsWithoutReplay", battleMotionPlanChainsDefeatsWithoutReplay},
        {"coopSnapshotContainsBothHands", coopSnapshotContainsBothHands},
        {"dynamicBattleViews", dynamicBattleViews},
        {"weakAndLivingTargets", weakAndLivingTargets},
        {"eventSlicesAndRestart", eventSlicesAndRestart},
        {"adventureRespectsMapEdges", adventureRespectsMapEdges},
        {"localModeChangesAndStaleCommands", localModeChangesAndStaleCommands},
        {"coopSetupsAndRestart", coopSetupsAndRestart},
        {"selectionOwnerAndVictory", selectionOwnerAndVictory},
        {"modalPageRanges", modalPageRanges},
        {"chineseSessionText", chineseSessionText},
        {"attackOrderAcrossSessionModes", attackOrderAcrossSessionModes},
        {"sessionContexts", sessionContexts},
        {"clientIdentityAndReceipts", clientIdentityAndReceipts},
        {"remoteOrderingAndRestarts", remoteOrderingAndRestarts},
        {"boundedReceipts", boundedReceipts},
        {"protocolEnvelope", protocolEnvelope},
        {"protocolListBounds", protocolListBounds},
        {"protocolSnapshotChecks", protocolSnapshotChecks},
        {"frameBoundaries", frameBoundaries},
        {"hostRemoteRoundTripAndBroadcast", hostRemoteRoundTripAndBroadcast},
    };
    int passed = 0;
    for (const auto& test : tests) {
        ++registered;
        try {
            test.run();
            ++passed;
            std::cout << "[PASS] " << test.name << '\n';
        } catch (const std::exception& error) {
            std::cerr << "[FAIL] " << test.name << ": " << error.what() << '\n';
        }
    }
    return passed;
}
