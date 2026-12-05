#pragma once

#include "game/Action.hpp"
#include "game/BattleEvent.hpp"
#include "game/Card.hpp"
#include "game/Combatant.hpp"
#include "game/Types.hpp"

#include <cstdint>
#include <deque>
#include <memory>
#include <optional>
#include <random>
#include <string>
#include <string_view>
#include <vector>

namespace spire::game {

struct PlayerSetup {
    std::string name;
    int maxHp = 80;
    int maxEnergy = 3;
    int drawPerTurn = 5;
    std::vector<std::string> starterDeckIds;
    std::unique_ptr<ICharacterPassive> passive;
    std::vector<std::unique_ptr<IRelic>> relics;
    std::optional<int> startingHp;
};

struct EnemySetup {
    std::string name;
    int maxHp = 40;
    std::unique_ptr<IEnemyAI> ai;
};

struct PlayCardCommand {
    ActorId playerId = kInvalidActorId;
    CardInstanceId cardUid = kInvalidCardInstanceId;
    std::optional<ActorId> targetId;
};

struct EndTurnCommand {
    ActorId playerId = kInvalidActorId;
};

struct CommandResult {
    bool ok = false;
    CommandError error = CommandError::None;
    std::string debugMessage;
    std::vector<BattleEvent> events;
};

class BattleEngine {
public:
    static constexpr std::size_t kMaxActionsPerFlush = 1024;

    BattleEngine(const CardRegistry& registry, std::uint64_t seed);
    BattleEngine(const CardRegistry&&, std::uint64_t) = delete;

    ActorId addPlayer(PlayerSetup setup);
    ActorId addEnemy(EnemySetup setup);

    CommandResult startBattle();
    CommandResult submitPlayCard(const PlayCardCommand& cmd);
    CommandResult submitEndTurn(const EndTurnCommand& cmd);

    void enqueueBottom(std::unique_ptr<IAction> action);
    void enqueueTop(std::unique_ptr<IAction> action);
    void emitEvent(BattleEvent event);
    void dispatchTrigger(TriggerTiming timing,
                         const BattleEvent& event,
                         std::optional<ActorId> scopedPlayerId = std::nullopt);

    [[nodiscard]] int previewDamage(ActorId sourceId,
                                    std::optional<ActorId> targetId,
                                    int baseAmount,
                                    bool piercing = false) const;

    [[nodiscard]] BattlePhase phase() const { return phase_; }
    [[nodiscard]] int round() const { return round_; }
    [[nodiscard]] const std::vector<PlayerState>& players() const { return players_; }
    [[nodiscard]] const std::vector<EnemyState>& enemies() const { return enemies_; }
    [[nodiscard]] const std::vector<BattleEvent>& eventLog() const { return eventLog_; }

    [[nodiscard]] const CardDef* findCardDefinition(std::string_view id) const { return registry_.find(id); }
    [[nodiscard]] Actor* findActor(ActorId id);
    [[nodiscard]] const Actor* findActor(ActorId id) const;
    [[nodiscard]] PlayerState* findPlayer(ActorId id);
    [[nodiscard]] const PlayerState* findPlayer(ActorId id) const;
    [[nodiscard]] EnemyState* findEnemy(ActorId id);
    [[nodiscard]] const EnemyState* findEnemy(ActorId id) const;
    [[nodiscard]] std::mt19937_64& rng() { return rng_; }

private:
    friend class DamageAction;
    friend class TriggerPoisonAction;

    [[nodiscard]] int computeModifiedDamage(ActorId sourceId,
                                            const Actor* target,
                                            int baseAmount,
                                            bool piercing) const;
    void applyDamage(ActorId sourceId, ActorId targetId, int amount, bool piercing);
    void beginPlayerTurn();
    void executeEnemyTurn();
    void tryAdvanceFromPlayerTurn();
    void drainActionQueue();
    void refreshReactiveIntents();
    void decideAllEnemyIntents();
    [[nodiscard]] std::optional<BattlePhase> battleOutcome() const;
    bool checkBattleEnd();
    [[nodiscard]] bool allLivingPlayersEndedTurn() const;
    [[nodiscard]] std::vector<BattleEvent> sliceEvents(std::size_t startIndex) const;
    CommandResult rejectCommand(const PlayCardCommand& cmd,
                                CommandError error,
                                std::string message,
                                std::size_t eventStart);
    CommandResult rejectEndTurn(const EndTurnCommand& cmd,
                                CommandError error,
                                std::string message,
                                std::size_t eventStart);

    const CardRegistry& registry_;
    std::mt19937_64 rng_;
    BattlePhase phase_ = BattlePhase::NotStarted;
    int round_ = 0;
    ActorId nextActorId_ = 1;
    CardInstanceId nextCardUid_ = 1;
    std::vector<PlayerState> players_;
    std::vector<EnemyState> enemies_;
    std::deque<std::unique_ptr<IAction>> actionQueue_;
    std::vector<BattleEvent> eventLog_;
    bool resolvingCommand_ = false;
};

} // namespace spire::game
