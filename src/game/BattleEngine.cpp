#include "game/BattleEngine.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <sstream>
#include <utility>

namespace spire::game {
namespace {

struct ScopedResolutionGuard {
    bool& flag;
    explicit ScopedResolutionGuard(bool& target) : flag(target) { flag = true; }
    ~ScopedResolutionGuard() { flag = false; }
    ScopedResolutionGuard(const ScopedResolutionGuard&) = delete;
    ScopedResolutionGuard& operator=(const ScopedResolutionGuard&) = delete;
};

} // namespace

BasicAttackEnemyAI::BasicAttackEnemyAI(int attackDamage, std::string attackLabel)
    : attackDamage_(attackDamage), attackLabel_(std::move(attackLabel)) {}

EnemyIntent BasicAttackEnemyAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    for (const auto& player : engine.players()) {
        if (player.isAlive()) {
            return EnemyIntent{attackLabel_, attackDamage_, true, player.id};
        }
    }
    return EnemyIntent{"待机", 0, false, kInvalidActorId};
}

void BasicAttackEnemyAI::enqueueIntentActions(BattleEngine& engine,
                                              EnemyState& self,
                                              const EnemyIntent& intent) {
    ActorId targetId = intent.preferredTargetId;
    const auto* preferred = engine.findPlayer(targetId);
    if (!preferred || !preferred->isAlive()) {
        targetId = kInvalidActorId;
        for (const auto& player : engine.players()) {
            if (player.isAlive()) {
                targetId = player.id;
                break;
            }
        }
    }
    if (targetId != kInvalidActorId && intent.primaryValue > 0) {
        engine.enqueueBottom(std::make_unique<DamageAction>(self.id, targetId, intent.primaryValue, false));
    }
}

BattleEngine::BattleEngine(const CardRegistry& registry, std::uint64_t seed)
    : registry_(registry), rng_(seed) {}

ActorId BattleEngine::addPlayer(PlayerSetup setup) {
    PlayerState player;
    player.id = nextActorId_++;
    player.name = std::move(setup.name);
    player.team = Team::Player;
    const int safeMaxHp = std::max(1, setup.maxHp);
    player.hp = setup.startingHp.has_value()
        ? std::clamp(*setup.startingHp, 1, safeMaxHp)
        : safeMaxHp;
    player.maxHp = safeMaxHp;
    player.energy = 0;
    player.maxEnergy = setup.maxEnergy;
    player.drawPerTurn = setup.drawPerTurn;
    player.passive = std::move(setup.passive);
    player.relics = std::move(setup.relics);

    for (const auto& cardId : setup.starterDeckIds) {
        if (const CardDef* def = registry_.find(cardId)) {
            player.deck.addToDrawPile(CardInstance{
                .uid = nextCardUid_++,
                .ownerId = player.id,
                .def = def,
                .costOverride = std::nullopt,
            });
        }
    }

    const ActorId assignedId = player.id;
    players_.push_back(std::move(player));
    return assignedId;
}

ActorId BattleEngine::addEnemy(EnemySetup setup) {
    EnemyState enemy;
    enemy.id = nextActorId_++;
    enemy.name = std::move(setup.name);
    enemy.team = Team::Enemy;
    enemy.hp = setup.maxHp;
    enemy.maxHp = setup.maxHp;
    enemy.ai = std::move(setup.ai);

    const ActorId assignedId = enemy.id;
    enemies_.push_back(std::move(enemy));
    return assignedId;
}

CommandResult BattleEngine::startBattle() {
    const std::size_t eventStart = eventLog_.size();
    if (resolvingCommand_) {
        return {false, CommandError::ReentrancyNotAllowed,
                "Cannot call startBattle re-entrantly while resolving a command", {}};
    }
    if (phase_ != BattlePhase::NotStarted) {
        return {false, CommandError::BattleNotActive, "Battle already started", {}};
    }
    if (players_.empty() || enemies_.empty()) {
        return {false, CommandError::BattleNotActive, "Battle requires at least 1 player and 1 enemy", {}};
    }

    ScopedResolutionGuard guard(resolvingCommand_);

    for (auto& player : players_) {
        player.deck.shuffleDrawPile(rng_);
    }
    decideAllEnemyIntents();

    BattleEvent started;
    started.type = BattleEventType::BattleStarted;
    started.round = 0;
    emitEvent(started);

    dispatchTrigger(TriggerTiming::OnBattleStart, started);
    drainActionQueue();
    if (checkBattleEnd()) {
        return {true, CommandError::None, "OK", sliceEvents(eventStart)};
    }

    round_ = 1;
    beginPlayerTurn();
    return {true, CommandError::None, "OK", sliceEvents(eventStart)};
}

CommandResult BattleEngine::submitPlayCard(const PlayCardCommand& cmd) {
    const std::size_t eventStart = eventLog_.size();

    if (resolvingCommand_) {
        return rejectCommand(cmd, CommandError::ReentrancyNotAllowed,
                             "Cannot submitPlayCard re-entrantly while resolving another command",
                             eventStart);
    }
    if (phase_ == BattlePhase::NotStarted || phase_ == BattlePhase::Victory || phase_ == BattlePhase::Defeat) {
        return rejectCommand(cmd, CommandError::BattleNotActive, "Battle is not active", eventStart);
    }
    if (phase_ != BattlePhase::PlayerTurn) {
        return rejectCommand(cmd, CommandError::NotPlayerTurn, "Cannot play card outside PlayerTurn", eventStart);
    }

    auto* player = findPlayer(cmd.playerId);
    if (!player) {
        std::ostringstream oss;
        oss << "Unknown player id " << cmd.playerId;
        return rejectCommand(cmd, CommandError::InvalidPlayer, oss.str(), eventStart);
    }
    if (!player->isAlive()) {
        return rejectCommand(cmd, CommandError::PlayerDead, "Dead player cannot play cards", eventStart);
    }
    if (player->endedTurn) {
        return rejectCommand(cmd, CommandError::PlayerAlreadyEndedTurn, "Player already ended turn", eventStart);
    }

    const CardInstance* handCard = player->deck.findInHand(cmd.cardUid);
    if (!handCard) {
        for (const auto& other : players_) {
            if (other.id != cmd.playerId && other.deck.findInHand(cmd.cardUid) != nullptr) {
                std::ostringstream oss;
                oss << "Card uid " << cmd.cardUid << " belongs to player " << other.id;
                return rejectCommand(cmd, CommandError::CardNotOwnedByPlayer, oss.str(), eventStart);
            }
        }
        std::ostringstream oss;
        oss << "Card uid " << cmd.cardUid << " is not in player " << cmd.playerId << " hand";
        return rejectCommand(cmd, CommandError::CardNotInHand, oss.str(), eventStart);
    }
    if (handCard->ownerId != cmd.playerId) {
        return rejectCommand(cmd, CommandError::CardNotOwnedByPlayer, "Card owner mismatch", eventStart);
    }
    if (!handCard->def) {
        return rejectCommand(cmd, CommandError::CardNotInHand, "Card has null definition", eventStart);
    }

    const int cost = handCard->effectiveCost();
    if (player->energy < cost) {
        std::ostringstream oss;
        oss << "Not enough energy: need " << cost << ", have " << player->energy;
        return rejectCommand(cmd, CommandError::NotEnoughEnergy, oss.str(), eventStart);
    }

    const TargetType targetType = handCard->def->target;
    if (requiresExplicitTarget(targetType)) {
        if (!cmd.targetId.has_value()) {
            return rejectCommand(cmd, CommandError::MissingTarget, "Card requires an explicit target", eventStart);
        }
        const Actor* target = findActor(*cmd.targetId);
        if (!target) {
            std::ostringstream oss;
            oss << "Invalid target id " << *cmd.targetId;
            return rejectCommand(cmd, CommandError::InvalidTarget, oss.str(), eventStart);
        }
        if (!target->isAlive()) {
            std::ostringstream oss;
            oss << "Target id " << *cmd.targetId << " is already dead";
            return rejectCommand(cmd, CommandError::TargetDead, oss.str(), eventStart);
        }
        const Team expectedTeam = targetType == TargetType::SingleEnemy ? Team::Enemy : Team::Player;
        if (target->team != expectedTeam) {
            std::ostringstream oss;
            oss << "Target id " << *cmd.targetId << " has wrong team for " << toString(targetType);
            return rejectCommand(cmd, CommandError::TargetWrongTeam, oss.str(), eventStart);
        }
    } else if (cmd.targetId.has_value()) {
        std::ostringstream oss;
        oss << "Target type " << toString(targetType) << " does not accept an explicit target";
        return rejectCommand(cmd, CommandError::UnexpectedTarget, oss.str(), eventStart);
    }

    ScopedResolutionGuard guard(resolvingCommand_);

    if (cost != 0) {
        player->energy -= cost;
        BattleEvent energyEvent;
        energyEvent.type = BattleEventType::EnergyChanged;
        energyEvent.round = round_;
        energyEvent.targetId = player->id;
        energyEvent.value = -cost;
        energyEvent.secondaryValue = player->energy;
        emitEvent(std::move(energyEvent));
    }

    auto playedOpt = player->deck.removeFromHand(cmd.cardUid);
    if (!playedOpt.has_value()) {
        return rejectCommand(cmd, CommandError::CardNotInHand, "Failed to remove card from hand", eventStart);
    }
    CardInstance played = std::move(*playedOpt);

    BattleEvent playedEvent;
    playedEvent.type = BattleEventType::CardPlayed;
    playedEvent.round = round_;
    playedEvent.sourceId = cmd.playerId;
    playedEvent.targetId = cmd.targetId.value_or(kInvalidActorId);
    playedEvent.cardUid = played.uid;
    playedEvent.cardDefId = played.def->id;
    playedEvent.value = cost;
    emitEvent(playedEvent);

    EffectContext ctx{*this, cmd.playerId, cmd.targetId, &played};
    for (const auto& effect : played.def->effects) {
        if (effect) {
            effect->enqueue(ctx);
        }
    }

    dispatchTrigger(TriggerTiming::OnCardPlayed, playedEvent, cmd.playerId);
    drainActionQueue();

    player = findPlayer(cmd.playerId);
    const PileType destPile = played.def->exhausts ? PileType::Exhaust : PileType::Discard;
    if (player) {
        if (played.def->exhausts) {
            player->deck.addToExhaustPile(played);
        } else {
            player->deck.addToDiscardPile(played);
        }
    }
    BattleEvent movedEvent;
    movedEvent.type = BattleEventType::CardMoved;
    movedEvent.round = round_;
    movedEvent.sourceId = cmd.playerId;
    movedEvent.targetId = cmd.playerId;
    movedEvent.cardUid = played.uid;
    movedEvent.cardDefId = played.def->id;
    movedEvent.fromPile = PileType::Hand;
    movedEvent.toPile = destPile;
    emitEvent(std::move(movedEvent));

    if (checkBattleEnd()) {
        return {true, CommandError::None, "OK", sliceEvents(eventStart)};
    }

    refreshReactiveIntents();
    tryAdvanceFromPlayerTurn();

    return {true, CommandError::None, "OK", sliceEvents(eventStart)};
}

CommandResult BattleEngine::submitEndTurn(const EndTurnCommand& cmd) {
    const std::size_t eventStart = eventLog_.size();

    if (resolvingCommand_) {
        return rejectEndTurn(cmd, CommandError::ReentrancyNotAllowed,
                             "Cannot submitEndTurn re-entrantly while resolving another command",
                             eventStart);
    }
    if (phase_ == BattlePhase::NotStarted || phase_ == BattlePhase::Victory || phase_ == BattlePhase::Defeat) {
        return rejectEndTurn(cmd, CommandError::BattleNotActive, "Battle is not active", eventStart);
    }
    if (phase_ != BattlePhase::PlayerTurn) {
        return rejectEndTurn(cmd, CommandError::NotPlayerTurn, "Cannot end turn outside PlayerTurn", eventStart);
    }

    auto* player = findPlayer(cmd.playerId);
    if (!player) {
        std::ostringstream oss;
        oss << "Unknown player id " << cmd.playerId;
        return rejectEndTurn(cmd, CommandError::InvalidPlayer, oss.str(), eventStart);
    }
    if (!player->isAlive()) {
        return rejectEndTurn(cmd, CommandError::PlayerDead, "Dead player cannot end turn", eventStart);
    }
    if (player->endedTurn) {
        return rejectEndTurn(cmd, CommandError::PlayerAlreadyEndedTurn, "Player already ended turn", eventStart);
    }

    ScopedResolutionGuard guard(resolvingCommand_);

    player->endedTurn = true;
    BattleEvent endedEvent;
    endedEvent.type = BattleEventType::PlayerEndedTurn;
    endedEvent.round = round_;
    endedEvent.sourceId = cmd.playerId;
    emitEvent(endedEvent);

    dispatchTrigger(TriggerTiming::OnTurnEnd, endedEvent, cmd.playerId);
    enqueueBottom(std::make_unique<DiscardHandAction>(cmd.playerId));
    drainActionQueue();

    player = findPlayer(cmd.playerId);
    if (!checkBattleEnd() && player && player->isAlive()) {
        enqueueBottom(std::make_unique<DecayTurnEndStatusesAction>(cmd.playerId));
        drainActionQueue();
    }

    tryAdvanceFromPlayerTurn();

    return {true, CommandError::None, "OK", sliceEvents(eventStart)};
}

void BattleEngine::enqueueBottom(std::unique_ptr<IAction> action) {
    if (action) {
        actionQueue_.push_back(std::move(action));
    }
}

void BattleEngine::enqueueTop(std::unique_ptr<IAction> action) {
    if (action) {
        actionQueue_.push_front(std::move(action));
    }
}

void BattleEngine::emitEvent(BattleEvent event) {
    eventLog_.push_back(std::move(event));
}

void BattleEngine::dispatchTrigger(TriggerTiming timing,
                                   const BattleEvent& event,
                                   std::optional<ActorId> scopedPlayerId) {
    // Fixed priority per timing: Character Passive -> Relics (equip order) -> Statuses (insertion order).
    for (std::size_t pIdx = 0; pIdx < players_.size(); ++pIdx) {
        auto& player = players_[pIdx];
        if (scopedPlayerId.has_value() && player.id != *scopedPlayerId) {
            continue;
        }
        if (!player.isAlive()) {
            continue;
        }
        if (player.passive) {
            player.passive->onTrigger(timing, event, *this, player.id);
        }
        for (std::size_t rIdx = 0; rIdx < players_[pIdx].relics.size(); ++rIdx) {
            if (players_[pIdx].relics[rIdx]) {
                players_[pIdx].relics[rIdx]->onTrigger(timing, event, *this, players_[pIdx].id);
            }
        }
    }
}

int BattleEngine::computeModifiedDamage(ActorId sourceId,
                                        const Actor* target,
                                        int baseAmount,
                                        bool piercing) const {
    if (baseAmount < 0 || (piercing && baseAmount == 0)) {
        return 0;
    }
    std::int64_t effective64 = static_cast<std::int64_t>(baseAmount);
    if (!piercing) {
        if (const Actor* source = findActor(sourceId)) {
            effective64 += static_cast<std::int64_t>(source->statusStacks(StatusType::Strength));
            effective64 = std::max<std::int64_t>(0, effective64);
            if (source->statusStacks(StatusType::Weak) > 0) {
                effective64 = (effective64 * 3) / 4;
            }
        }
        if (target && target->statusStacks(StatusType::Vulnerable) > 0) {
            effective64 = (effective64 * 3) / 2;
        }
        effective64 = std::clamp<std::int64_t>(
            effective64, 0, static_cast<std::int64_t>(std::numeric_limits<int>::max()));
    }
    return static_cast<int>(effective64);
}

int BattleEngine::previewDamage(ActorId sourceId,
                                std::optional<ActorId> targetId,
                                int baseAmount,
                                bool piercing) const {
    const Actor* target = nullptr;
    if (targetId.has_value()) {
        const Actor* candidate = findActor(*targetId);
        if (candidate && candidate->isAlive()) {
            target = candidate;
        }
    }
    return computeModifiedDamage(sourceId, target, baseAmount, piercing);
}

void BattleEngine::applyDamage(ActorId sourceId, ActorId targetId, int amount, bool piercing) {
    if (amount < 0 || (piercing && amount == 0)) {
        return;
    }
    Actor* target = findActor(targetId);
    if (!target || !target->isAlive()) {
        return;
    }

    const int effective = computeModifiedDamage(sourceId, target, amount, piercing);

    int blocked = 0;
    int hpLost = 0;
    if (piercing) {
        hpLost = std::min(target->hp, effective);
    } else {
        blocked = std::min(target->block, effective);
        target->block -= blocked;
        const int remaining = effective - blocked;
        hpLost = std::min(target->hp, remaining);
    }
    target->hp -= hpLost;

    BattleEvent dmgEvent;
    dmgEvent.type = BattleEventType::DamageDealt;
    dmgEvent.round = round_;
    dmgEvent.sourceId = sourceId;
    dmgEvent.targetId = targetId;
    dmgEvent.value = effective;
    dmgEvent.secondaryValue = blocked;
    dmgEvent.tertiaryValue = hpLost;
    dmgEvent.flag = piercing;
    emitEvent(dmgEvent);

    dispatchTrigger(TriggerTiming::OnAfterDamageTaken, dmgEvent);

    target = findActor(targetId);
    if (target && !target->isAlive()) {
        BattleEvent diedEvent;
        diedEvent.type = BattleEventType::ActorDied;
        diedEvent.round = round_;
        diedEvent.targetId = target->id;
        diedEvent.detail = target->name;
        emitEvent(std::move(diedEvent));
    }
}

Actor* BattleEngine::findActor(ActorId id) {
    if (auto* p = findPlayer(id)) {
        return p;
    }
    return findEnemy(id);
}

const Actor* BattleEngine::findActor(ActorId id) const {
    if (const auto* p = findPlayer(id)) {
        return p;
    }
    return findEnemy(id);
}

PlayerState* BattleEngine::findPlayer(ActorId id) {
    for (auto& player : players_) {
        if (player.id == id) {
            return &player;
        }
    }
    return nullptr;
}

const PlayerState* BattleEngine::findPlayer(ActorId id) const {
    for (const auto& player : players_) {
        if (player.id == id) {
            return &player;
        }
    }
    return nullptr;
}

EnemyState* BattleEngine::findEnemy(ActorId id) {
    for (auto& enemy : enemies_) {
        if (enemy.id == id) {
            return &enemy;
        }
    }
    return nullptr;
}

const EnemyState* BattleEngine::findEnemy(ActorId id) const {
    for (const auto& enemy : enemies_) {
        if (enemy.id == id) {
            return &enemy;
        }
    }
    return nullptr;
}

void BattleEngine::beginPlayerTurn() {
    phase_ = BattlePhase::PlayerTurn;

    BattleEvent turnStart;
    turnStart.type = BattleEventType::TurnStarted;
    turnStart.round = round_;
    turnStart.detail = "PlayerTurn";
    emitEvent(turnStart);

    for (auto& player : players_) {
        if (!player.isAlive()) {
            continue;
        }
        player.endedTurn = false;
        if (round_ > 1) {
            enqueueBottom(std::make_unique<ClearBlockAction>(player.id));
        }
        enqueueBottom(std::make_unique<TriggerPoisonAction>(player.id));
    }
    drainActionQueue();
    if (checkBattleEnd()) {
        return;
    }

    for (auto& player : players_) {
        if (!player.isAlive()) {
            continue;
        }
        const int delta = player.maxEnergy - player.energy;
        player.energy = player.maxEnergy;
        if (delta != 0) {
            BattleEvent energyEvent;
            energyEvent.type = BattleEventType::EnergyChanged;
            energyEvent.round = round_;
            energyEvent.targetId = player.id;
            energyEvent.value = delta;
            energyEvent.secondaryValue = player.energy;
            emitEvent(std::move(energyEvent));
        }
    }

    dispatchTrigger(TriggerTiming::OnTurnStart, turnStart);

    for (const auto& player : players_) {
        if (player.isAlive()) {
            enqueueBottom(std::make_unique<DrawCardAction>(player.id, player.drawPerTurn));
        }
    }
    drainActionQueue();
    if (checkBattleEnd()) {
        return;
    }
    refreshReactiveIntents();
}

void BattleEngine::tryAdvanceFromPlayerTurn() {
    if (phase_ != BattlePhase::PlayerTurn) {
        return;
    }
    if (checkBattleEnd()) {
        return;
    }
    if (allLivingPlayersEndedTurn()) {
        BattleEvent turnEndEvent;
        turnEndEvent.type = BattleEventType::TurnEnded;
        turnEndEvent.round = round_;
        turnEndEvent.detail = "PlayerTurn";
        emitEvent(std::move(turnEndEvent));

        executeEnemyTurn();
    }
}

void BattleEngine::executeEnemyTurn() {
    phase_ = BattlePhase::EnemyTurn;

    BattleEvent enemyTurnStart;
    enemyTurnStart.type = BattleEventType::TurnStarted;
    enemyTurnStart.round = round_;
    enemyTurnStart.detail = "EnemyTurn";
    emitEvent(std::move(enemyTurnStart));

    for (std::size_t i = 0; i < enemies_.size(); ++i) {
        if (checkBattleEnd()) {
            return;
        }
        if (!enemies_[i].isAlive()) {
            continue;
        }
        const ActorId enemyId = enemies_[i].id;
        enqueueBottom(std::make_unique<ClearBlockAction>(enemyId));
        enqueueBottom(std::make_unique<TriggerPoisonAction>(enemyId));
        drainActionQueue();

        if (checkBattleEnd()) {
            return;
        }
        if (!enemies_[i].isAlive()) {
            continue;
        }

        enqueueBottom(std::make_unique<EnemyActAction>(enemyId));
        drainActionQueue();

        if (checkBattleEnd()) {
            return;
        }
        if (enemies_[i].isAlive()) {
            enqueueBottom(std::make_unique<DecayTurnEndStatusesAction>(enemyId));
            drainActionQueue();
        }
    }

    if (checkBattleEnd()) {
        return;
    }

    BattleEvent enemyTurnEnd;
    enemyTurnEnd.type = BattleEventType::TurnEnded;
    enemyTurnEnd.round = round_;
    enemyTurnEnd.detail = "EnemyTurn";
    emitEvent(std::move(enemyTurnEnd));

    decideAllEnemyIntents();
    ++round_;
    beginPlayerTurn();
}

void BattleEngine::drainActionQueue() {
    std::size_t steps = 0;
    while (!actionQueue_.empty() && steps < kMaxActionsPerFlush) {
        if (phase_ == BattlePhase::Victory || phase_ == BattlePhase::Defeat || battleOutcome().has_value()) {
            actionQueue_.clear();
            break;
        }
        auto action = std::move(actionQueue_.front());
        actionQueue_.pop_front();
        action->execute(*this);
        ++steps;
    }
    if (steps >= kMaxActionsPerFlush || battleOutcome().has_value()) {
        actionQueue_.clear();
    }
}

void BattleEngine::refreshReactiveIntents() {
    for (auto& enemy : enemies_) {
        if (!enemy.isAlive() || !enemy.ai) {
            continue;
        }
        EnemyIntent updated = enemy.intent;
        if (enemy.ai->refreshIntentOnStateChange(*this, enemy, updated)) {
            enemy.intent = std::move(updated);
            BattleEvent intentEvent;
            intentEvent.type = BattleEventType::EnemyIntentUpdated;
            intentEvent.round = round_;
            intentEvent.sourceId = enemy.id;
            intentEvent.targetId = enemy.intent.preferredTargetId;
            intentEvent.value = enemy.intent.primaryValue;
            intentEvent.flag = enemy.intent.isAttack;
            intentEvent.detail = enemy.intent.label;
            emitEvent(std::move(intentEvent));
        }
    }
}

void BattleEngine::decideAllEnemyIntents() {
    for (auto& enemy : enemies_) {
        if (!enemy.isAlive() || !enemy.ai) {
            continue;
        }
        enemy.intent = enemy.ai->decideIntent(*this, enemy);
        BattleEvent intentEvent;
        intentEvent.type = BattleEventType::EnemyIntentUpdated;
        intentEvent.round = round_;
        intentEvent.sourceId = enemy.id;
        intentEvent.targetId = enemy.intent.preferredTargetId;
        intentEvent.value = enemy.intent.primaryValue;
        intentEvent.flag = enemy.intent.isAttack;
        intentEvent.detail = enemy.intent.label;
        emitEvent(std::move(intentEvent));
    }
}

std::optional<BattlePhase> BattleEngine::battleOutcome() const {
    const bool anyEnemyAlive = std::any_of(enemies_.begin(), enemies_.end(),
                                           [](const EnemyState& e) { return e.isAlive(); });
    if (!anyEnemyAlive) {
        return BattlePhase::Victory;
    }
    const bool anyPlayerAlive = std::any_of(players_.begin(), players_.end(),
                                            [](const PlayerState& p) { return p.isAlive(); });
    if (!anyPlayerAlive) {
        return BattlePhase::Defeat;
    }
    return std::nullopt;
}

bool BattleEngine::checkBattleEnd() {
    if (phase_ == BattlePhase::Victory || phase_ == BattlePhase::Defeat) {
        return true;
    }
    const auto outcome = battleOutcome();
    if (!outcome.has_value()) {
        return false;
    }
    phase_ = *outcome;
    BattleEvent endEvent;
    endEvent.type = BattleEventType::BattleEnded;
    endEvent.round = round_;
    endEvent.flag = (phase_ == BattlePhase::Victory);
    endEvent.detail = phase_ == BattlePhase::Victory ? "Victory" : "Defeat";
    emitEvent(std::move(endEvent));
    return true;
}

bool BattleEngine::allLivingPlayersEndedTurn() const {
    for (const auto& player : players_) {
        if (player.isAlive() && !player.endedTurn) {
            return false;
        }
    }
    return true;
}

std::vector<BattleEvent> BattleEngine::sliceEvents(std::size_t startIndex) const {
    if (startIndex >= eventLog_.size()) {
        return {};
    }
    return std::vector<BattleEvent>(eventLog_.begin() + static_cast<std::ptrdiff_t>(startIndex),
                                    eventLog_.end());
}

CommandResult BattleEngine::rejectCommand(const PlayCardCommand& cmd,
                                          CommandError error,
                                          std::string message,
                                          std::size_t eventStart) {
    BattleEvent rejected;
    rejected.type = BattleEventType::CommandRejected;
    rejected.round = round_;
    rejected.sourceId = cmd.playerId;
    rejected.targetId = cmd.targetId.value_or(kInvalidActorId);
    rejected.cardUid = cmd.cardUid;
    rejected.error = error;
    rejected.detail = message;
    emitEvent(std::move(rejected));
    return {false, error, std::move(message), sliceEvents(eventStart)};
}

CommandResult BattleEngine::rejectEndTurn(const EndTurnCommand& cmd,
                                          CommandError error,
                                          std::string message,
                                          std::size_t eventStart) {
    BattleEvent rejected;
    rejected.type = BattleEventType::CommandRejected;
    rejected.round = round_;
    rejected.sourceId = cmd.playerId;
    rejected.error = error;
    rejected.detail = message;
    emitEvent(std::move(rejected));
    return {false, error, std::move(message), sliceEvents(eventStart)};
}

} // namespace spire::game
