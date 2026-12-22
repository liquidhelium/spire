#include "spire/game/battle/Relic.hpp"

#include "spire/game/battle/Action.hpp"
#include "spire/game/battle/BattleEngine.hpp"

#include <algorithm>
#include <unordered_set>
#include <utility>

namespace spire::game {
namespace {

void grantRelicBlock(BattleEngine& engine, ActorId owner, const std::string& name, int amount) {
    engine.emitRelicTrigger(owner, name, amount);
    engine.enqueueTop(std::make_unique<GainBlockAction>(owner, owner, amount));
}

class RelicGrantBlockAction final : public IAction {
public:
    RelicGrantBlockAction(ActorId owner, std::string name, int amount, bool requireZeroBlock)
        : owner_(owner), name_(std::move(name)), amount_(amount), requireZeroBlock_(requireZeroBlock) {}
    std::string debugName() const override { return "RelicGrantBlockAction"; }

private:
    void execute(BattleEngine& engine) override {
        const auto* player = engine.findPlayer(owner_);
        if (!player || !player->isAlive() || amount_ <= 0) {
            return;
        }
        if (requireZeroBlock_ && player->block != 0) {
            return;
        }
        grantRelicBlock(engine, owner_, name_, amount_);
    }

    ActorId owner_;
    std::string name_;
    int amount_;
    bool requireZeroBlock_;
};

class RelicBonusDrawAction final : public IAction {
public:
    RelicBonusDrawAction(ActorId owner, std::string name, int extraCards)
        : owner_(owner), name_(std::move(name)), extraCards_(extraCards) {}
    std::string debugName() const override { return "RelicBonusDrawAction"; }

private:
    void execute(BattleEngine& engine) override {
        const auto* player = engine.findPlayer(owner_);
        if (!player || !player->isAlive() || extraCards_ <= 0) {
            return;
        }
        engine.addBonusDrawNextTurn(owner_, extraCards_);
        engine.emitRelicTrigger(owner_, name_, extraCards_);
    }

    ActorId owner_;
    std::string name_;
    int extraCards_;
};

class RelicBase : public IRelic {
public:
    explicit RelicBase(const RelicDef& def)
        : id_(def.id), name_(def.name), description_(def.description), iconPath_(def.iconPath) {}

    std::string id() const override { return id_; }
    std::string name() const override { return name_; }
    std::string description() const override { return description_; }
    std::string iconPath() const override { return iconPath_; }

protected:
    std::string id_;
    std::string name_;
    std::string description_;
    std::string iconPath_;
};

class AutoBackupRelic final : public RelicBase {
public:
    using RelicBase::RelicBase;

    void onTrigger(TriggerTiming timing,
                   const BattleEvent& event,
                   BattleEngine& engine,
                   ActorId ownerId) override {
        if (timing != TriggerTiming::OnBattleEnd || !event.flag || engine.phase() != BattlePhase::Victory) {
            return;
        }
        const int healed = engine.healActor(ownerId, 4);
        const auto* owner = engine.findPlayer(ownerId);
        engine.emitRelicTrigger(ownerId, name_, healed, owner ? owner->hp : 0);
    }
};

class PreloadCacheRelic final : public RelicBase {
public:
    using RelicBase::RelicBase;

    void onTrigger(TriggerTiming timing,
                   const BattleEvent&,
                   BattleEngine& engine,
                   ActorId ownerId) override {
        if (timing != TriggerTiming::OnBattleStart) {
            return;
        }
        engine.enqueueBottom(std::make_unique<RelicBonusDrawAction>(ownerId, name_, 2));
    }
};

class BastionHostRelic final : public RelicBase {
public:
    using RelicBase::RelicBase;

    void onTrigger(TriggerTiming timing,
                   const BattleEvent&,
                   BattleEngine& engine,
                   ActorId ownerId) override {
        if (timing != TriggerTiming::OnBattleStart) {
            return;
        }
        engine.enqueueBottom(std::make_unique<RelicGrantBlockAction>(ownerId, name_, 5, false));
    }
};

class TurboFanRelic final : public RelicBase {
public:
    using RelicBase::RelicBase;

    std::optional<int> counter() const override { return attackCount_; }

    void onTrigger(TriggerTiming timing,
                   const BattleEvent& event,
                   BattleEngine& engine,
                   ActorId ownerId) override {
        if (timing == TriggerTiming::OnTurnStart) {
            attackCount_ = 0;
            return;
        }
        if (timing != TriggerTiming::OnCardPlayed || event.sourceId != ownerId) {
            return;
        }
        const CardDef* def = engine.findCardDefinition(event.cardDefId);
        if (!def || def->type != CardType::Attack) {
            return;
        }
        // Queue the count itself: a selection can pause the card, or a lethal
        // hit can cancel the entire reaction before the card finishes.
        engine.enqueueBottom(std::make_unique<CountAttackAction>(ownerId, *this));
    }

private:
    class CountAttackAction final : public IAction {
    public:
        CountAttackAction(ActorId owner, TurboFanRelic& fan) : owner_(owner), fan_(fan) {}
        std::string debugName() const override { return "CountAttackAction"; }

    private:
        void execute(BattleEngine& engine) override {
            const auto* player = engine.findPlayer(owner_);
            if (!player || !player->isAlive()) return;
            if (++fan_.attackCount_ == 3) {
                fan_.attackCount_ = 0;
                grantRelicBlock(engine, owner_, fan_.name_, 4);
            }
        }
        ActorId owner_;
        TurboFanRelic& fan_;
    };

    int attackCount_ = 0;
};

class MaliciousPayloadChipRelic final : public RelicBase {
public:
    using RelicBase::RelicBase;

    void onTrigger(TriggerTiming timing,
                   const BattleEvent& event,
                   BattleEngine& engine,
                   ActorId ownerId) override {
        if (timing == TriggerTiming::OnBattleStart) {
            lastTriggeredRound_ = 0;
            return;
        }
        if (timing != TriggerTiming::OnStatusApplied || engine.round() == lastTriggeredRound_) {
            return;
        }
        if (event.status != StatusType::Poison || event.sourceId != ownerId || !event.flag || event.value <= 0) {
            return;
        }
        const auto* target = engine.findActor(event.targetId);
        if (!target || !target->isAlive()) {
            return;
        }
        engine.emitRelicTrigger(ownerId, name_, 1, 0, event.targetId);
        engine.enqueueTop(std::make_unique<ApplyStatusAction>(ownerId, event.targetId, StatusType::Poison, 1, false));
        lastTriggeredRound_ = engine.round();
    }

private:
    int lastTriggeredRound_ = 0;
};

class UpsBackupPowerRelic final : public RelicBase {
public:
    using RelicBase::RelicBase;

    void onTrigger(TriggerTiming timing,
                   const BattleEvent& event,
                   BattleEngine& engine,
                   ActorId ownerId) override {
        if (timing != TriggerTiming::OnTurnEnd || event.sourceId != ownerId) {
            return;
        }
        engine.enqueueBottom(std::make_unique<RelicGrantBlockAction>(ownerId, name_, 3, true));
    }
};

template <typename RelicT>
RelicRegistry::Factory makeFactory() {
    return [](const RelicDef& def) { return std::make_unique<RelicT>(def); };
}

} // namespace

bool RelicRegistry::registerRelic(RelicDef def, Factory factory) {
    if (def.id.empty() || !factory) {
        return false;
    }
    std::string key = def.id;
    auto [_, inserted] = entries_.emplace(std::move(key), Entry{std::move(def), std::move(factory)});
    return inserted;
}

const RelicDef* RelicRegistry::find(std::string_view id) const {
    const auto it = entries_.find(std::string(id));
    return it == entries_.end() ? nullptr : &it->second.def;
}

std::unique_ptr<IRelic> RelicRegistry::create(std::string_view id) const {
    const auto it = entries_.find(std::string(id));
    if (it == entries_.end() || !it->second.factory) {
        return nullptr;
    }
    return it->second.factory(it->second.def);
}

std::vector<const RelicDef*> RelicRegistry::listRelics() const {
    std::vector<const RelicDef*> result;
    result.reserve(entries_.size());
    for (const auto& [_, entry] : entries_) {
        result.push_back(&entry.def);
    }
    std::sort(result.begin(), result.end(),
              [](const RelicDef* a, const RelicDef* b) { return a->id < b->id; });
    return result;
}

std::vector<std::string> RelicRegistry::filterRelicIds(const std::vector<std::string>& ids) const {
    std::vector<std::string> result;
    std::unordered_set<std::string> seen;
    for (const auto& id : ids) {
        if (find(id) && seen.insert(id).second) {
            result.push_back(id);
        }
    }
    return result;
}

RelicRegistry RelicRegistry::createOfficialRegistry() {
    RelicRegistry registry;
    registry.registerRelic(
        RelicDef{
            .id = "auto_backup",
            .name = "自动备份",
            .description = "战斗胜利后，回复 4 点生命",
            .pool = CardPool::BigFatFish,
            .rarity = RelicRarity::Starter,
            .trigger = TriggerTiming::OnBattleEnd,
            .triggerLabel = "战斗结束",
            .iconPath = "relics/自动备份.png",
            .hasCounter = false,
        },
        makeFactory<AutoBackupRelic>());
    registry.registerRelic(
        RelicDef{
            .id = "preload_cache",
            .name = "预加载缓存",
            .description = "每场战斗第 1 回合开始时，额外抽 2 张牌",
            .pool = CardPool::SmallFatFish,
            .rarity = RelicRarity::Starter,
            .trigger = TriggerTiming::OnBattleStart,
            .triggerLabel = "战斗开始",
            .iconPath = "relics/预加载缓存.png",
            .hasCounter = false,
        },
        makeFactory<PreloadCacheRelic>());
    registry.registerRelic(
        RelicDef{
            .id = "bastion_host",
            .name = "前置堡垒机",
            .description = "每场战斗开始时，获得 5 点护盾",
            .pool = CardPool::Shared,
            .rarity = RelicRarity::Common,
            .trigger = TriggerTiming::OnBattleStart,
            .triggerLabel = "战斗开始",
            .iconPath = "relics/前置堡垒机.png",
            .hasCounter = false,
        },
        makeFactory<BastionHostRelic>());
    registry.registerRelic(
        RelicDef{
            .id = "turbo_fan",
            .name = "涡轮散热扇",
            .description = "每回合每打出 3 张攻击牌，获得 4 点护盾",
            .pool = CardPool::Shared,
            .rarity = RelicRarity::Uncommon,
            .trigger = TriggerTiming::OnCardPlayed,
            .triggerLabel = "出牌时",
            .iconPath = "relics/涡轮散热扇.png",
            .hasCounter = true,
        },
        makeFactory<TurboFanRelic>());
    registry.registerRelic(
        RelicDef{
            .id = "malicious_payload_chip",
            .name = "恶意载荷芯片",
            .description = "每回合首次通过卡牌施加【幻觉】时，对该目标额外施加 1 层【幻觉】（倍增效果不触发）",
            .pool = CardPool::SmallFatFish,
            .rarity = RelicRarity::Uncommon,
            .trigger = TriggerTiming::OnStatusApplied,
            .triggerLabel = "施加【幻觉】时",
            .iconPath = "relics/恶意载荷芯片.png",
            .hasCounter = false,
        },
        makeFactory<MaliciousPayloadChipRelic>());
    registry.registerRelic(
        RelicDef{
            .id = "ups_backup_power",
            .name = "UPS备用电源",
            .description = "回合结束时，如果你没有任何护盾，获得 3 点护盾",
            .pool = CardPool::Shared,
            .rarity = RelicRarity::Common,
            .trigger = TriggerTiming::OnTurnEnd,
            .triggerLabel = "回合结束",
            .iconPath = "relics/UPS备用电源.png",
            .hasCounter = false,
        },
        makeFactory<UpsBackupPowerRelic>());
    return registry;
}

std::string starterRelic(CharacterId id) {
    return id == CharacterId::BigFatFish ? "auto_backup" : "preload_cache";
}

const std::vector<std::string>& relicRewardPool() {
    static const std::vector<std::string> pool = {
        "bastion_host",
        "turbo_fan",
        "malicious_payload_chip",
        "ups_backup_power",
    };
    return pool;
}

} // namespace spire::game
