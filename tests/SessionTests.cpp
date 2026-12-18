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

void localAdventureUsesSessionCommands(){
    session::LocalGameSession session;
    session.submit({1,1,"",1},session::StartAdventure{});
    auto updates=session.drainUpdates();requireSession(updates.size()==1&&updates[0].accepted,"adventure start rejected");
    const auto nodes=session.snapshot().mapNodes;
    requireSession(!nodes.empty(),"map missing");
    auto node=std::find_if(nodes.begin(),nodes.end(),[](const auto& n){return n.available;});
    requireSession(node!=nodes.end(),"no available node");
    session.submit({2,2,session.snapshot().scopeId,1},session::EnterNode{node->id});
    auto snapshot=session.snapshot();
    requireSession(snapshot.phase==game::RunPhase::InBattle,"node did not start battle");
    requireSession(!snapshot.hand.empty()&&!snapshot.enemies.empty(),"battle view missing");
    const auto& card = snapshot.hand.front();
    const auto target = card.target == game::TargetType::SingleEnemy ? std::optional{snapshot.enemies.front().id} : std::nullopt;
    session.submit({3,3,snapshot.scopeId,1},session::PlayCard{card.uid,target});
    requireSession(session.drainUpdates().back().accepted,"adventure card command rejected");
}

void coopSnapshotContainsBothHands(){
    session::LocalGameSession session;
    std::array<session::PlayerSetupView,2> players;
    players[0].id=1;players[0].deckIds=game::starterDeck(game::CharacterId::BigFatFish);
    players[1].id=2;players[1].deckIds=game::starterDeck(game::CharacterId::SmallFatFish);
    session.submit({1,1,"",1},session::StartCoopBattle{players,7});
    const auto snapshot=session.snapshot();
    requireSession(std::count_if(snapshot.hand.begin(),snapshot.hand.end(),[](const auto& c){return c.ownerId==1;})==5,"P1 hand missing");
    requireSession(std::count_if(snapshot.hand.begin(),snapshot.hand.end(),[](const auto& c){return c.ownerId==2;})==5,"P2 hand missing");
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

const session::CardView& handCard(const session::GameSnapshot& state, const std::string& id) {
    const auto it = std::ranges::find(state.hand, id, &session::CardView::definitionId);
    requireSession(it != state.hand.end(), "expected card missing");
    return *it;
}

void checkCodec(const session::GameSnapshot& state) {
    net::WireMessage message;
    message.kind = net::MessageKind::Update;
    message.update.emplace();
    message.update->snapshot = state;
    const auto bytes = net::MessageCodec::encode(message);
    const auto decoded = net::MessageCodec::decode(bytes);
    requireSession(decoded && decoded->update && net::MessageCodec::encode(*decoded) == bytes, "update round trip failed");
    const auto& copy = decoded->update->snapshot;
    requireSession(copy.battleId == state.battleId && copy.eventBegin == state.eventBegin && copy.eventEnd == state.eventEnd
        && copy.playerBlocks == state.playerBlocks && copy.playerStatuses.size() == state.playerStatuses.size()
        && copy.hand.size() == state.hand.size(), "snapshot fields lost");
    for (std::size_t i = 0; i < state.playerStatuses.size(); ++i) {
        requireSession(std::ranges::equal(copy.playerStatuses[i], state.playerStatuses[i], [](const auto& a, const auto& b) {
            return a.type == b.type && a.stacks == b.stacks;
        }), "status mismatch");
    }
    for (std::size_t i = 0; i < state.hand.size(); ++i) {
        requireSession(copy.hand[i].description == state.hand[i].description && std::ranges::equal(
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
        && state.playerStatuses[1][0].stacks == 4, "block or player status out of order");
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
    requireSession(flood.isXCost && flood.targetPreviews.empty() && flood.description.find("×3") != std::string::npos,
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
    const std::vector<game::CardInstance> cards{{1, owner, registry.find("token_strike"), {}}, {2, owner, &support, {}}};
    session::GameSnapshot state;
    state.hand = session::battleCardViews(cards, engine);
    requireSession(state.hand.at(0).targetPreviews.at(0).description.find("造成 4(") != std::string::npos, "weak preview");
    requireSession(state.hand.at(1).targetPreviews.at(1).targetId == ally, "ally omitted");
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
    const auto node = std::ranges::find_if(map.mapNodes, &session::MapNodeView::available);
    requireSession(node != map.mapNodes.end(), "missing entry node");
    const auto battle = command(local, session::EnterNode{node->id});
    requireSession(battle.battlePlayers.at(0).character == hero.character && battle.battlePlayers[0].deckIds == hero.deckIds
        && !battle.battleId.empty() && battle.battleId != next.battleId, "adventure setup missing");
    const auto duplicate = command(local, session::EnterNode{node->id});
    requireSession(duplicate.events.empty() && duplicate.battleId == battle.battleId, "duplicate entry reset log");
    const auto reset = command(local, session::RestartAdventure{22});
    requireSession(reset.battleId.empty() && reset.battlePlayers.empty() && reset.events.empty(), "battle survived reset");
    requireSession(command(local, session::EnterNode{node->id}).battleId != battle.battleId, "battle ID reused");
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

net::WireMessage latest(const CaptureConnection& connection) {
    requireSession(!connection.frames.empty(), "missing frame");
    auto decoded = net::MessageCodec::decode(payload(connection.frames.back()));
    requireSession(decoded && decoded->update, "invalid reply");
    return std::move(*decoded);
}

Bytes requestBytes(session::RequestContext context, session::Request request) {
    return net::MessageCodec::encode({.kind=net::MessageKind::Request, .requestId=context.id,
        .sequence=context.sequence, .context=context, .request=std::move(request)});
}

void sessionContexts() {
    session::LocalGameSession local;
    auto first = local.nextContext(1);
    requireSession(first.id == 1 && first.sequence == 1 && first.scopeId.empty(), "initial context");
    local.submit(first, session::StartAdventure{});
    auto next = local.nextContext(1);
    requireSession(next.id == 2 && next.sequence == 2 && next.scopeId == local.snapshot().scopeId, "local context stale");
    local.submit(next, session::EnterNode{0});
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
    const auto opening = requestBytes({1, 0, "setup", 1}, session::StartCoopBattle{{player, player}, 33});
    host.receive(1, opening);
    const auto one = latest(*a), two = latest(*b);
    const auto& p1 = one.update->snapshot;
    const auto& p2 = two.update->snapshot;
    requireSession(one.sequence > 2 && two.sequence > 2 && p1.revision == 1 && p2.revision == 1, "sequence zero opening");
    requireSession(p1.controlledPlayers == std::vector<game::ActorId>{1} && p2.controlledPlayers == std::vector<game::ActorId>{2}
        && p1.hand.size() == 2 && p2.hand.size() == 2 && std::ranges::all_of(p1.hand, [](const auto& c){ return c.ownerId == 1; })
        && std::ranges::all_of(p2.hand, [](const auto& c){ return c.ownerId == 2; }), "private hands shared");
    host.receive(1, opening);
    requireSession(b->frames.size() == 2 && latest(*a).update->snapshot.revision == 1, "opening replayed");
    const auto first = requestBytes({2, 1, p1.scopeId, 1}, session::PlayCard{handCard(p1, "firewall").uid, {}});
    const auto second = requestBytes({2, 1, p2.scopeId, 2}, session::PlayCard{handCard(p2, "firewall").uid, {}});
    host.receive(1, first);
    const auto intermediate = latest(*b);
    requireSession(intermediate.update->snapshot.discard.empty(), "private discard shared");
    host.receive(2, second);
    const auto after = latest(*b);
    requireSession(after.sequence > intermediate.sequence && after.update->snapshot.revision == 3
        && after.update->snapshot.playerBlocks == std::vector<int>{5, 5} && after.update->snapshot.discard.size() == 1
        && after.update->snapshot.discard.front().ownerId == 2, "same client IDs collided");
    const auto beforeReplay = b->frames.size();
    host.receive(1, first);
    const auto replay = latest(*a);
    requireSession(b->frames.size() == beforeReplay && replay.update->accepted && replay.update->context.id == 2
        && replay.update->snapshot.revision == 3 && replay.update->snapshot.hand.size() == 1
        && replay.update->snapshot.hand.front().ownerId == 1, "duplicate broadcast or stale state");
    auto observer = std::make_shared<CaptureConnection>();
    host.attach(3, observer);
    const auto view = latest(*observer).update->snapshot;
    requireSession(std::ranges::none_of(view.events, [](const auto& event) {
        return event.type == game::BattleEventType::CardDrawn && event.cardUid != game::kInvalidCardInstanceId;
    }), "draw log exposed private cards");
    requireSession(view.controlledPlayers.empty() && view.hand.empty() && view.discard.empty() && view.eventBegin == 0
        && view.eventEnd > 0 && view.events.size() == view.eventEnd, "late observer snapshot");
    const auto bad = requestBytes({3, 2, p1.scopeId, 1}, session::PlayCard{});
    host.receive(1, bad);
    const auto rejection = latest(*a);
    host.receive(2, requestBytes({3, 2, p2.scopeId, 2}, session::EndTurn{}));
    const auto count = b->frames.size();
    host.receive(1, bad);
    const auto receipt = latest(*a);
    requireSession(!receipt.update->accepted && receipt.update->error == rejection.update->error
        && receipt.update->message == rejection.update->message && receipt.update->snapshot.revision == 4
        && b->frames.size() == count, "rejection receipt changed");
}

void remoteOrderingAndRestarts() {
    auto uplink = std::make_shared<CaptureConnection>();
    auto downlink = std::make_shared<CaptureConnection>();
    net::HostGameSession host;
    net::RemoteGameSession remote(uplink);
    host.attach(1, downlink);
    remote.receive(payload(downlink->frames.back()));
    requireSession(remote.drainUpdates().size() == 1, "attach dropped");
    const auto send = [&](session::Request request, std::uint64_t id) {
        auto context = remote.nextContext(1);
        requireSession(context.id == id && context.sequence == id && context.scopeId == remote.snapshot().scopeId,
                       "remote request context");
        context.scopeId = "setup";
        remote.submit(context, std::move(request));
        requireSession(uplink->frames.size() == id, "opening scope rejected");
        host.receive(1, payload(uplink->frames.back()));
        remote.receive(payload(downlink->frames.back()));
        const auto updates = remote.drainUpdates();
        requireSession(updates.size() == 1 && updates.front().accepted && remote.snapshot().revision == id, "restart dropped");
    };
    send(session::StartAdventure{}, 1);
    send(session::RestartAdventure{88}, 2);
    requireSession(remote.snapshot().scopeId == "adventure:88", "new seed not synchronized");
    send(session::RestartAdventure{88}, 3);
    auto old = latest(*downlink);
    remote.receive(payload(downlink->frames.back()));
    remote.receive(payload(downlink->frames.at(1)));
    requireSession(remote.drainUpdates().empty() && remote.snapshot().revision == 3, "old sequence accepted");
    ++old.sequence;
    old.update->snapshot.revision = 1;
    remote.receive(net::MessageCodec::encode(old));
    requireSession(remote.snapshot().revision == 3 && remote.drainUpdates().empty(), "snapshot regression");
    auto stale = remote.nextContext(1);
    stale.scopeId = "adventure:2026";
    remote.submit(stale, session::EnterNode{0});
    requireSession(!remote.drainUpdates().at(0).accepted && uplink->frames.size() == 3, "wrong scope request sent");
}

void boundedReceipts() {
    net::HostGameSession host;
    auto peer = std::make_shared<CaptureConnection>();
    host.attach(1, peer);
    const auto opening = requestBytes({1, 1, "", 1}, session::StartAdventure{});
    host.receive(1, opening);
    const auto scope = latest(*peer).update->snapshot.scopeId;
    for (std::uint64_t id = 2; id <= 257; ++id)
        host.receive(1, requestBytes({id, id, scope, 1}, session::EndTurn{}));
    host.receive(1, opening);
    requireSession(latest(*peer).update->snapshot.revision == 2, "FIFO eviction missing");
    host.receive(1, requestBytes({2, 2, scope, 1}, session::EnterNode{0}));
    requireSession(latest(*peer).update->accepted, "old generation receipt reused");
}

void protocolEnvelope() {
    net::WireMessage hello{.kind=net::MessageKind::Hello, .hello="你好"};
    auto bytes = net::MessageCodec::encode(hello);
    requireSession(bytes.at(0) == 2 && net::MessageCodec::decode(bytes).has_value(), "valid v2 hello rejected");
    bytes[0] = 1;
    requireSession(!net::MessageCodec::decode(bytes), "old version accepted");
    bytes[0] = 2; bytes[4] = 255;
    requireSession(!net::MessageCodec::decode(bytes), "invalid message kind");
    bytes = net::MessageCodec::encode(hello);
    bytes.back() = 2;
    requireSession(!net::MessageCodec::decode(bytes), "invalid boolean");
    hello.request = session::EndTurn{};
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(hello)), "hello with request");
    hello.kind = net::MessageKind::Request;
    hello.update.emplace();
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(hello)), "two payloads");
    hello.update.reset(); hello.kind = net::MessageKind::Update;
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(hello)), "wrong payload");
    hello.request.reset();
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(hello)), "missing update");
    hello.kind = net::MessageKind::Hello;
    hello.hello.assign(65537, 'a');
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(hello)), "oversized text");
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
    // The trailing fields are count, one length-prefixed byte, and hasUpdate.
    const auto count = bytes.size() - 10;
    auto truncated = bytes;
    truncated.resize(count + 2);
    requireSession(!net::MessageCodec::decode(truncated), "truncated count accepted");
    for (std::size_t i = 0; i < 4; ++i) bytes.at(count + i) = 0xff;
    requireSession(!net::MessageCodec::decode(bytes), "huge list accepted");
    net::WireMessage message{.kind=net::MessageKind::Update};
    auto& state = message.update.emplace().snapshot;
    state.players.resize(4);
    for (auto& player : state.players) player.deckIds.resize(4095);
    requireSession(net::MessageCodec::decode(net::MessageCodec::encode(message)).has_value(), "budget boundary rejected");
    state.players.front().deckIds.emplace_back();
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(message)), "nested budget ignored");
    state.players.resize(1); state.players.front().deckIds.resize(4097);
    requireSession(!net::MessageCodec::decode(net::MessageCodec::encode(message)), "list limit ignored");
}

void protocolSnapshotChecks() {
    net::WireMessage message{.kind=net::MessageKind::Update};
    auto& state = message.update.emplace().snapshot;
    const auto invalid = [&](const auto& mutate) {
        auto copy = message;
        mutate(copy.update->snapshot);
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
    invalid([](auto& s) { s.selection.emplace().kind = static_cast<game::SelectionKind>(-1); });
    state.eventBegin = 4; state.eventEnd = 5; state.events.emplace_back();
    requireSession(net::MessageCodec::decode(net::MessageCodec::encode(message)).has_value(), "valid event slice rejected");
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
    const auto decoded=net::MessageCodec::decode(openingBytes);
    requireSession(decoded&&decoded->request&&decoded->context.playerId==1,"request codec rejected StartBattle");
    host.receive(1,openingBytes);
    requireSession(hostConnection->frames.size()==2,"host response not sent");
    requireSession(observerConnection->frames.size()==2,"host did not broadcast snapshot");
    remote.receive(payload(hostConnection->frames.back()));
    const auto updates=remote.drainUpdates();
    requireSession(updates.size()==1&&updates[0].accepted,"remote update rejected");
    requireSession(remote.snapshot().hand.size()==5&&remote.snapshot().scopeId=="battle:9","remote snapshot not synchronized");
    const auto action = remote.nextContext(1);
    requireSession(action.id == 2 && action.sequence == 2 && action.scopeId == "battle:9", "battle context reset");
    remote.submit(action, session::EndTurn{});
    host.receive(1, payload(clientConnection->frames.back()));
    remote.receive(payload(hostConnection->frames.back()));
    requireSession(remote.snapshot().revision == 2 && remote.snapshot().round == 2, "first battle command lost");
}
}

int runSessionTests(int& registered) {
    struct Test { const char* name; void(*run)(); };
    const Test tests[]{
        {"localAdventureUsesSessionCommands", localAdventureUsesSessionCommands},
        {"coopSnapshotContainsBothHands", coopSnapshotContainsBothHands},
        {"dynamicBattleViews", dynamicBattleViews},
        {"weakAndLivingTargets", weakAndLivingTargets},
        {"eventSlicesAndRestart", eventSlicesAndRestart},
        {"coopSetupsAndRestart", coopSetupsAndRestart},
        {"selectionOwnerAndVictory", selectionOwnerAndVictory},
        {"modalPageRanges", modalPageRanges},
        {"chineseSessionText", chineseSessionText},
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
