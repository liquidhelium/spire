#include "spire/game/battle/BattleEngine.hpp"

#include <variant>

namespace spire::game {

class CardOperationAction final : public IAction {
public:
    enum class PoisonFactor { Double = 2, Triple = 3 };
    enum class UpgradeHand { One, All };
    struct DoubleBlock {};
    struct CopyCard { const CardDef& def; };
    struct ExhaustHand {};
    struct RecoverDiscard {};

private:
    struct MultiplyPoison { ActorId target; PoisonFactor factor; };
    using Operation = std::variant<DoubleBlock, MultiplyPoison, CopyCard, ExhaustHand, UpgradeHand, RecoverDiscard>;

public:
    static void enqueue(EffectContext& ctx, const Operation& operation) {
        ctx.engine.enqueueBottom(std::make_unique<CardOperationAction>(ctx.sourceId, operation));
    }
    static void multiplyPoison(EffectContext& ctx, PoisonFactor factor) {
        if (ctx.targetId && *ctx.targetId != kInvalidActorId)
            enqueue(ctx, MultiplyPoison{*ctx.targetId, factor});
    }

    CardOperationAction(ActorId source, const Operation& operation) : source_(source), operation_(operation) {}
    std::string debugName() const override { return "CardOperationAction"; }

private:
    bool resolvesAfterLethal() const override { return std::holds_alternative<CopyCard>(operation_); }
    void execute(BattleEngine& engine) override {
        std::visit([&](const auto& op) { resolve(engine, op); }, operation_);
    }

    void resolve(BattleEngine& engine, DoubleBlock) const {
        const auto* player = engine.findPlayer(source_);
        if (player && player->isAlive() && player->block > 0)
            engine.enqueueTop(std::make_unique<GainBlockAction>(source_, source_, player->block));
    }
    void resolve(BattleEngine& engine, MultiplyPoison op) const {
        const auto* player = engine.findPlayer(source_);
        if (!player || !player->isAlive()) return;
        const auto* target = engine.findActor(op.target);
        if (!target || !target->isAlive()) return;
        const int layers = clampAmount((static_cast<std::int64_t>(op.factor) - 1) * target->statusStacks(StatusType::Poison));
        if (layers > 0)
            engine.enqueueTop(std::make_unique<ApplyStatusAction>(source_, op.target, StatusType::Poison, layers, false));
    }
    void resolve(BattleEngine& engine, CopyCard op) const { engine.copyToDiscard(source_, op.def); }
    void resolve(BattleEngine& engine, ExhaustHand) const {
        engine.requestCardSelection(source_, SelectionKind::ExhaustHand);
    }
    void resolve(BattleEngine& engine, UpgradeHand op) const {
        if (op == UpgradeHand::All) engine.upgradeHand(source_);
        else engine.requestCardSelection(source_, SelectionKind::UpgradeHand);
    }
    void resolve(BattleEngine& engine, RecoverDiscard) const {
        engine.requestCardSelection(source_, SelectionKind::RecoverDiscard);
    }

    ActorId source_;
    Operation operation_;
};

namespace {

using Action = CardOperationAction;
using PoisonFactor = Action::PoisonFactor;
using UpgradeHand = Action::UpgradeHand;

struct DoubleBlockEffect final : IEffect {
    void enqueue(EffectContext& ctx) const override { Action::enqueue(ctx, Action::DoubleBlock{}); }
    std::string describe() const override { return "使当前护盾翻倍"; }
    std::string describeDynamic(const BattleEngine& engine, ActorId source, std::optional<ActorId>) const override {
        const auto* actor = engine.findActor(source);
        if (!actor) return describe();
        return describe() + "（至 " + std::to_string(clampAmount(2LL * actor->block)) + "）";
    }
};

class MultiplyPoisonEffect final : public IEffect {
public:
    explicit MultiplyPoisonEffect(PoisonFactor factor) : factor_(factor) {}
    void enqueue(EffectContext& ctx) const override { Action::multiplyPoison(ctx, factor_); }
    std::string describe() const override { return "使目标幻觉变为 " + std::to_string(static_cast<int>(factor_)) + " 倍"; }
    std::string describeDynamic(const BattleEngine& engine, ActorId, std::optional<ActorId> target) const override {
        if (!target) return describe();
        const auto* actor = engine.findActor(*target);
        if (!actor) return describe();
        const int layers = clampAmount(static_cast<std::int64_t>(factor_) * actor->statusStacks(StatusType::Poison));
        return describe() + "（至 " + std::to_string(layers) + " 层）";
    }
private:
    PoisonFactor factor_;
};

struct CopyCardEffect final : IEffect {
    void enqueue(EffectContext& ctx) const override {
        Action::enqueue(ctx, Action::CopyCard{ctx.sourceDef});
    }
    std::string describe() const override { return "将本牌的复制加入弃牌堆"; }
};

struct ExhaustHandEffect final : IEffect {
    void enqueue(EffectContext& ctx) const override { Action::enqueue(ctx, Action::ExhaustHand{}); }
    std::string describe() const override { return "选择一张手牌量化（消耗）；若为攻击牌或状态牌，抽一张牌"; }
};

class UpgradeHandEffect final : public IEffect {
public:
    explicit UpgradeHandEffect(UpgradeHand scope) : scope_(scope) {}
    void enqueue(EffectContext& ctx) const override { Action::enqueue(ctx, scope_); }
    std::string describe() const override {
        return scope_ == UpgradeHand::All ? "全部可升级手牌升级至战斗结束" : "选择一张手牌升级至战斗结束";
    }
private:
    UpgradeHand scope_;
};

struct RecoverDiscardEffect final : IEffect {
    void enqueue(EffectContext& ctx) const override { Action::enqueue(ctx, Action::RecoverDiscard{}); }
    std::string describe() const override { return "选择一张弃牌放到抽牌堆顶"; }
};

using Effects = std::vector<std::shared_ptr<const IEffect>>;
auto hit(int amount, int multiplier = 1, int hits = 1, DamagePattern pattern = DamagePattern::Fixed,
         EffectTarget target = EffectTarget::CardTarget) {
    return std::make_shared<DamageEffect>(amount, target, false, multiplier, hits, pattern);
}
auto block(int amount) { return std::make_shared<GainBlockEffect>(amount); }
auto draw(int n) { return std::make_shared<DrawCardEffect>(n); }
auto energy(int n) { return std::make_shared<GainEnergyEffect>(n); }
auto status(StatusType type, int n, EffectTarget scope = EffectTarget::CardTarget) {
    return std::make_shared<ApplyStatusEffect>(type, n, scope);
}

} // namespace

const CardRegistry& CardRegistry::official() {
    static const auto registry = createOfficialRegistry();
    return registry;
}

CardRegistry CardRegistry::createOfficialRegistry() {
    CardRegistry registry;
    using enum StatusType;
    using enum EffectTarget;
    for (bool up : {false, true}) {
        auto add = [&](std::string id, std::string name, CardType type, TargetType target, CardPool pool, CardRarity rarity,
                       int cost, std::string description, Effects effects, bool exhausts = false, bool x = false) {
            auto upgrade = id + "+";
            registry.registerCard(CardDef{
                .id = up ? upgrade : id, .name = up ? name + "+" : name, .description = std::move(description),
                .type = type, .target = target, .cost = cost, .exhausts = exhausts, .rarity = rarity, .pool = pool,
                .upgradedId = up ? "" : upgrade, .upgraded = up, .isXCost = x, .artPath = "cards/" + (up ? upgrade : id) + ".png", .effects = std::move(effects),
            });
        };
        add("prompt_jailbreak", "提示词越狱", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Starter,
            2, up ? "造成 10 点伤害，施加 3 层易伤。" : "造成 8 点伤害，施加 2 层易伤。",
            {hit(up ? 10 : 8), status(Vulnerable, up ? 3 : 2)});
        add("moe_sparse_activation", "MoE 稀疏激活", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Common,
            1, up ? "连续攻击 3 次，每次造成 4 点伤害。" : "连续攻击 2 次，每次造成 5 点伤害。",
            {hit(up ? 4 : 5, 1, up ? 3 : 2)});
        const auto distillationHit = hit(up ? 6 : 4);
        const auto copy = std::make_shared<CopyCardEffect>();
        add("zero_cost_distillation", "零元蒸馏", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Common,
            0, distillationHit->describe() + "，" + copy->describe() + "。",
            {distillationHit, copy});
        add("compute_recoil", "算力反冲", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Common,
            up ? 0 : 1, "造成等同于当前护盾值的伤害。",
            {hit(0, 1, 1, DamagePattern::CurrentBlock)});
        add("deep_thinking", "深度思考", CardType::Power, TargetType::Self, CardPool::BigFatFish, CardRarity::Rare,
            2, up ? "立即获得 1 点【算力】；每回合开始时，获得 1 点【算力】。" : "每回合开始时，获得 1 点【算力】。",
            up ? Effects{status(Strength, 1, Self), status(StrengthPerTurn, 1, Self)} : Effects{status(StrengthPerTurn, 1, Self)});
        add("reasoning_burst", "思维链爆发", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Uncommon,
            2, up ? "造成 14 点伤害，本牌受 4 倍【算力】加成。" : "造成 12 点伤害，本牌受 3 倍【算力】加成。",
            {hit(up ? 14 : 12, up ? 4 : 3)});
        add("reverse_proxy", "反向代理", CardType::Skill, TargetType::Self, CardPool::BigFatFish, CardRarity::Uncommon,
            2, up ? "获得 15 点护盾，本回合每次受到攻击反弹 5 点伤害。" : "获得 12 点护盾，本回合每次受到攻击反弹 3 点伤害。",
            {block(up ? 15 : 12), status(ThornsThisTurn, up ? 5 : 3, Self)});
        add("machine_redundancy", "多机冗余", CardType::Skill, TargetType::Self, CardPool::BigFatFish, CardRarity::Uncommon,
            up ? 1 : 2, "使你当前的护盾值翻倍。",
            {std::make_shared<DoubleBlockEffect>()});
        add("physical_disconnect", "物理拔线", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Rare,
            3, up ? "造成 39 点伤害，施加 2 层虚弱，量化（消耗）。" : "造成 30 点伤害，施加 1 层虚弱，量化（消耗）。",
            {hit(up ? 39 : 30), status(Weak, up ? 2 : 1)}, true);
        add("on_premise", "本地私有化", CardType::Power, TargetType::Self, CardPool::BigFatFish, CardRarity::Rare,
            up ? 2 : 3, "回合开始时，你的护盾不再清零。",
            {status(RetainBlock, 1, Self)});
        add("attention_retrieval", "注意力检索", CardType::Attack, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Common,
            1, up ? "造成 9 点伤害，抽 1 张牌。" : "造成 7 点伤害，抽 1 张牌。",
            {hit(up ? 9 : 7), draw(1)});
        const auto rollbackHit = hit(up ? 10 : 7);
        add("context_rollback", "上下文回溯", CardType::Attack, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Common,
            1, rollbackHit->describe() + "，从弃牌堆选 1 张牌放到抽牌堆顶。",
            {rollbackHit, std::make_shared<RecoverDiscardEffect>()});
        add("data_poisoning", "数据投毒", CardType::Attack, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Common,
            1, up ? "造成 6 点伤害，施加 4 层【幻觉】。" : "造成 5 点伤害，施加 3 层【幻觉】。",
            {hit(up ? 6 : 5), status(Poison, up ? 4 : 3)});
        add("closed_source_collapse", "闭源崩塌", CardType::Attack, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Uncommon,
            1, up ? "造成 8 点伤害；若目标带有【幻觉】，再造成 8 点伤害。" : "造成 6 点伤害；若目标带有【幻觉】，再造成 6 点伤害。",
            {hit(up ? 8 : 6, 1, 2, DamagePattern::RepeatIfPoisoned)});
        add("open_source_prosperity", "开源盛世", CardType::Skill, TargetType::AllEnemies, CardPool::SmallFatFish, CardRarity::Common,
            1, up ? "对所有敌人施加 5 层【幻觉】。" : "对所有敌人施加 3 层【幻觉】。",
            {status(Poison, up ? 5 : 3, AllEnemies)});
        add("open_source_fission", "开源裂变", CardType::Skill, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Rare,
            1, up ? "使目标【幻觉】层数变为 3 倍，量化（消耗）。" : "使目标【幻觉】层数翻倍，量化（消耗）。",
            {std::make_shared<MultiplyPoisonEffect>(up ? PoisonFactor::Triple : PoisonFactor::Double)}, true);
        add("continuous_finetuning", "持续微调", CardType::Power, TargetType::Self, CardPool::SmallFatFish, CardRarity::Uncommon,
            up ? 1 : 2, "每回合开始时，对所有敌人施加 2 层【幻觉】。",
            {status(PoisonAllEnemiesPerTurn, 2, Self)});
        add("weight_leak", "权重泄露", CardType::Skill, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Rare,
            2, up ? "施加 8 层【幻觉】；目标阵亡时对所有敌人造成其最大生命值伤害。" : "施加 5 层【幻觉】；目标阵亡时对所有敌人造成其最大生命值伤害。",
            {status(Poison, up ? 8 : 5), status(WeightLeak, 1)});
        add("token_strike", "Token 冲击", CardType::Attack, TargetType::SingleEnemy, CardPool::Shared, CardRarity::Starter,
            1, up ? "造成 9 点伤害。" : "造成 6 点伤害。",
            {hit(up ? 9 : 6)});
        add("firewall", "防火墙", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Starter,
            1, up ? "获得 8 点护盾。" : "获得 5 点护盾。",
            {block(up ? 8 : 5)});
        add("shallow_thinking", "浅层思考", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Starter,
            0, up ? "获得 4 点护盾，抽 1 张牌。" : "获得 2 点护盾，抽 1 张牌。",
            {block(up ? 4 : 2), draw(1)});
        add("hallucination_induction", "幻觉诱导", CardType::Attack, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Uncommon,
            0, up ? "造成 4 点伤害，施加 2 层虚弱。" : "造成 3 点伤害，施加 1 层虚弱。",
            {hit(up ? 4 : 3), status(Weak, up ? 2 : 1)});
        add("elastic_scaling", "弹性扩容", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Common,
            1, up ? "获得 8 点护盾，抽 1 张牌。" : "获得 5 点护盾，抽 1 张牌。",
            {block(up ? 8 : 5), draw(1)});
        const auto compressionBlock = block(up ? 7 : 5);
        add("quantized_compression", "量化压缩", CardType::Skill, TargetType::Self, CardPool::BigFatFish, CardRarity::Common,
            1, compressionBlock->describe() + "，自选量化（消耗）1 张手牌；若量化的是状态牌或攻击牌，抽 1 张牌。",
            {compressionBlock, std::make_shared<ExhaustHandEffect>()});
        add("hot_patch", "热补丁", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Common,
            1, up ? "获得 4 点护盾，使全部手牌升级（持续至本场战斗结束）。" : "获得 4 点护盾，选 1 张手牌升级（持续至本场战斗结束）。",
            {block(4), std::make_shared<UpgradeHandEffect>(up ? UpgradeHand::All : UpgradeHand::One)});
        add("concurrency_flood", "并发洪流", CardType::Attack, TargetType::AllEnemies, CardPool::Shared, CardRarity::Uncommon,
            0, up ? "消耗全部能量，对所有敌人造成 7×X 点伤害。" : "消耗全部能量，对所有敌人造成 5×X 点伤害。",
            {hit(up ? 7 : 5, 1, 1, DamagePattern::EnergyRounds, AllEnemies)}, false, true);
        add("kv_cache_reuse", "KV 缓存复用", CardType::Power, TargetType::Self, CardPool::BigFatFish, CardRarity::Uncommon,
            0, up ? "每当你量化 1 张牌时，获得 5 点护盾。" : "每当你量化 1 张牌时，获得 3 点护盾。",
            {status(BlockOnExhaust, up ? 5 : 3, Self)});
        add("api_limit_break", "API 破限", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Rare,
            0, up ? "获得 1 点能量，抽 2 张牌，量化（消耗）。" : "获得 1 点能量，抽 1 张牌，量化（消耗）。",
            {energy(1), draw(up ? 2 : 1)}, true);
    }
    return registry;
}

} // namespace spire::game
