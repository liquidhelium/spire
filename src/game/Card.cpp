#include "spire/game/battle/Card.hpp"

#include "spire/game/battle/Action.hpp"
#include "spire/game/battle/BattleEngine.hpp"

#include <sstream>
#include <algorithm>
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

DamageEffect::DamageEffect(int amount, EffectTarget scope, bool piercing, int strengthMultiplier, int hits, DamagePattern pattern)
    : amount_(amount), scope_(scope), piercing_(piercing), strengthMultiplier_(strengthMultiplier), hits_(hits), pattern_(pattern) {}

void DamageEffect::enqueue(EffectContext& ctx) const {
    const int rounds = pattern_ == DamagePattern::EnergyRounds ? ctx.energySpent : hits_;
    if (rounds > 0) ctx.engine.enqueueBottom(std::make_unique<DamageAction>(ctx.sourceId, resolveTargets(ctx, scope_),
        amount_, piercing_ ? DamageKind::Piercing : DamageKind::Attack, strengthMultiplier_, rounds, pattern_));
}

std::string DamageEffect::describe() const {
    return "造成 " + std::to_string(amount_) + (piercing_ ? " 点穿透伤害" : " 点伤害");
}

std::string DamageEffect::describeDynamic(const BattleEngine& engine, ActorId sourceId, std::optional<ActorId> targetId) const {
    const auto* source = engine.findActor(sourceId);
    const int base = pattern_ == DamagePattern::CurrentBlock && source ? source->block : amount_;
    std::ostringstream out;
    int low = std::numeric_limits<int>::max(), high = -1;
    const auto sample = [&](std::optional<ActorId> target) {
        const int value = engine.previewDamage(sourceId, target, base, piercing_, strengthMultiplier_);
        low = std::min(low, value);
        high = std::max(high, value);
    };
    switch (scope_) {
    case EffectTarget::AllEnemies:
        out << "对全体敌人";
        for (const auto& e : engine.enemies()) if (e.isAlive()) sample(e.id);
        break;
    case EffectTarget::AllAllies:
        out << "对全体队友";
        for (const auto& p : engine.players()) if (p.isAlive()) sample(p.id);
        break;
    case EffectTarget::Self: out << "对自己"; sample(sourceId); break;
    case EffectTarget::CardTarget: sample(targetId); break;
    }
    if (high < 0) sample(std::nullopt);
    if (pattern_ == DamagePattern::CurrentBlock) out << "按当前护盾 ";
    if (pattern_ == DamagePattern::Fixed && hits_ > 1) out << "连续攻击 " << hits_ << " 次，每次";
    out << "造成 " << low;
    if (low != high) out << "~" << high;
    if (low != base || high != base) out << "(基础" << base << ")";
    if (pattern_ == DamagePattern::EnergyRounds) {
        const auto* player = engine.findPlayer(sourceId);
        out << "×" << (player ? player->energy : 0);
    }
    out << (piercing_ ? " 点穿透伤害" : " 点伤害");
    if (pattern_ == DamagePattern::EnergyRounds) out << "（消耗全部能量）";
    if (strengthMultiplier_ != 1) out << "（" << strengthMultiplier_ << " 倍算力加成）";
    if (pattern_ == DamagePattern::RepeatIfPoisoned) {
        const auto* target = targetId ? engine.findActor(*targetId) : nullptr;
        out << "；有幻觉时再攻击一次";
        if (target && target->isAlive()) out << "（当前 " << (target->statusStacks(StatusType::Poison) > 0 ? 2 : 1) << " 段）";
    }
    return out.str();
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
    if (scope_ == EffectTarget::CardTarget) {
        oss << "使目标获得 ";
    } else if (scope_ == EffectTarget::AllAllies) {
        oss << "全体队友获得 ";
    } else {
        oss << "获得 ";
    }
    oss << amount_ << " 点护盾";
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
    switch (status_) {
    case StatusType::StrengthPerTurn: oss << "每回合开始时获得 " << stacks_ << " 点算力"; return oss.str();
    case StatusType::PoisonAllEnemiesPerTurn: oss << "每回合开始时对所有敌人施加 " << stacks_ << " 层幻觉"; return oss.str();
    case StatusType::ThornsThisTurn: oss << "本回合受攻击时反弹 " << stacks_ << " 点伤害"; return oss.str();
    case StatusType::BlockOnExhaust: oss << "每量化一张牌获得 " << stacks_ << " 点护盾"; return oss.str();
    case StatusType::WeightLeak: return "目标阵亡时，对其余敌人造成等于其最大生命值的伤害";
    default: break;
    }
    if (scope_ == EffectTarget::Self) {
        if (status_ == StatusType::RetainBlock) {
            return "回合开始时护盾不再清零";
        }
        oss << "获得 " << stacks_ << " 层" << toDisplayName(status_);
        return oss.str();
    }
    if (scope_ == EffectTarget::AllEnemies) {
        oss << "对全体敌人施加 ";
    } else if (scope_ == EffectTarget::AllAllies) {
        oss << "对全体队友施加 ";
    } else {
        oss << "施加 ";
    }
    oss << stacks_ << " 层" << toDisplayName(status_);
    return oss.str();
}

DrawCardEffect::DrawCardEffect(int count) : count_(count) {}

void DrawCardEffect::enqueue(EffectContext& ctx) const {
    ctx.engine.enqueueBottom(std::make_unique<DrawCardAction>(ctx.sourceId, count_));
}

std::string DrawCardEffect::describe() const {
    std::ostringstream oss;
    oss << "抽 " << count_ << " 张牌";
    return oss.str();
}

GainEnergyEffect::GainEnergyEffect(int amount) : amount_(amount) {}

void GainEnergyEffect::enqueue(EffectContext& ctx) const {
    ctx.engine.enqueueBottom(std::make_unique<GainEnergyAction>(ctx.sourceId, amount_));
}

std::string GainEnergyEffect::describe() const {
    std::ostringstream oss;
    oss << "获得 " << amount_ << " 点能量";
    return oss.str();
}

std::string formatCardDescription(const CardDef& def,
                                  const BattleEngine& engine,
                                  ActorId sourceId,
                                  std::optional<ActorId> targetId) {
    if (def.effects.empty()) {
        return def.description;
    }
    std::ostringstream oss;
    bool first = true;
    for (const auto& effect : def.effects) {
        if (!effect) {
            continue;
        }
        if (!first) {
            oss << "，";
        }
        oss << effect->describeDynamic(engine, sourceId, targetId);
        first = false;
    }
    if (!first) {
        oss << "。";
    }
    if (def.disposition() == CardDisposition::Exhaust) {
        oss << "量化（消耗）。";
    }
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

std::vector<const CardDef*> CardRegistry::listCards(bool upgraded) const {
    std::vector<const CardDef*> result;
    for (const auto& entry : defs_) {
        if (entry.second.upgraded == upgraded) result.push_back(&entry.second);
    }
    std::sort(result.begin(), result.end(), [](const CardDef* a, const CardDef* b) { return a->id < b->id; });
    return result;
}

std::vector<std::string> CardRegistry::filterDeckIds(const std::vector<std::string>& ids) const {
    std::vector<std::string> result;
    for (const auto& id : ids) {
        if (defs_.contains(id)) result.push_back(id);
    }
    return result;
}

CardRegistry CardRegistry::createCoreRegistry() {
    CardRegistry registry;
    registry.registerCard(CardDef{
        .id = "strike",
        .name = "打击",
        .description = "造成 6 点伤害。",
        .type = CardType::Attack,
        .target = TargetType::SingleEnemy,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<DamageEffect>(6)},
    });
    registry.registerCard(CardDef{
        .id = "defend",
        .name = "防御",
        .description = "获得 5 点护盾。",
        .type = CardType::Skill,
        .target = TargetType::Self,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<GainBlockEffect>(5)},
    });
    return registry;
}

const CardDef* CardRegistry::findUpgraded(const CardDef& def) const {
    return def.upgraded || def.upgradedId.empty() ? nullptr : find(def.upgradedId);
}

} // namespace spire::game
