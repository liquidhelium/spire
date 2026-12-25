#pragma once

#include "spire/session/GameSession.hpp"
#include "spire/game/run/Adventure.hpp"

#include <span>
#include <variant>
#include <vector>

namespace spire::session {

[[nodiscard]] std::vector<CardView> battleCardViews(const std::vector<game::CardInstance>& cards,
                                                    const game::BattleEngine& engine);

class LocalGameSession final : public IGameSession {
public:
    [[nodiscard]] GameSnapshot snapshot() const override;
    RequestContext nextContext(ActorId playerId) override;
    void submit(RequestContext context, Request request) override;
    [[nodiscard]] std::vector<Update> drainUpdates() override;
    void disconnect() override;

private:
    struct StandaloneBattle {
        StandaloneBattle(std::uint64_t seed, std::span<PlayerSetupView> players);

        std::uint64_t seed;
        // The engine borrows card definitions for the lifetime of this battle.
        game::CardRegistry registry = game::CardRegistry::createOfficialRegistry();
        game::BattleEngine engine;
        std::vector<PlayerSetupView> openingPlayers;
    };
    using Mode = std::variant<std::monostate, game::AdventureRun, StandaloneBattle>;

    struct Result {
        SessionError error = SessionError::None;
        std::string message;
    };
    static Result fromBattle(game::CommandResult);
    static Result fromStation(game::StationCommandResult);

    Result process(ActorId, StartAdventure);
    Result process(ActorId, StartBattle);
    Result process(ActorId, StartCoopBattle);
    Result process(ActorId, PlayCard);
    Result process(ActorId, EndTurn);
    Result process(ActorId, SelectCard);
    Result process(ActorId, EnterNode);
    Result process(ActorId, ContinueAfterBattle);
    Result process(ActorId, SelectReward);
    Result process(ActorId, SkipReward);
    Result process(ActorId, RestartAdventure);
    Result process(ActorId, const ClaimFreeRelic&);
    Result process(ActorId, const BuyOffer&);
    Result process(ActorId, RestAtCampfire);
    Result process(ActorId, LeaveStation);

    [[nodiscard]] game::BattleEngine* currentBattle();
    [[nodiscard]] std::string scopeId() const;
    [[nodiscard]] GameSnapshot makeSnapshot(std::size_t eventStart) const;

    Mode mode_;
    std::vector<Update> pending_;
    std::uint64_t battleNumber_ = 0;
    std::uint64_t revision_ = 0;
    std::uint64_t nextRequestId_ = 1;
    bool inRequest_ = false;
};
} // namespace spire::session
