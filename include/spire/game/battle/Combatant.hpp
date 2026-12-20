#pragma once

#include "spire/game/battle/BattleEvent.hpp"
#include "spire/game/battle/Deck.hpp"
#include "spire/game/battle/Types.hpp"

#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace spire::game {

class BattleEngine;
struct EnemyState;

struct StatusEntry {
    StatusType type = StatusType::Poison;
    int stacks = 0;
};

struct Actor {
    ActorId id = kInvalidActorId;
    std::string name;
    Team team = Team::Player;
    int hp = 0;
    int maxHp = 0;
    int block = 0;
    std::vector<StatusEntry> statuses;

    [[nodiscard]] bool isAlive() const { return hp > 0; }

    [[nodiscard]] int statusStacks(StatusType type) const {
        for (const auto& entry : statuses) {
            if (entry.type == type) {
                return entry.stacks;
            }
        }
        return 0;
    }

    void addStatus(StatusType type, int delta) {
        if (delta <= 0) {
            return;
        }
        for (auto& entry : statuses) {
            if (entry.type == type) {
                entry.stacks = clampAmount(static_cast<std::int64_t>(entry.stacks) + delta);
                return;
            }
        }
        statuses.push_back(StatusEntry{type, delta});
    }

    void reduceStatus(StatusType type, int delta) {
        if (delta <= 0) {
            return;
        }
        for (auto it = statuses.begin(); it != statuses.end(); ++it) {
            if (it->type == type) {
                it->stacks -= delta;
                if (it->stacks <= 0) {
                    statuses.erase(it);
                }
                return;
            }
        }
    }
};

class ICharacterPassive {
public:
    virtual ~ICharacterPassive() = default;
    [[nodiscard]] virtual std::string id() const = 0;
    virtual void onTrigger(TriggerTiming timing,
                           const BattleEvent& event,
                           BattleEngine& engine,
                           ActorId ownerId) = 0;
};

class IRelic {
public:
    virtual ~IRelic() = default;
    [[nodiscard]] virtual std::string id() const = 0;
    [[nodiscard]] virtual std::string name() const = 0;
    [[nodiscard]] virtual std::string description() const { return {}; }
    [[nodiscard]] virtual std::string iconPath() const { return {}; }
    [[nodiscard]] virtual std::optional<int> counter() const { return std::nullopt; }
    virtual void onTrigger(TriggerTiming timing,
                           const BattleEvent& event,
                           BattleEngine& engine,
                           ActorId ownerId) = 0;
};

enum class EnemyIntentKind {
    Attack,
    HeavyAttack,
    Defend,
    AttackDefend,
    AllyDefend,
    Charge,
    Stun,
    Buff,
    Debuff,
    Rage,
};

struct EnemyIntent {
    std::string label;
    int primaryValue = 0;
    bool isAttack = false;
    ActorId preferredTargetId = kInvalidActorId;
    int secondaryValue = 0;
    EnemyIntentKind kind = EnemyIntentKind::Attack;
    std::string actionKey;
};

class IEnemyAI {
public:
    virtual ~IEnemyAI() = default;
    [[nodiscard]] virtual EnemyIntent decideIntent(const BattleEngine& engine,
                                                   const EnemyState& self) = 0;
    virtual void enqueueIntentActions(BattleEngine& engine,
                                      EnemyState& self,
                                      const EnemyIntent& intent) = 0;
    virtual bool refreshIntentOnStateChange(const BattleEngine&,
                                            const EnemyState&,
                                            EnemyIntent&) {
        return false;
    }
    [[nodiscard]] virtual int currentPhase() const { return 1; }
};

class BasicAttackEnemyAI final : public IEnemyAI {
public:
    explicit BasicAttackEnemyAI(int attackDamage, std::string attackLabel = "Attack");
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine,
                                           const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine,
                              EnemyState& self,
                              const EnemyIntent& intent) override;

private:
    int attackDamage_;
    std::string attackLabel_;
};

struct PlayerState : Actor {
    int energy = 0;
    int maxEnergy = 3;
    int drawPerTurn = 5;
    int bonusDrawNextTurn = 0;
    bool endedTurn = false;
    Deck deck;
    std::unique_ptr<ICharacterPassive> passive;
    std::vector<std::unique_ptr<IRelic>> relics;
};

struct EnemyState : Actor {
    std::string archetypeId;
    int phase = 1;
    bool blockBrokenByPlayerThisTurn = false;
    EnemyIntent intent;
    std::unique_ptr<IEnemyAI> ai;
};

} // namespace spire::game
