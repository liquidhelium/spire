#pragma once

#include "game/Types.hpp"

#include <string>

namespace spire::game {

class BattleEngine;

class IAction {
public:
    virtual ~IAction() = default;
    virtual void execute(BattleEngine& engine) = 0;
    [[nodiscard]] virtual std::string debugName() const = 0;
};

class DrawCardAction final : public IAction {
public:
    DrawCardAction(ActorId playerId, int count);
    void execute(BattleEngine& engine) override;
    [[nodiscard]] std::string debugName() const override;

private:
    ActorId playerId_;
    int count_;
};

class DamageAction final : public IAction {
public:
    DamageAction(ActorId sourceId, ActorId targetId, int amount, bool piercing = false);
    void execute(BattleEngine& engine) override;
    [[nodiscard]] std::string debugName() const override;

private:
    ActorId sourceId_;
    ActorId targetId_;
    int amount_;
    bool piercing_;
};

class GainBlockAction final : public IAction {
public:
    GainBlockAction(ActorId targetId, int amount);
    void execute(BattleEngine& engine) override;
    [[nodiscard]] std::string debugName() const override;

private:
    ActorId targetId_;
    int amount_;
};

class ClearBlockAction final : public IAction {
public:
    explicit ClearBlockAction(ActorId targetId);
    void execute(BattleEngine& engine) override;
    [[nodiscard]] std::string debugName() const override;

private:
    ActorId targetId_;
};

class ApplyStatusAction final : public IAction {
public:
    ApplyStatusAction(ActorId sourceId, ActorId targetId, StatusType status, int stacks);
    void execute(BattleEngine& engine) override;
    [[nodiscard]] std::string debugName() const override;

private:
    ActorId sourceId_;
    ActorId targetId_;
    StatusType status_;
    int stacks_;
};

class TriggerPoisonAction final : public IAction {
public:
    explicit TriggerPoisonAction(ActorId targetId);
    void execute(BattleEngine& engine) override;
    [[nodiscard]] std::string debugName() const override;

private:
    ActorId targetId_;
};

class GainEnergyAction final : public IAction {
public:
    GainEnergyAction(ActorId playerId, int amount);
    void execute(BattleEngine& engine) override;
    [[nodiscard]] std::string debugName() const override;

private:
    ActorId playerId_;
    int amount_;
};

class DiscardHandAction final : public IAction {
public:
    explicit DiscardHandAction(ActorId playerId);
    void execute(BattleEngine& engine) override;
    [[nodiscard]] std::string debugName() const override;

private:
    ActorId playerId_;
};

class EnemyActAction final : public IAction {
public:
    explicit EnemyActAction(ActorId enemyId);
    void execute(BattleEngine& engine) override;
    [[nodiscard]] std::string debugName() const override;

private:
    ActorId enemyId_;
};

} // namespace spire::game
