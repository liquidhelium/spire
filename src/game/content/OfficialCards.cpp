#include "spire/game/battle/BattleEngine.hpp"

namespace spire::game {

enum class CardOperation { DoubleBlock, MultiplyPoison, Copy, ExhaustHand, UpgradeHand, RecoverDiscard };

class CardOperationAction final : public IAction {
public:
    CardOperationAction(CardOperation op, int value, ActorId source, ActorId target, const CardDef* def)
        : op_(op), value_(value), source_(source), target_(target), def_(def) {}
    std::string debugName() const override { return "CardOperationAction"; }
private:
    bool resolvesAfterLethal() const override { return op_ == CardOperation::Copy; }
    void execute(BattleEngine& engine) override {
        const auto* player = engine.findPlayer(source_);
        if (!player || (!player->isAlive() && op_ != CardOperation::Copy)) return;
        switch (op_) {
        case CardOperation::DoubleBlock:
            if (player->block > 0) engine.enqueueTop(std::make_unique<GainBlockAction>(source_, source_, player->block));
            break;
        case CardOperation::MultiplyPoison:
            if (const auto* target = engine.findActor(target_); target && target->isAlive()) {
                const int layers = clampAmount(static_cast<std::int64_t>(value_ - 1) * target->statusStacks(StatusType::Poison));
                if (layers > 0) engine.enqueueTop(std::make_unique<ApplyStatusAction>(source_, target_, StatusType::Poison, layers));
            }
            break;
        case CardOperation::Copy: if (def_) engine.copyToDiscard(source_, *def_); break;
        case CardOperation::ExhaustHand: engine.requestCardSelection(source_, SelectionKind::ExhaustHand); break;
        case CardOperation::UpgradeHand: engine.requestCardSelection(source_, SelectionKind::UpgradeHand, value_ != 0); break;
        case CardOperation::RecoverDiscard: engine.requestCardSelection(source_, SelectionKind::RecoverDiscard); break;
        }
    }
    CardOperation op_;
    int value_;
    ActorId source_, target_;
    const CardDef* def_;
};

namespace {

class OperationEffect final : public IEffect {
public:
    OperationEffect(CardOperation op, int value) : op_(op), value_(value) {}
    void enqueue(EffectContext& ctx) const override {
        ctx.engine.enqueueBottom(std::make_unique<CardOperationAction>(op_, value_, ctx.sourceId,
            ctx.targetId.value_or(kInvalidActorId), ctx.sourceCard ? ctx.sourceCard->def : nullptr));
    }
    std::string describe() const override {
        switch (op_) {
        case CardOperation::DoubleBlock: return "使当前护盾翻倍";
        case CardOperation::MultiplyPoison: return "使目标幻觉变为 " + std::to_string(value_) + " 倍";
        case CardOperation::Copy: return "将本牌的复制加入弃牌堆";
        case CardOperation::ExhaustHand: return "选择一张手牌量化（消耗）；若为攻击牌或状态牌，抽一张牌";
        case CardOperation::UpgradeHand: return value_ ? "全部可升级手牌升级至战斗结束" : "选择一张手牌升级至战斗结束";
        case CardOperation::RecoverDiscard: return "选择一张弃牌放到抽牌堆顶";
        }
        return {};
    }
    std::string describeDynamic(const BattleEngine& engine, ActorId source, std::optional<ActorId> target) const override {
        if (op_ == CardOperation::DoubleBlock) {
            if (const auto* actor = engine.findActor(source)) return describe() + "（至 " + std::to_string(clampAmount(2LL * actor->block)) + "）";
        } else if (op_ == CardOperation::MultiplyPoison && target) {
            if (const auto* actor = engine.findActor(*target)) return describe() + "（至 " + std::to_string(clampAmount(static_cast<std::int64_t>(value_) * actor->statusStacks(StatusType::Poison))) + " 层）";
        }
        return describe();
    }
private:
    CardOperation op_;
    int value_;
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
auto operation(CardOperation op, int value = 0) { return std::make_shared<OperationEffect>(op, value); }

} // namespace

CardRegistry CardRegistry::createOfficialRegistry() {
    CardRegistry registry;
    using enum StatusType;
    using enum EffectTarget;
    using enum CardOperation;
    for (bool up : {false, true}) {
        auto add = [&](std::string id, std::string name, CardType type, TargetType target, CardPool pool, CardRarity rarity,
                       std::string art, int cost, std::string description, Effects effects, bool exhausts = false, bool x = false) {
            auto upgrade = id + "+";
            registry.registerCard(CardDef{
                .id = up ? upgrade : id, .name = up ? name + "+" : name, .description = std::move(description),
                .type = type, .target = target, .cost = cost, .exhausts = exhausts, .rarity = rarity, .pool = pool,
                .upgradedId = up ? "" : upgrade, .upgraded = up, .isXCost = x, .artPath = std::move(art), .effects = std::move(effects),
            });
        };
        add("prompt_jailbreak", "提示词越狱", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Starter,
            "插画/提示词越狱.png", 2, up ? "造成 10 点伤害，施加 3 层易伤。" : "造成 8 点伤害，施加 2 层易伤。",
            {hit(up ? 10 : 8), status(Vulnerable, up ? 3 : 2)});
        add("moe_sparse_activation", "MoE 稀疏激活", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Common,
            "插画/MoE 稀疏激活.png", 1, up ? "连续攻击 3 次，每次造成 4 点伤害。" : "连续攻击 2 次，每次造成 4 点伤害。",
            {hit(4, 1, up ? 3 : 2)});
        add("zero_cost_distillation", "零元蒸馏", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Common,
            "插画/零元蒸馏.png", 0, up ? "造成 7 点伤害，将本牌的复制加入弃牌堆。" : "造成 5 点伤害，将本牌的复制加入弃牌堆。",
            {hit(up ? 7 : 5), operation(Copy)});
        add("compute_recoil", "算力反冲", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Common,
            "插画/算力反冲.png", up ? 0 : 1, "造成等同于当前护盾值的伤害。",
            {hit(0, 1, 1, DamagePattern::CurrentBlock)});
        add("deep_thinking", "深度思考", CardType::Power, TargetType::Self, CardPool::BigFatFish, CardRarity::Uncommon,
            "插画/深度思考.png", 1, up ? "立即获得 1 点【算力】；每回合开始时，获得 1 点【算力】。" : "每回合开始时，获得 1 点【算力】。",
            up ? Effects{status(Strength, 1, Self), status(StrengthPerTurn, 1, Self)} : Effects{status(StrengthPerTurn, 1, Self)});
        add("reasoning_burst", "思维链爆发", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Uncommon,
            "插画/思维链爆发.png", 2, up ? "造成 12 点伤害，本牌受 5 倍【算力】加成。" : "造成 10 点伤害，本牌受 3 倍【算力】加成。",
            {hit(up ? 12 : 10, up ? 5 : 3)});
        add("reverse_proxy", "反向代理", CardType::Skill, TargetType::Self, CardPool::BigFatFish, CardRarity::Uncommon,
            "插画/反向代理.png", 2, up ? "获得 16 点护盾，本回合每次受到攻击反弹 6 点伤害。" : "获得 12 点护盾，本回合每次受到攻击反弹 4 点伤害。",
            {block(up ? 16 : 12), status(ThornsThisTurn, up ? 6 : 4, Self)});
        add("machine_redundancy", "多机冗余", CardType::Skill, TargetType::Self, CardPool::BigFatFish, CardRarity::Uncommon,
            "插画/多机冗余.png", up ? 1 : 2, "使你当前的护盾值翻倍。",
            {operation(DoubleBlock)});
        add("physical_disconnect", "物理拔线", CardType::Attack, TargetType::SingleEnemy, CardPool::BigFatFish, CardRarity::Rare,
            "插画/物理拔线.png", 3, up ? "造成 45 点伤害，施加 3 层虚弱，量化（消耗）。" : "造成 36 点伤害，施加 2 层虚弱，量化（消耗）。",
            {hit(up ? 45 : 36), status(Weak, up ? 3 : 2)}, true);
        add("on_premise", "本地私有化", CardType::Power, TargetType::Self, CardPool::BigFatFish, CardRarity::Rare,
            "插画/本地私有化.png", up ? 2 : 3, "回合开始时，你的护盾不再清零。",
            {status(RetainBlock, 1, Self)});
        add("attention_retrieval", "注意力检索", CardType::Attack, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Common,
            "插画/注意力检索.png", 1, up ? "造成 10 点伤害，抽 1 张牌。" : "造成 8 点伤害，抽 1 张牌。",
            {hit(up ? 10 : 8), draw(1)});
        add("context_rollback", "上下文回溯", CardType::Attack, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Common,
            "插画/上下文回溯.png", 1, up ? "造成 12 点伤害，从弃牌堆选 1 张牌放到抽牌堆顶。" : "造成 9 点伤害，从弃牌堆选 1 张牌放到抽牌堆顶。",
            {hit(up ? 12 : 9), operation(RecoverDiscard)});
        add("data_poisoning", "数据投毒", CardType::Attack, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Common,
            "插画/数据投毒.png", 1, up ? "造成 7 点伤害，施加 4 层【幻觉】。" : "造成 5 点伤害，施加 3 层【幻觉】。",
            {hit(up ? 7 : 5), status(Poison, up ? 4 : 3)});
        add("closed_source_collapse", "闭源崩塌", CardType::Attack, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Common,
            "插画/闭源崩塌.png", 1, up ? "造成 10 点伤害；若目标带有【幻觉】，再造成 10 点伤害。" : "造成 7 点伤害；若目标带有【幻觉】，再造成 7 点伤害。",
            {hit(up ? 10 : 7, 1, 2, DamagePattern::RepeatIfPoisoned)});
        add("open_source_prosperity", "开源盛世", CardType::Skill, TargetType::AllEnemies, CardPool::SmallFatFish, CardRarity::Common,
            "插画/开源盛世.png", 1, up ? "对所有敌人施加 6 层【幻觉】。" : "对所有敌人施加 4 层【幻觉】。",
            {status(Poison, up ? 6 : 4, AllEnemies)});
        add("open_source_fission", "开源裂变", CardType::Skill, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Uncommon,
            "插画/开源裂变.png", 1, up ? "使目标【幻觉】层数变为 3 倍，量化（消耗）。" : "使目标【幻觉】层数翻倍，量化（消耗）。",
            {operation(MultiplyPoison, up ? 3 : 2)}, true);
        add("continuous_finetuning", "持续微调", CardType::Power, TargetType::Self, CardPool::SmallFatFish, CardRarity::Uncommon,
            "插画/持续微调.png", 1, up ? "每回合开始时，对所有敌人施加 3 层【幻觉】。" : "每回合开始时，对所有敌人施加 2 层【幻觉】。",
            {status(PoisonAllEnemiesPerTurn, up ? 3 : 2, Self)});
        add("weight_leak", "权重泄露", CardType::Skill, TargetType::SingleEnemy, CardPool::SmallFatFish, CardRarity::Rare,
            "插画/权重泄露.png", 2, up ? "施加 9 层【幻觉】；目标阵亡时对所有敌人造成其最大生命值伤害。" : "施加 6 层【幻觉】；目标阵亡时对所有敌人造成其最大生命值伤害。",
            {status(Poison, up ? 9 : 6), status(WeightLeak, 1)});
        add("token_strike", "Token 冲击", CardType::Attack, TargetType::SingleEnemy, CardPool::Shared, CardRarity::Starter,
            "插画/Token 冲击.png", 1, up ? "造成 9 点伤害。" : "造成 6 点伤害。",
            {hit(up ? 9 : 6)});
        add("firewall", "防火墙", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Starter,
            "插画/防火墙.png", 1, up ? "获得 8 点护盾。" : "获得 5 点护盾。",
            {block(up ? 8 : 5)});
        add("shallow_thinking", "浅层思考", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Starter,
            "插画/浅层思考.png", 0, up ? "获得 5 点护盾，抽 1 张牌。" : "获得 3 点护盾，抽 1 张牌。",
            {block(up ? 5 : 3), draw(1)});
        add("hallucination_induction", "幻觉诱导", CardType::Attack, TargetType::SingleEnemy, CardPool::Shared, CardRarity::Common,
            "插画/幻觉诱导.png", 0, up ? "造成 5 点伤害，施加 2 层虚弱。" : "造成 4 点伤害，施加 1 层虚弱。",
            {hit(up ? 5 : 4), status(Weak, up ? 2 : 1)});
        add("elastic_scaling", "弹性扩容", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Common,
            "插画/弹性扩容.png", 1, up ? "获得 9 点护盾，抽 1 张牌。" : "获得 6 点护盾，抽 1 张牌。",
            {block(up ? 9 : 6), draw(1)});
        add("quantized_compression", "量化压缩", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Common,
            "插画/量化压缩.png", 1, up ? "获得 10 点护盾，自选量化（消耗）1 张手牌；若量化的是状态牌或攻击牌，抽 1 张牌。" : "获得 7 点护盾，自选量化（消耗）1 张手牌；若量化的是状态牌或攻击牌，抽 1 张牌。",
            {block(up ? 10 : 7), operation(ExhaustHand)});
        add("hot_patch", "热补丁", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Common,
            "插画/热补丁.png", 1, up ? "获得 5 点护盾，使全部手牌升级（持续至本场战斗结束）。" : "获得 5 点护盾，选 1 张手牌升级（持续至本场战斗结束）。",
            {block(5), operation(UpgradeHand, up)});
        add("concurrency_flood", "并发洪流", CardType::Attack, TargetType::AllEnemies, CardPool::Shared, CardRarity::Uncommon,
            "插画/并发洪流.png", 0, up ? "消耗全部能量，对所有敌人造成 8×X 点伤害。" : "消耗全部能量，对所有敌人造成 5×X 点伤害。",
            {hit(up ? 8 : 5, 1, 1, DamagePattern::EnergyRounds, AllEnemies)}, false, true);
        add("kv_cache_reuse", "KV 缓存复用", CardType::Power, TargetType::Self, CardPool::Shared, CardRarity::Uncommon,
            "插画/KV 缓存复用.png", 1, up ? "每当你量化 1 张牌时，获得 6 点护盾。" : "每当你量化 1 张牌时，获得 4 点护盾。",
            {status(BlockOnExhaust, up ? 6 : 4, Self)});
        add("api_limit_break", "API 破限", CardType::Skill, TargetType::Self, CardPool::Shared, CardRarity::Rare,
            "插画/API 破限.png", 0, up ? "获得 2 点能量，抽 2 张牌，量化（消耗）。" : "获得 1 点能量，抽 2 张牌，量化（消耗）。",
            {energy(up ? 2 : 1), draw(2)}, true);
    }
    return registry;
}

} // namespace spire::game
