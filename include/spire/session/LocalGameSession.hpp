#pragma once

#include "spire/session/GameSession.hpp"
#include "spire/game/run/Adventure.hpp"
#include "spire/game/battle/BattleEngine.hpp"
#include "spire/game/battle/Card.hpp"

#include <memory>
#include <vector>

namespace spire::session {

class LocalGameSession final : public IGameSession {
public:
    LocalGameSession();
    [[nodiscard]] GameSnapshot snapshot() const override;
    void submit(RequestContext context, Request request) override;
    [[nodiscard]] std::vector<Update> drainUpdates() override;
    void disconnect() override;

private:
    void process(RequestContext,StartAdventure);
    void process(RequestContext,StartBattle);
    void process(RequestContext,StartCoopBattle);
    void process(RequestContext,PlayCard);
    void process(RequestContext,EndTurn);
    void process(RequestContext,SelectCard);
    void process(RequestContext,EnterNode);
    void process(RequestContext,ContinueAfterBattle);
    void process(RequestContext,SelectReward);
    void process(RequestContext,SkipReward);
    void process(RequestContext,RestartAdventure);
    void fail(RequestContext,SessionError,std::string);
    [[nodiscard]] GameSnapshot makeSnapshot(std::size_t eventStart)const;
    [[nodiscard]] const game::BattleEngine* currentBattle()const{return adventure_?adventure_->activeBattle():battle_.get();}

    game::CardRegistry registry_;
    std::unique_ptr<game::AdventureRun> adventure_;
    std::unique_ptr<game::BattleEngine> battle_;
    std::vector<Update> pending_;
    std::vector<game::BattleEvent> events_;
    std::vector<ActorId> playerIds_{1};
    GameSnapshot current_;
    std::uint64_t seed_=2026;
    std::uint64_t revision_=0;
    bool inRequest_=false;
};
} // namespace spire::session
