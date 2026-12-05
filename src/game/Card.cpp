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
    if (scope_ == EffectTarget::AllEnemies) {
        oss << "对全体敌人";
    } else if (scope_ == EffectTarget::Self) {
        oss << "对自己";
    } else if (scope_ == EffectTarget::AllAllies) {
        oss << "对全体队友";
    }
    oss << "造成 " << amount_ << (piercing_ ? " 点穿透伤害" : " 点伤害");
    return oss.str();
}

std::string DamageEffect::describeDynamic(const BattleEngine& engine,
                                          ActorId sourceId,
                                          std::optional<ActorId> targetId) const {
    auto formatSingle = [&](int preview, const char* prefix) {
        std::ostringstream oss;
        oss << prefix << "造成 " << preview << (piercing_ ? " 点穿透伤害" : " 点伤害");
        if (!piercing_ && preview != amount_) {
            oss << "(基础" << amount_ << ")";
        }
        return oss.str();
    };

    if (scope_ == EffectTarget::CardTarget) {
        std::optional<ActorId> validTarget;
        if (targetId.has_value()) {
            const Actor* actor = engine.findActor(*targetId);
            if (actor && actor->isAlive()) {
                validTarget = *targetId;
            }
        }
        const int preview = engine.previewDamage(sourceId, validTarget, amount_, piercing_);
        return formatSingle(preview, "");
    }
    if (scope_ == EffectTarget::Self) {
        const int preview = engine.previewDamage(sourceId, sourceId, amount_, piercing_);
        return formatSingle(preview, "对自己");
    }

    int minVal = -1;
    int maxVal = -1;
    auto accumulate = [&](ActorId tid) {
        const int val = engine.previewDamage(sourceId, tid, amount_, piercing_);
        if (minVal < 0 || val < minVal) {
            minVal = val;
        }
        if (maxVal < 0 || val > maxVal) {
            maxVal = val;
        }
    };
    const char* prefix = scope_ == EffectTarget::AllEnemies ? "对全体敌人" : "对全体队友";
    if (scope_ == EffectTarget::AllEnemies) {
        for (const auto& enemy : engine.enemies()) {
            if (enemy.isAlive()) {
                accumulate(enemy.id);
            }
        }
    } else {
        for (const auto& player : engine.players()) {
            if (player.isAlive()) {
                accumulate(player.id);
            }
        }
    }
    if (minVal < 0) {
        const int preview = engine.previewDamage(sourceId, std::nullopt, amount_, piercing_);
        return formatSingle(preview, prefix);
    }
    if (minVal == maxVal) {
        return formatSingle(minVal, prefix);
    }
    std::ostringstream oss;
    oss << prefix << "造成 " << minVal << "~" << maxVal
        << (piercing_ ? " 点穿透伤害" : " 点伤害")
        << "(基础" << amount_ << ")";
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
    if (scope_ == EffectTarget::Self) {
        if (status_ == StatusType::RetainBlock) {
            return "获得保留护盾";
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
    if (def.exhausts) {
        oss << "消耗。";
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

CardRegistry CardRegistry::createTestCatalogRegistry() {
    CardRegistry registry = createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "inflame",
        .name = "测试·力量",
        .description = "获得 2 层力量。消耗。",
        .type = CardType::Power,
        .target = TargetType::Self,
        .cost = 1,
        .exhausts = true,
        .effects = {std::make_shared<ApplyStatusEffect>(StatusType::Strength, 2, EffectTarget::Self)},
    });
    registry.registerCard(CardDef{
        .id = "neutralize",
        .name = "测试·虚弱",
        .description = "造成 3 点伤害，施加 1 层虚弱。",
        .type = CardType::Attack,
        .target = TargetType::SingleEnemy,
        .cost = 0,
        .exhausts = false,
        .effects = {
            std::make_shared<DamageEffect>(3, EffectTarget::CardTarget, false),
            std::make_shared<ApplyStatusEffect>(StatusType::Weak, 1, EffectTarget::CardTarget),
        },
    });
    registry.registerCard(CardDef{
        .id = "thunderclap",
        .name = "测试·群体易伤",
        .description = "对全体敌人造成 4 点伤害，施加 1 层易伤。",
        .type = CardType::Attack,
        .target = TargetType::AllEnemies,
        .cost = 1,
        .exhausts = false,
        .effects = {
            std::make_shared<DamageEffect>(4, EffectTarget::AllEnemies, false),
            std::make_shared<ApplyStatusEffect>(StatusType::Vulnerable, 1, EffectTarget::AllEnemies),
        },
    });
    registry.registerCard(CardDef{
        .id = "poison_dart",
        .name = "测试·中毒",
        .description = "施加 4 层中毒。",
        .type = CardType::Skill,
        .target = TargetType::SingleEnemy,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<ApplyStatusEffect>(StatusType::Poison, 4, EffectTarget::CardTarget)},
    });
    registry.registerCard(CardDef{
        .id = "draw_three",
        .name = "测试·抽牌",
        .description = "抽 3 张牌。",
        .type = CardType::Skill,
        .target = TargetType::None,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<DrawCardEffect>(3)},
    });
    registry.registerCard(CardDef{
        .id = "barricade_stance",
        .name = "测试·留盾",
        .description = "获得保留护盾，获得 5 点护盾。消耗。",
        .type = CardType::Power,
        .target = TargetType::Self,
        .cost = 1,
        .exhausts = true,
        .effects = {
            std::make_shared<ApplyStatusEffect>(StatusType::RetainBlock, 1, EffectTarget::Self),
            std::make_shared<GainBlockEffect>(5, EffectTarget::Self),
        },
    });
    registry.registerCard(CardDef{
        .id = "ally_shield",
        .name = "测试·友方护盾",
        .description = "使目标获得 6 点护盾。",
        .type = CardType::Skill,
        .target = TargetType::SingleAlly,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<GainBlockEffect>(6, EffectTarget::CardTarget)},
    });
    return registry;
}

} // namespace spire::game
