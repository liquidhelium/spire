#pragma once

#include "spire/game/battle/Action.hpp"
#include "spire/game/battle/BattleEvent.hpp"
#include "spire/game/battle/Card.hpp"
#include "spire/game/battle/Combatant.hpp"
#include "spire/game/battle/Types.hpp"

#include <cstdint>
#include <list>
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
    std::string archetypeId;
};

struct PlayCardCommand {
    ActorId playerId = kInvalidActorId;
    CardInstanceId cardUid = kInvalidCardInstanceId;
    std::optional<ActorId> targetId;
};

struct PendingCardSelection {
    ActorId playerId;
    SelectionKind kind;
    std::vector<CardInstanceId> candidates;

    [[nodiscard]] const std::vector<CardInstance>& sourceCards(const Deck& deck) const {
        return kind == SelectionKind::RecoverDiscard ? deck.discardPile() : deck.hand();
    }
    [[nodiscard]] const char* prompt() const {
        switch (kind) {
        case SelectionKind::ExhaustHand: return "选择一张手牌量化（消耗）";
        case SelectionKind::UpgradeHand: return "选择一张手牌升级至本场战斗结束";
        case SelectionKind::RecoverDiscard: return "选择一张弃牌放到抽牌堆顶";
        }
        return "请选择卡牌";
    }
};

struct CardSelectionCommand {
    ActorId playerId;
    CardInstanceId cardUid;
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

    [[nodiscard]] const std::optional<PendingCardSelection>& pendingSelection() const { return pendingSelection_; }
    CommandResult submitCardSelection(const CardSelectionCommand& cmd);

    void enqueueBottom(std::unique_ptr<IAction> action);
    void enqueueTop(std::unique_ptr<IAction> action);
    void emitEvent(BattleEvent event);
    void emitRelicTrigger(ActorId ownerId,
                          std::string_view relicName,
                          int value = 0,
                          int secondaryValue = 0,
                          ActorId targetId = kInvalidActorId);
    int healActor(ActorId targetId, int amount);
    void addBonusDrawNextTurn(ActorId playerId, int extraCards);
    void dispatchTrigger(TriggerTiming timing,
                         const BattleEvent& event,
                         std::optional<ActorId> scopedPlayerId = std::nullopt);

    [[nodiscard]] int previewDamage(ActorId sourceId,
                                    std::optional<ActorId> targetId,
                                    int baseAmount,
                                    bool piercing = false, int strengthMultiplier = 1) const;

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
    friend class CardOperationAction;
    friend class TriggerPoisonAction;

    [[nodiscard]] int computeModifiedDamage(ActorId sourceId,
                                            const Actor* target,
                                            int baseAmount,
                                            DamageKind kind, int strengthMultiplier) const;
    void applyDamage(ActorId sourceId, ActorId targetId, int amount, DamageKind kind, int strengthMultiplier = 1);
    void emitStatusTrigger(ActorId owner, StatusType status, int stacks);
    void exhaustCard(PlayerState& player, CardInstance card);
    void finishPlayedCard();
    void requestCardSelection(ActorId owner, SelectionKind kind);
    void upgradeHand(ActorId owner);
    bool upgradeCard(Deck& deck, const CardInstance& card);
    void copyToDiscard(ActorId owner, const CardDef& def);
    void emitCardEvent(BattleEventType type, const CardInstance& card, PileType from, PileType to);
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
    std::list<std::unique_ptr<IAction>> actionQueue_;
    std::vector<BattleEvent> eventLog_;
    std::optional<PendingCardSelection> pendingSelection_;
    std::optional<CardInstance> pendingPlayedCard_;
    bool resolvingCommand_ = false;
};

} // namespace spire::game
