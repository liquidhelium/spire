#pragma once

#include "spire/game/battle/Types.hpp"

#include <string>
#include <vector>

namespace spire::game {

class BattleEngine;

class IAction {
public:
    virtual ~IAction() = default;
    [[nodiscard]] virtual std::string debugName() const = 0;

private:
    friend class BattleEngine;
    friend class DamageAction;
    bool started_ = false;
    // Only the built-in damage series can request multiple, strictly bounded steps.
    // Reactive actions still consume the runaway-hook budget.
    std::uint64_t stepsLeft_ = 1;
    [[nodiscard]] virtual bool resolvesAfterLethal() const { return false; }
    virtual void execute(BattleEngine& engine) = 0;
};

class DrawCardAction final : public IAction {
public:
    DrawCardAction(ActorId playerId, int count);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId playerId_;
    int count_;
};

class DamageAction final : public IAction {
public:
    DamageAction(ActorId sourceId, ActorId targetId, int amount, bool piercing = false, int strengthMultiplier = 1);
    DamageAction(ActorId sourceId, ActorId targetId, int amount, DamageKind kind, int strengthMultiplier = 1);
    DamageAction(ActorId sourceId, std::vector<ActorId> targets, int amount, DamageKind kind,
                 int strengthMultiplier, int rounds, DamagePattern pattern);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId sourceId_;
    // WeightLeak blasts are mandatory death reactions, not additional attacks.
    bool resolvesAfterLethal() const override { return kind_ == DamageKind::Effect; }
    std::vector<ActorId> targets_;
    std::size_t index_ = 0;
    bool secondRound_ = false;
    DamagePattern pattern_;
    int amount_;
    DamageKind kind_;
    int strengthMultiplier_;
};

class GainBlockAction final : public IAction {
public:
    GainBlockAction(ActorId sourceId, ActorId targetId, int amount);
    [[nodiscard]] std::string debugName() const override;

private:
    friend class BattleEngine;
    void execute(BattleEngine& engine) override;

    ActorId sourceId_;
    ActorId targetId_;
    int amount_;
};

class ClearBlockAction final : public IAction {
public:
    explicit ClearBlockAction(ActorId targetId);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId targetId_;
};

class ApplyStatusAction final : public IAction {
public:
    ApplyStatusAction(ActorId sourceId, ActorId targetId, StatusType status, int stacks,
                      bool allowRelicBonus = true);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId sourceId_;
    ActorId targetId_;
    StatusType status_;
    int stacks_;
    bool allowRelicBonus_ = true;
};

class TriggerPoisonAction final : public IAction {
public:
    explicit TriggerPoisonAction(ActorId targetId);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId targetId_;
};

class DecayTurnEndStatusesAction final : public IAction {
public:
    explicit DecayTurnEndStatusesAction(ActorId targetId);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId targetId_;
};

class GainEnergyAction final : public IAction {
public:
    GainEnergyAction(ActorId playerId, int amount);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId playerId_;
    int amount_;
};

class DiscardHandAction final : public IAction {
public:
    explicit DiscardHandAction(ActorId playerId);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId playerId_;
};

class EnemyActAction final : public IAction {
public:
    explicit EnemyActAction(ActorId enemyId);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId enemyId_;
};

} // namespace spire::game
