#include "spire/session/LocalGameSession.hpp"
#include "spire/net/RemoteGameSession.hpp"

#include <algorithm>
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
    session.submit({3,3,snapshot.scopeId,1},session::PlayCard{snapshot.hand.front().uid,snapshot.enemies.front().id});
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

void hostRemoteRoundTripAndBroadcast(){
    auto hostConnection=std::make_shared<CaptureConnection>();
    auto observerConnection=std::make_shared<CaptureConnection>();
    auto clientConnection=std::make_shared<CaptureConnection>();
    net::HostGameSession host;host.attach(1,hostConnection);host.attach(2,observerConnection);
    net::RemoteGameSession remote(clientConnection);
    session::PlayerSetupView player;player.id=1;player.name="Remote";player.deckIds=game::starterDeck(game::CharacterId::BigFatFish);
    remote.submit({41,1,"",1},session::StartBattle{player,9});
    requireSession(clientConnection->frames.size()==1,"client request not sent");
    const auto requestBytes=payload(clientConnection->frames[0]);
    const auto decoded=net::MessageCodec::decode(requestBytes);
    requireSession(decoded&&decoded->request&&decoded->context.playerId==1,"request codec rejected StartBattle");
    host.receive(1,requestBytes);
    requireSession(hostConnection->frames.size()==1,"host response not sent");
    requireSession(observerConnection->frames.size()==1,"host did not broadcast snapshot");
    remote.receive(payload(hostConnection->frames[0]));
    const auto updates=remote.drainUpdates();
    requireSession(updates.size()==1&&updates[0].accepted,"remote update rejected");
    requireSession(remote.snapshot().hand.size()==5&&remote.snapshot().scopeId=="battle:9","remote snapshot not synchronized");
}
}

void runSessionTests(){
    struct Test { const char* name; void(*run)(); };
    const Test tests[]={{"localAdventureUsesSessionCommands",localAdventureUsesSessionCommands},{"coopSnapshotContainsBothHands",coopSnapshotContainsBothHands},{"hostRemoteRoundTripAndBroadcast",hostRemoteRoundTripAndBroadcast}};
    for(const auto& test:tests){test.run();std::cout<<"[PASS] "<<test.name<<'\n';}
}
