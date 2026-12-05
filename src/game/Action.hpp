#pragma once

#include "game/Types.hpp"

#include <string>

namespace spire::game {

class BattleEngine;

class IAction {
public:
    virtual ~IAction() = default;
    [[nodiscard]] virtual std::string debugName() const = 0;

private:
    friend class BattleEngine;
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
    DamageAction(ActorId sourceId, ActorId targetId, int amount, bool piercing = false);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId sourceId_;
    ActorId targetId_;
    int amount_;
    bool piercing_;
};

class GainBlockAction final : public IAction {
public:
    GainBlockAction(ActorId sourceId, ActorId targetId, int amount);
    [[nodiscard]] std::string debugName() const override;

private:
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
    ApplyStatusAction(ActorId sourceId, ActorId targetId, StatusType status, int stacks);
    [[nodiscard]] std::string debugName() const override;

private:
    void execute(BattleEngine& engine) override;

    ActorId sourceId_;
    ActorId targetId_;
    StatusType status_;
    int stacks_;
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
