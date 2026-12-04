#include "game/Card.hpp"

#include "game/Action.hpp"
#include "game/BattleEngine.hpp"

#include <sstream>
#include <utility>

namespace spire::game {
namespace {

std::vector<ActorId> resolveTargets(const EffectContext& ctx, EffectTarget scope) {
    std::vector<ActorId> targets;
    switch (scope) {
    case EffectTarget::CardTarget:
        if (ctx.targetId.has_value()) {
            targets.push_back(*ctx.targetId);
        }
        break;
    case EffectTarget::Self:
        targets.push_back(ctx.sourceId);
        break;
    case EffectTarget::AllEnemies:
        for (const auto& enemy : ctx.engine.enemies()) {
            if (enemy.isAlive()) {
                targets.push_back(enemy.id);
            }
        }
        break;
    case EffectTarget::AllAllies:
        for (const auto& player : ctx.engine.players()) {
            if (player.isAlive()) {
                targets.push_back(player.id);
            }
        }
        break;
    }
    return targets;
}

} // namespace

DamageEffect::DamageEffect(int amount, EffectTarget scope, bool piercing)
    : amount_(amount), scope_(scope), piercing_(piercing) {}

void DamageEffect::enqueue(EffectContext& ctx) const {
    for (const ActorId target : resolveTargets(ctx, scope_)) {
        ctx.engine.enqueueBottom(std::make_unique<DamageAction>(ctx.sourceId, target, amount_, piercing_));
    }
}

std::string DamageEffect::describe() const {
    std::ostringstream oss;
    oss << "Deal " << amount_ << (piercing_ ? " piercing" : "") << " damage";
    return oss.str();
}

GainBlockEffect::GainBlockEffect(int amount, EffectTarget scope)
    : amount_(amount), scope_(scope) {}

void GainBlockEffect::enqueue(EffectContext& ctx) const {
    for (const ActorId target : resolveTargets(ctx, scope_)) {
        ctx.engine.enqueueBottom(std::make_unique<GainBlockAction>(ctx.sourceId, target, amount_));
    }
}

std::string GainBlockEffect::describe() const {
    std::ostringstream oss;
    oss << "Gain " << amount_ << " Block";
    return oss.str();
}

ApplyStatusEffect::ApplyStatusEffect(StatusType status, int stacks, EffectTarget scope)
    : status_(status), stacks_(stacks), scope_(scope) {}

void ApplyStatusEffect::enqueue(EffectContext& ctx) const {
    for (const ActorId target : resolveTargets(ctx, scope_)) {
        ctx.engine.enqueueBottom(std::make_unique<ApplyStatusAction>(ctx.sourceId, target, status_, stacks_));
    }
}

std::string ApplyStatusEffect::describe() const {
    std::ostringstream oss;
    oss << "Apply " << stacks_ << " " << toString(status_);
    return oss.str();
}

DrawCardEffect::DrawCardEffect(int count) : count_(count) {}

void DrawCardEffect::enqueue(EffectContext& ctx) const {
    ctx.engine.enqueueBottom(std::make_unique<DrawCardAction>(ctx.sourceId, count_));
}

std::string DrawCardEffect::describe() const {
    std::ostringstream oss;
    oss << "Draw " << count_ << (count_ == 1 ? " card" : " cards");
    return oss.str();
}

GainEnergyEffect::GainEnergyEffect(int amount) : amount_(amount) {}

void GainEnergyEffect::enqueue(EffectContext& ctx) const {
    ctx.engine.enqueueBottom(std::make_unique<GainEnergyAction>(ctx.sourceId, amount_));
}

std::string GainEnergyEffect::describe() const {
    std::ostringstream oss;
    oss << "Gain " << amount_ << " Energy";
    return oss.str();
}

bool CardRegistry::registerCard(CardDef def) {
    if (def.id.empty()) {
        return false;
    }
    auto [it, inserted] = defs_.emplace(def.id, std::move(def));
    return inserted;
}

const CardDef* CardRegistry::find(std::string_view id) const {
    const auto it = defs_.find(std::string(id));
    if (it == defs_.end()) {
        return nullptr;
    }
    return &it->second;
}

CardRegistry CardRegistry::createCoreRegistry() {
    CardRegistry registry;
    registry.registerCard(CardDef{
        .id = "strike",
        .name = "Strike",
        .description = "Deal 6 damage.",
        .type = CardType::Attack,
        .target = TargetType::SingleEnemy,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<DamageEffect>(6)},
    });
    registry.registerCard(CardDef{
        .id = "defend",
        .name = "Defend",
        .description = "Gain 5 Block.",
        .type = CardType::Skill,
        .target = TargetType::Self,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<GainBlockEffect>(5)},
    });
    return registry;
}

} // namespace spire::game
