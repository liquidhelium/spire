#include "spire/game/battle/Action.hpp"

#include "spire/game/battle/BattleEngine.hpp"
#include "spire/game/battle/BattleEvent.hpp"
#include "spire/game/battle/Combatant.hpp"

#include <algorithm>
#include <utility>

namespace spire::game {

DrawCardAction::DrawCardAction(ActorId playerId, int count)
    : playerId_(playerId), count_(count) {}

void DrawCardAction::execute(BattleEngine& engine) {
    auto* player = engine.findPlayer(playerId_);
    if (!player || !player->isAlive() || count_ <= 0) {
        return;
    }

    for (int i = 0; i < count_; ++i) {
        const DrawStepResult step = player->deck.drawOne(engine.rng());
        if (step.reshuffled) {
            BattleEvent shuffled;
            shuffled.type = BattleEventType::DeckShuffled;
            shuffled.round = engine.round();
            shuffled.targetId = playerId_;
            shuffled.value = static_cast<int>(player->deck.drawPile().size() + 1);
            engine.emitEvent(std::move(shuffled));
        }

        if (step.outcome == DrawOutcome::Drawn && step.card.has_value()) {
            BattleEvent drawn;
            drawn.type = BattleEventType::CardDrawn;
            drawn.round = engine.round();
            drawn.targetId = playerId_;
            drawn.cardUid = step.card->uid;
            drawn.cardDefId = step.card->def ? step.card->def->id : "";
            engine.emitEvent(std::move(drawn));
        } else if (step.outcome == DrawOutcome::HandFull) {
            BattleEvent full;
            full.type = BattleEventType::HandFull;
            full.round = engine.round();
            full.targetId = playerId_;
            full.value = static_cast<int>(player->deck.hand().size());
            full.detail = "Hand limit reached (10)";
            engine.emitEvent(std::move(full));
            break;
        } else {
            break;
        }
    }
}

std::string DrawCardAction::debugName() const {
    return "DrawCardAction";
}

DamageAction::DamageAction(ActorId sourceId, ActorId targetId, int amount, bool piercing, int strengthMultiplier)
    : DamageAction(sourceId, targetId, amount, piercing ? DamageKind::Piercing : DamageKind::Attack, strengthMultiplier) {}

DamageAction::DamageAction(ActorId sourceId, ActorId targetId, int amount, DamageKind kind, int strengthMultiplier)
    : DamageAction(sourceId, std::vector<ActorId>{targetId}, amount, kind, strengthMultiplier, 1, DamagePattern::Fixed) {}

DamageAction::DamageAction(ActorId sourceId, std::vector<ActorId> targets, int amount, DamageKind kind,
                           int strengthMultiplier, int rounds, DamagePattern pattern)
    : sourceId_(sourceId), targets_(std::move(targets)), pattern_(pattern), amount_(amount),
      kind_(kind), strengthMultiplier_(strengthMultiplier) {
    stepsLeft_ = static_cast<std::uint64_t>(std::max(0, rounds)) * targets_.size();
}

void DamageAction::execute(BattleEngine& engine) {
    const auto* source = engine.findActor(sourceId_);
    if (targets_.empty() || stepsLeft_ == 0 || (kind_ == DamageKind::Attack && source && !source->isAlive())) {
        stepsLeft_ = 1;
        return;
    }
    const auto target = targets_[index_];
    if (pattern_ == DamagePattern::RepeatIfPoisoned && secondRound_) {
        const auto* actor = engine.findActor(target);
        if (!actor || !actor->isAlive() || actor->statusStacks(StatusType::Poison) <= 0) { stepsLeft_ = 1; return; }
    }
    const int base = pattern_ == DamagePattern::CurrentBlock && source ? source->block : amount_;
    engine.applyDamage(sourceId_, target, base, kind_, strengthMultiplier_);
    if (++index_ == targets_.size()) { index_ = 0; secondRound_ = true; }
}

std::string DamageAction::debugName() const {
    return "DamageAction";
}

GainBlockAction::GainBlockAction(ActorId sourceId, ActorId targetId, int amount)
    : sourceId_(sourceId), targetId_(targetId), amount_(amount) {}

void GainBlockAction::execute(BattleEngine& engine) {
    if (amount_ <= 0) {
        return;
    }
    auto* target = engine.findActor(targetId_);
    if (!target || !target->isAlive()) {
        return;
    }
    const int gained = std::min(amount_, std::numeric_limits<int>::max() - target->block);
    target->block += gained;

    BattleEvent event;
    event.type = BattleEventType::BlockGained;
    event.round = engine.round();
    event.sourceId = sourceId_;
    event.targetId = targetId_;
    event.value = gained;
    event.secondaryValue = target->block;
    engine.emitEvent(event);

    engine.dispatchTrigger(TriggerTiming::OnBlockGained, event);
}

std::string GainBlockAction::debugName() const {
    return "GainBlockAction";
}

ClearBlockAction::ClearBlockAction(ActorId targetId) : targetId_(targetId) {}

void ClearBlockAction::execute(BattleEngine& engine) {
    auto* target = engine.findActor(targetId_);
    if (!target || !target->isAlive() || target->block <= 0) {
        return;
    }
    if (target->statusStacks(StatusType::RetainBlock) > 0) {
        return;
    }
    const int cleared = target->block;
    target->block = 0;

    BattleEvent event;
    event.type = BattleEventType::BlockCleared;
    event.round = engine.round();
    event.targetId = targetId_;
    event.value = cleared;
    engine.emitEvent(std::move(event));
}

std::string ClearBlockAction::debugName() const {
    return "ClearBlockAction";
}

ApplyStatusAction::ApplyStatusAction(ActorId sourceId, ActorId targetId, StatusType status, int stacks,
                                     bool allowRelicBonus)
    : sourceId_(sourceId), targetId_(targetId), status_(status), stacks_(stacks),
      allowRelicBonus_(allowRelicBonus) {}

void ApplyStatusAction::execute(BattleEngine& engine) {
    if (stacks_ <= 0) {
        return;
    }
    auto* target = engine.findActor(targetId_);
    if (!target || !target->isAlive()) {
        return;
    }
    const int before = target->statusStacks(status_);
    target->addStatus(status_, stacks_);

    BattleEvent event;
    event.type = BattleEventType::StatusApplied;
    event.round = engine.round();
    event.sourceId = sourceId_;
    event.targetId = targetId_;
    event.status = status_;
    event.secondaryValue = target->statusStacks(status_);
    event.value = event.secondaryValue - before;
    event.flag = allowRelicBonus_;
    engine.emitEvent(event);

    engine.dispatchTrigger(TriggerTiming::OnStatusApplied, event);
}

std::string ApplyStatusAction::debugName() const {
    return "ApplyStatusAction";
}

TriggerPoisonAction::TriggerPoisonAction(ActorId targetId) : targetId_(targetId) {}

void TriggerPoisonAction::execute(BattleEngine& engine) {
    auto* target = engine.findActor(targetId_);
    if (!target || !target->isAlive()) {
        return;
    }
    const int stacks = target->statusStacks(StatusType::Poison);
    if (stacks <= 0) {
        return;
    }

    engine.emitStatusTrigger(targetId_, StatusType::Poison, stacks);

    engine.applyDamage(targetId_, targetId_, stacks, DamageKind::Piercing);

    target = engine.findActor(targetId_);
    if (target && target->isAlive()) {
        target->reduceStatus(StatusType::Poison, 1);

        BattleEvent decayed;
        decayed.type = BattleEventType::StatusDecayed;
        decayed.round = engine.round();
        decayed.targetId = targetId_;
        decayed.status = StatusType::Poison;
        decayed.value = 1;
        decayed.secondaryValue = target->statusStacks(StatusType::Poison);
        engine.emitEvent(std::move(decayed));
    }
}

std::string TriggerPoisonAction::debugName() const {
    return "TriggerPoisonAction";
}

DecayTurnEndStatusesAction::DecayTurnEndStatusesAction(ActorId targetId)
    : targetId_(targetId) {}

void DecayTurnEndStatusesAction::execute(BattleEngine& engine) {
    auto* target = engine.findActor(targetId_);
    if (!target || !target->isAlive()) {
        return;
    }

    for (const StatusType status : {StatusType::Weak, StatusType::Vulnerable}) {
        if (target->statusStacks(status) > 0) {
            target->reduceStatus(status, 1);

            BattleEvent decayed;
            decayed.type = BattleEventType::StatusDecayed;
            decayed.round = engine.round();
            decayed.targetId = targetId_;
            decayed.status = status;
            decayed.value = 1;
            decayed.secondaryValue = target->statusStacks(status);
            engine.emitEvent(std::move(decayed));
        }
    }
}

std::string DecayTurnEndStatusesAction::debugName() const {
    return "DecayTurnEndStatusesAction";
}

GainEnergyAction::GainEnergyAction(ActorId playerId, int amount)
    : playerId_(playerId), amount_(amount) {}

void GainEnergyAction::execute(BattleEngine& engine) {
    auto* player = engine.findPlayer(playerId_);
    if (!player || !player->isAlive() || amount_ == 0) {
        return;
    }
    player->energy = clampAmount(static_cast<std::int64_t>(player->energy) + amount_);

    BattleEvent event;
    event.type = BattleEventType::EnergyChanged;
    event.round = engine.round();
    event.targetId = playerId_;
    event.value = amount_;
    event.secondaryValue = player->energy;
    engine.emitEvent(std::move(event));
}

std::string GainEnergyAction::debugName() const {
    return "GainEnergyAction";
}

DiscardHandAction::DiscardHandAction(ActorId playerId) : playerId_(playerId) {}

void DiscardHandAction::execute(BattleEngine& engine) {
    auto* player = engine.findPlayer(playerId_);
    if (!player) {
        return;
    }
    const auto discarded = player->deck.discardHand();
    for (const auto& card : discarded) {
        BattleEvent moved;
        moved.type = BattleEventType::CardMoved;
        moved.round = engine.round();
        moved.sourceId = playerId_;
        moved.targetId = playerId_;
        moved.cardUid = card.uid;
        moved.cardDefId = card.def ? card.def->id : "";
        moved.fromPile = PileType::Hand;
        moved.toPile = PileType::Discard;
        engine.emitEvent(std::move(moved));
    }
}

std::string DiscardHandAction::debugName() const {
    return "DiscardHandAction";
}

BattleEvent EnemyIntent::event(BattleEventType type, int round, ActorId sourceId) const {
    BattleEvent result;
    result.type = type;
    result.round = round;
    result.sourceId = sourceId;
    result.targetId = targetId();
    result.cardDefId = actionKey;
    result.detail = label;
    // Only the event stream packs debuff stacks and attack follow-ups into numeric fields.
    result.secondaryValue = block();
    if (const auto* attack = std::get_if<AttackIntent>(&payload)) {
        result.flag = true;
        result.value = attack->damage;
        if (const auto* weak = std::get_if<AttackIntent::Weaken>(&attack->followUp)) {
            result.secondaryValue = weak->stacks;
        }
    } else if (const auto* debuff = std::get_if<DebuffIntent>(&payload)) {
        result.value = debuff->stacks;
    }
    return result;
}

namespace {

struct IntentExecutor {
    BattleEngine& engine;
    const EnemyState& self;

    void gainBlock(ActorId target, int amount) const {
        if (amount > 0) engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, target, amount));
    }

    void applyStatus(ActorId target, StatusType status, int stacks) const {
        if (target != kInvalidActorId && stacks > 0) {
            engine.enqueueBottom(std::make_unique<ApplyStatusAction>(self.id, target, status, stacks));
        }
    }

    void afterAttack(ActorId, std::monostate) const {}
    void afterAttack(ActorId, AttackIntent::Guard guard) const { gainBlock(self.id, guard.block); }
    void afterAttack(ActorId target, AttackIntent::Weaken weak) const {
        applyStatus(target, StatusType::Weak, weak.stacks);
    }

    void operator()(const AttackIntent& attack) const {
        const ActorId target = resolveLivingPlayerTarget(engine, attack.targetId);
        if (target != kInvalidActorId && attack.damage > 0) {
            engine.enqueueBottom(std::make_unique<DamageAction>(
                self.id, std::vector<ActorId>{target}, attack.damage, DamageKind::Attack, 1, attack.hits, DamagePattern::Fixed));
        }
        std::visit([&](auto effect) { afterAttack(target, effect); }, attack.followUp);
    }

    void operator()(const DefendIntent& defense) const {
        gainBlock(self.id, defense.block);
        int strength = defense.strength;
        if (defense.strengthCap) {
            strength = std::min(strength, *defense.strengthCap - self.statusStacks(StatusType::Strength));
        }
        applyStatus(self.id, StatusType::Strength, strength);
    }

    void operator()(const AllyDefendIntent& defense) const {
        const auto* ally = engine.findEnemy(defense.targetId);
        if (ally && ally->isAlive()) gainBlock(ally->id, defense.block);
    }

    void operator()(const DebuffIntent& debuff) const {
        applyStatus(resolveLivingPlayerTarget(engine, debuff.targetId), debuff.status, debuff.stacks);
    }

    void operator()(IdleIntent) const {}
};

} // namespace

void IEnemyAI::enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) {
    std::visit(IntentExecutor{engine, self}, intent.payload);
}

EnemyActAction::EnemyActAction(ActorId enemyId) : enemyId_(enemyId) {}

void EnemyActAction::execute(BattleEngine& engine) {
    auto* enemy = engine.findEnemy(enemyId_);
    if (!enemy || !enemy->isAlive() || !enemy->ai) {
        return;
    }
    if (engine.phase() == BattlePhase::Victory || engine.phase() == BattlePhase::Defeat) {
        return;
    }

    engine.emitEvent(enemy->intent.event(BattleEventType::EnemyActed, engine.round(), enemyId_));
    enemy->ai->enqueueIntentActions(engine, *enemy, enemy->intent);
}

std::string EnemyActAction::debugName() const {
    return "EnemyActAction";
}

} // namespace spire::game
