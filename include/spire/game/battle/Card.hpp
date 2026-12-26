#pragma once

#include "spire/game/battle/Types.hpp"

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace spire::game {

class BattleEngine;
struct CardDef;

struct EffectContext {
    BattleEngine& engine;
    ActorId sourceId;
    std::optional<ActorId> targetId;
    const CardDef& sourceDef;
    int energySpent;
};

class IEffect {
public:
    virtual ~IEffect() = default;
    virtual void enqueue(EffectContext& ctx) const = 0;
    [[nodiscard]] virtual std::string describe() const = 0;
    [[nodiscard]] virtual std::string describeDynamic(const BattleEngine&,
                                                      ActorId,
                                                      std::optional<ActorId>) const {
        return describe();
    }
};

enum class EffectTarget {
    CardTarget,
    Self,
    AllEnemies,
    AllAllies,
};

class DamageEffect final : public IEffect {
public:
    DamageEffect(int amount, EffectTarget scope = EffectTarget::CardTarget, bool piercing = false,
                 int strengthMultiplier = 1, int hits = 1, DamagePattern pattern = DamagePattern::Fixed);
    void enqueue(EffectContext& ctx) const override;
    [[nodiscard]] std::string describe() const override;
    [[nodiscard]] std::string describeDynamic(const BattleEngine& engine,
                                              ActorId sourceId,
                                              std::optional<ActorId> targetId) const override;

private:
    int amount_;
    EffectTarget scope_;
    bool piercing_;
    int strengthMultiplier_;
    int hits_;
    DamagePattern pattern_;
};

class GainBlockEffect final : public IEffect {
public:
    GainBlockEffect(int amount, EffectTarget scope = EffectTarget::Self);
    void enqueue(EffectContext& ctx) const override;
    [[nodiscard]] std::string describe() const override;

private:
    int amount_;
    EffectTarget scope_;
};

class ApplyStatusEffect final : public IEffect {
public:
    ApplyStatusEffect(StatusType status, int stacks, EffectTarget scope = EffectTarget::CardTarget);
    void enqueue(EffectContext& ctx) const override;
    [[nodiscard]] std::string describe() const override;

private:
    StatusType status_;
    int stacks_;
    EffectTarget scope_;
};

class DrawCardEffect final : public IEffect {
public:
    explicit DrawCardEffect(int count);
    void enqueue(EffectContext& ctx) const override;
    [[nodiscard]] std::string describe() const override;

private:
    int count_;
};

class GainEnergyEffect final : public IEffect {
public:
    explicit GainEnergyEffect(int amount);
    void enqueue(EffectContext& ctx) const override;
    [[nodiscard]] std::string describe() const override;

private:
    int amount_;
};

struct CardDef {
    std::string id;
    std::string name;
    std::string description;
    CardType type = CardType::Attack;
    TargetType target = TargetType::None;
    int cost = 0;
    bool exhausts = false;
    CardRarity rarity = CardRarity::Starter;
    CardPool pool = CardPool::Shared;
    std::string upgradedId;
    bool upgraded = false;
    bool isXCost = false;
    std::string artPath;
    std::vector<std::shared_ptr<const IEffect>> effects;

    [[nodiscard]] CardDisposition disposition() const {
        if (type == CardType::Power) return CardDisposition::Power;
        return exhausts ? CardDisposition::Exhaust : CardDisposition::Discard;
    }
};

struct CardInstance {
    CardInstanceId uid = kInvalidCardInstanceId;
    ActorId ownerId = kInvalidActorId;
    const CardDef* def = nullptr;
    std::optional<int> costOverride;

    [[nodiscard]] int effectiveCost() const {
        if (costOverride.has_value()) {
            return *costOverride;
        }
        return def ? def->cost : 0;
    }
};

class CardRegistry {
public:
    bool registerCard(CardDef def);
    [[nodiscard]] const CardDef* find(std::string_view id) const;
    // IDs are sorted lexicographically; pointers borrow this registry's definitions.
    [[nodiscard]] std::vector<const CardDef*> listCards(bool upgraded) const;
    [[nodiscard]] std::vector<std::string> filterDeckIds(const std::vector<std::string>& ids) const;
    [[nodiscard]] std::size_t size() const { return defs_.size(); }

    [[nodiscard]] static CardRegistry createCoreRegistry();
    [[nodiscard]] static CardRegistry createOfficialRegistry();
    [[nodiscard]] static const CardRegistry& official();
    [[nodiscard]] const CardDef* findUpgraded(const CardDef& def) const;

private:
    std::unordered_map<std::string, CardDef> defs_;
};

[[nodiscard]] std::string formatCardDescription(const CardDef& def,
                                                const BattleEngine& engine,
                                                ActorId sourceId,
                                                std::optional<ActorId> targetId);

} // namespace spire::game
