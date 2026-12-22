#include "spire/game/battle/BattleEngine.hpp"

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
    enemy.archetypeId = std::move(setup.archetypeId);
    enemy.team = Team::Enemy;
    enemy.hp = setup.maxHp;
    enemy.maxHp = setup.maxHp;
    enemy.ai = std::move(setup.ai);
    if (enemy.ai) {
        enemy.phase = enemy.ai->currentPhase();
    }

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
    if (pendingSelection_) {
        return {false, CommandError::PendingSelectionRequired, "Card selection required", {}};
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

    const int cost = handCard->def->isXCost ? std::max(0, player->energy) : handCard->effectiveCost();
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

    pendingPlayedCard_ = player->deck.removeFromHand(cmd.cardUid);
    const auto& played = *pendingPlayedCard_; // validated above; held outside all piles, including while paused

    BattleEvent playedEvent;
    playedEvent.type = BattleEventType::CardPlayed;
    playedEvent.round = round_;
    playedEvent.sourceId = cmd.playerId;
    playedEvent.targetId = cmd.targetId.value_or(kInvalidActorId);
    playedEvent.cardUid = played.uid;
    playedEvent.cardDefId = played.def->id;
    playedEvent.value = cost;
    emitEvent(playedEvent);

    EffectContext ctx{*this, cmd.playerId, cmd.targetId, &played, cost};
    for (const auto& effect : played.def->effects) {
        if (effect) {
            effect->enqueue(ctx);
        }
    }

    dispatchTrigger(TriggerTiming::OnCardPlayed, playedEvent, cmd.playerId);
    drainActionQueue();

    if (!pendingSelection_) finishPlayedCard();
    return {true, CommandError::None, "OK", sliceEvents(eventStart)};
}

void BattleEngine::emitCardEvent(BattleEventType type, const CardInstance& card, PileType from, PileType to) {
    BattleEvent event;
    event.type = type;
    event.round = round_;
    event.sourceId = event.targetId = card.ownerId;
    event.cardUid = card.uid;
    event.cardDefId = card.def ? card.def->id : "";
    event.fromPile = from;
    event.toPile = to;
    emitEvent(std::move(event));
}

void BattleEngine::copyToDiscard(ActorId owner, const CardDef& def) {
    if (auto* player = findPlayer(owner)) {
        CardInstance copy{nextCardUid_++, owner, &def, std::nullopt};
        player->deck.addToDiscardPile(copy);
        emitCardEvent(BattleEventType::CardCopied, copy, PileType::Hand, PileType::Discard);
    }
}

void BattleEngine::exhaustCard(PlayerState& player, CardInstance card) {
    player.deck.addToExhaustPile(card);
    emitCardEvent(BattleEventType::CardMoved, card, PileType::Hand, PileType::Exhaust);
    // Hooks may append to eventLog_; give them a stable event, not a vector reference.
    const auto moved = eventLog_.back();
    dispatchTrigger(TriggerTiming::OnCardExhausted, moved, player.id);
}

void BattleEngine::finishPlayedCard() {
    const auto played = *pendingPlayedCard_;
    pendingPlayedCard_.reset();
    auto& player = *findPlayer(played.ownerId);
    if (played.def->type == CardType::Power) {
        emitCardEvent(BattleEventType::PowerRemoved, played, PileType::Hand, PileType::Hand);
    } else if (played.def->exhausts) {
        exhaustCard(player, played);
        drainActionQueue();
    } else {
        player.deck.addToDiscardPile(played);
        emitCardEvent(BattleEventType::CardMoved, played, PileType::Hand, PileType::Discard);
    }
    if (!checkBattleEnd()) {
        refreshReactiveIntents();
        tryAdvanceFromPlayerTurn();
    }
}

void BattleEngine::requestCardSelection(ActorId owner, SelectionKind kind, bool upgradeAll) {
    auto* player = findPlayer(owner);
    if (!pendingPlayedCard_ || pendingSelection_ || !player || !player->isAlive() || battleOutcome()) return;
    const bool recover = kind == SelectionKind::RecoverDiscard;
    PendingCardSelection selection{owner, kind, recover ? PileType::Discard : PileType::Hand, {}};
    for (const auto& card : recover ? player->deck.discardPile() : player->deck.hand()) {
        if (!card.def) continue;
        if (kind == SelectionKind::UpgradeHand) {
            const auto* upgrade = registry_.findUpgraded(*card.def);
            if (!upgrade) continue;
            if (upgradeAll) {
                player->deck.upgradeInHand(card.uid, upgrade);
                emitCardEvent(BattleEventType::CardUpgraded, card, PileType::Hand, PileType::Hand);
                continue;
            }
        }
        selection.candidates.push_back(card.uid);
    }
    if (!selection.candidates.empty()) pendingSelection_ = std::move(selection);
}

CommandResult BattleEngine::submitCardSelection(const CardSelectionCommand& cmd) {
    if (resolvingCommand_) return {false, CommandError::ReentrancyNotAllowed, "Already resolving", {}};
    if (!pendingSelection_) return {false, CommandError::NoPendingSelection, "No pending selection", {}};
    const auto& selection = *pendingSelection_;
    const auto invalid = [] { return CommandResult{false, CommandError::InvalidSelection, "Invalid selection", {}}; };
    if (cmd.playerId != selection.playerId ||
        std::find(selection.candidates.begin(), selection.candidates.end(), cmd.cardUid) == selection.candidates.end()) return invalid();

    ScopedResolutionGuard guard(resolvingCommand_);
    const auto start = eventLog_.size();
    auto& player = *findPlayer(cmd.playerId);
    switch (selection.kind) {
    case SelectionKind::ExhaustHand: {
        auto card = player.deck.removeFromHand(cmd.cardUid);
        if (!card) return invalid();
        exhaustCard(player, *card);
        if (card->def->type == CardType::Status || card->def->type == CardType::Attack)
            enqueueTop(std::make_unique<DrawCardAction>(player.id, 1));
        break;
    }
    case SelectionKind::UpgradeHand: {
        const auto* card = player.deck.findInHand(cmd.cardUid);
        if (!card || !card->def || !player.deck.upgradeInHand(cmd.cardUid, registry_.findUpgraded(*card->def))) return invalid();
        emitCardEvent(BattleEventType::CardUpgraded, *card, PileType::Hand, PileType::Hand);
        break;
    }
    case SelectionKind::RecoverDiscard: {
        auto card = player.deck.removeFromDiscard(cmd.cardUid);
        if (!card) return invalid();
        player.deck.addToDrawPileTop(*card);
        emitCardEvent(BattleEventType::CardMoved, *card, PileType::Discard, PileType::Draw);
        break;
    }
    }
    pendingSelection_.reset();
    drainActionQueue();
    if (!pendingSelection_) finishPlayedCard();
    return {true, CommandError::None, "OK", sliceEvents(start)};
}

CommandResult BattleEngine::submitEndTurn(const EndTurnCommand& cmd) {
    const std::size_t eventStart = eventLog_.size();

    if (resolvingCommand_) {
        return rejectEndTurn(cmd, CommandError::ReentrancyNotAllowed,
                             "Cannot submitEndTurn re-entrantly while resolving another command",
                             eventStart);
    }
    if (pendingSelection_) {
        return {false, CommandError::PendingSelectionRequired, "Card selection required", {}};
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

void BattleEngine::emitRelicTrigger(ActorId ownerId,
                                    std::string_view relicName,
                                    int value,
                                    int secondaryValue,
                                    ActorId targetId) {
    BattleEvent event;
    event.type = BattleEventType::RelicTriggered;
    event.round = round_;
    event.sourceId = ownerId;
    event.targetId = targetId == kInvalidActorId ? ownerId : targetId;
    event.value = value;
    event.secondaryValue = secondaryValue;
    event.detail = std::string(relicName);
    emitEvent(std::move(event));
}

int BattleEngine::healActor(ActorId targetId, int amount) {
    if (amount <= 0) {
        return 0;
    }
    Actor* target = findActor(targetId);
    if (!target || !target->isAlive()) {
        return 0;
    }
    const int missing = std::max(0, target->maxHp - target->hp);
    const int healed = std::min(amount, missing);
    target->hp += healed;
    return healed;
}

void BattleEngine::addBonusDrawNextTurn(ActorId playerId, int extraCards) {
    if (extraCards <= 0) {
        return;
    }
    if (auto* player = findPlayer(playerId); player && player->isAlive()) {
        player->bonusDrawNextTurn = clampAmount(static_cast<std::int64_t>(player->bonusDrawNextTurn) + extraCards);
    }
}

void BattleEngine::emitStatusTrigger(ActorId owner, StatusType status, int stacks) {
    BattleEvent event;
    event.type = BattleEventType::StatusTriggered;
    event.round = round_;
    event.sourceId = event.targetId = owner;
    event.status = status;
    event.value = stacks;
    emitEvent(std::move(event));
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
        if (timing == TriggerTiming::OnCardExhausted) {
            const auto& owner = players_[pIdx];
            const int stacks = owner.statusStacks(StatusType::BlockOnExhaust);
            if (stacks > 0) {
                // Mandatory pile-entry reaction, including on the killing blow.
                emitStatusTrigger(owner.id, StatusType::BlockOnExhaust, stacks);
                GainBlockAction gain(owner.id, owner.id, stacks);
                gain.execute(*this);
            }
        }
    }
}

int BattleEngine::computeModifiedDamage(ActorId sourceId,
                                        const Actor* target,
                                        int baseAmount,
                                        DamageKind kind, int strengthMultiplier) const {
    if (baseAmount < 0) {
        return 0;
    }
    std::int64_t effective64 = static_cast<std::int64_t>(baseAmount);
    if (kind == DamageKind::Attack) {
        if (const Actor* source = findActor(sourceId)) {
            effective64 += static_cast<std::int64_t>(source->statusStacks(StatusType::Strength)) * strengthMultiplier;
            effective64 = std::max<std::int64_t>(0, effective64);
            if (source->statusStacks(StatusType::Weak) > 0) {
                effective64 = (effective64 / 4) * 3 + (effective64 % 4) * 3 / 4;
            }
        }
        if (target && target->statusStacks(StatusType::Vulnerable) > 0) {
            effective64 = effective64 + effective64 / 2;
        }
        effective64 = std::clamp<std::int64_t>(
            effective64, 0, static_cast<std::int64_t>(std::numeric_limits<int>::max()));
    }
    return static_cast<int>(effective64);
}

int BattleEngine::previewDamage(ActorId sourceId,
                                std::optional<ActorId> targetId,
                                int baseAmount,
                                bool piercing, int strengthMultiplier) const {
    const Actor* target = nullptr;
    if (targetId.has_value()) {
        const Actor* candidate = findActor(*targetId);
        if (candidate && candidate->isAlive()) {
            target = candidate;
        }
    }
    return computeModifiedDamage(sourceId, target, baseAmount, piercing ? DamageKind::Piercing : DamageKind::Attack, strengthMultiplier);
}

void BattleEngine::applyDamage(ActorId sourceId, ActorId targetId, int amount, DamageKind kind, int strengthMultiplier) {
    const bool piercing = kind == DamageKind::Piercing;
    if (amount < 0 || (piercing && amount == 0)) {
        return;
    }
    Actor* target = findActor(targetId);
    if (!target || !target->isAlive()) {
        return;
    }

    const int effective = computeModifiedDamage(sourceId, target, amount, kind, strengthMultiplier);

    int blocked = 0;
    int hpLost = 0;
    bool blockBrokenByPlayer = false;
    if (piercing) {
        hpLost = std::min(target->hp, effective);
    } else {
        const int prevBlock = target->block;
        blocked = std::min(target->block, effective);
        target->block -= blocked;
        if (prevBlock > 0 && target->block == 0) {
            const Actor* source = findActor(sourceId);
            if (source && source->team == Team::Player && target->team == Team::Enemy) {
                blockBrokenByPlayer = true;
            }
        }
        const int remaining = effective - blocked;
        hpLost = std::min(target->hp, remaining);
    }
    target->hp -= hpLost;
    if (blockBrokenByPlayer) {
        if (auto* enemy = findEnemy(targetId)) {
            enemy->blockBrokenByPlayerThisTurn = true;
        }
    }

    BattleEvent dmgEvent;
    dmgEvent.type = BattleEventType::DamageDealt;
    dmgEvent.round = round_;
    dmgEvent.sourceId = sourceId;
    dmgEvent.targetId = targetId;
    dmgEvent.value = effective;
    dmgEvent.secondaryValue = blocked;
    dmgEvent.tertiaryValue = hpLost;
    dmgEvent.flag = piercing;
    dmgEvent.damageKind = kind;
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
        const int leak = target->statusStacks(StatusType::WeightLeak);
        const int blast = clampAmount(static_cast<std::int64_t>(leak) * target->maxHp);
        if (blast > 0) {
            emitStatusTrigger(targetId, StatusType::WeightLeak, leak);
            // Reverse insertion preserves encounter order. Effect damage may enqueue another death's blasts.
            for (auto it = enemies_.rbegin(); it != enemies_.rend(); ++it) {
                if (it->isAlive()) enqueueTop(std::make_unique<DamageAction>(targetId, it->id, blast, DamageKind::Effect));
            }
        }
    }
    const auto* source = findActor(sourceId);
    if (target && source && source->isAlive() && sourceId != targetId && source->team != target->team && kind == DamageKind::Attack) {
        const int thorns = target->statusStacks(StatusType::ThornsThisTurn);
        if (thorns > 0) {
            emitStatusTrigger(targetId, StatusType::ThornsThisTurn, thorns);
            applyDamage(targetId, sourceId, thorns, DamageKind::Effect);
        }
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
        const int thorns = player.statusStacks(StatusType::ThornsThisTurn);
        if (thorns > 0) {
            player.reduceStatus(StatusType::ThornsThisTurn, thorns);
            BattleEvent expired;
            expired.type = BattleEventType::StatusDecayed;
            expired.round = round_;
            expired.targetId = player.id;
            expired.status = StatusType::ThornsThisTurn;
            expired.value = thorns;
            emitEvent(std::move(expired));
        }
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
        const int strength = player.statusStacks(StatusType::StrengthPerTurn);
        if (strength > 0) {
            emitStatusTrigger(player.id, StatusType::StrengthPerTurn, strength);
            enqueueBottom(std::make_unique<ApplyStatusAction>(player.id, player.id, StatusType::Strength, strength));
        }
        const int poison = player.statusStacks(StatusType::PoisonAllEnemiesPerTurn);
        if (poison > 0) {
            emitStatusTrigger(player.id, StatusType::PoisonAllEnemiesPerTurn, poison);
            for (const auto& enemy : enemies_) {
                if (enemy.isAlive()) enqueueBottom(std::make_unique<ApplyStatusAction>(player.id, enemy.id, StatusType::Poison, poison, false));
            }
        }
    }
    drainActionQueue();
    if (checkBattleEnd()) return;

    for (auto& player : players_) {
        if (!player.isAlive()) continue;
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

    for (auto& player : players_) {
        if (player.isAlive()) {
            const int bonus = std::exchange(player.bonusDrawNextTurn, 0);
            const int drawCount = clampAmount(static_cast<std::int64_t>(player.drawPerTurn) + bonus);
            enqueueBottom(std::make_unique<DrawCardAction>(player.id, drawCount));
        }
    }
    drainActionQueue();
    if (checkBattleEnd()) return;

    dispatchTrigger(TriggerTiming::OnTurnStart, turnStart);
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
        refreshReactiveIntents();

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
    while (!pendingSelection_ && !actionQueue_.empty() && steps < kMaxActionsPerFlush) {
        if (phase_ == BattlePhase::Victory || phase_ == BattlePhase::Defeat) {
            actionQueue_.clear();
            break;
        }
        // List iterators stay valid when a hit schedules an immediate reaction.
        const auto current = actionQueue_.begin();
        auto& action = **current;
        // Ordinary effects (including selection) stop on lethal. Death reactions
        // and card-copy bookkeeping still finish before publishing BattleEnded.
        if (battleOutcome() && !action.resolvesAfterLethal()) {
            actionQueue_.erase(current);
            continue;
        }
        if (!action.started_) {
            action.started_ = true;
            ++steps;
        }
        action.execute(*this);
        if (--action.stepsLeft_ == 0) actionQueue_.erase(current);
    }
    if (steps >= kMaxActionsPerFlush) {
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
            enemy.phase = enemy.ai->currentPhase();
            BattleEvent intentEvent;
            intentEvent.type = BattleEventType::EnemyIntentUpdated;
            intentEvent.round = round_;
            intentEvent.sourceId = enemy.id;
            intentEvent.targetId = enemy.intent.preferredTargetId;
            intentEvent.cardDefId = enemy.intent.actionKey;
            intentEvent.value = enemy.intent.primaryValue;
            intentEvent.secondaryValue = enemy.intent.secondaryValue;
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
        enemy.blockBrokenByPlayerThisTurn = false;
        enemy.intent = enemy.ai->decideIntent(*this, enemy);
        enemy.phase = enemy.ai->currentPhase();
        BattleEvent intentEvent;
        intentEvent.type = BattleEventType::EnemyIntentUpdated;
        intentEvent.round = round_;
        intentEvent.sourceId = enemy.id;
        intentEvent.targetId = enemy.intent.preferredTargetId;
        intentEvent.cardDefId = enemy.intent.actionKey;
        intentEvent.value = enemy.intent.primaryValue;
        intentEvent.secondaryValue = enemy.intent.secondaryValue;
        intentEvent.flag = enemy.intent.isAttack;
        intentEvent.detail = enemy.intent.label;
        emitEvent(std::move(intentEvent));
    }
}

std::optional<BattlePhase> BattleEngine::battleOutcome() const {
    // A lethal retaliation can leave both sides dead. Victory requires a survivor.
    const bool anyPlayerAlive = std::any_of(players_.begin(), players_.end(),
                                            [](const PlayerState& p) { return p.isAlive(); });
    if (!anyPlayerAlive) {
        return BattlePhase::Defeat;
    }
    const bool anyEnemyAlive = std::any_of(enemies_.begin(), enemies_.end(),
                                           [](const EnemyState& e) { return e.isAlive(); });
    if (!anyEnemyAlive) {
        return BattlePhase::Victory;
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
    if (phase_ == BattlePhase::Victory) {
        dispatchTrigger(TriggerTiming::OnBattleEnd, endEvent);
    }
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
