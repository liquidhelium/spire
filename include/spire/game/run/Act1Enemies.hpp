#pragma once

#include "spire/game/battle/BattleEngine.hpp"
#include "spire/game/battle/Combatant.hpp"

#include <array>
#include <string>

namespace spire::game {

class ComplianceSentinelAI final : public IEnemyAI {
public:
    explicit ComplianceSentinelAI(int attackDamage = 5, std::string label = "例行审查");
    explicit ComplianceSentinelAI(std::array<int, 3> cycle, std::string label = "例行审查");
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;

private:
    std::array<int, 3> cycle_;
    int step_ = 0;
    std::string label_;
};

class CacheHermitCrabAI final : public IEnemyAI {
public:
    explicit CacheHermitCrabAI(int writeDamage = 7, int writeBlock = 7, int releaseDamage = 13);
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;

private:
    int writeDamage_;
    int writeBlock_;
    int releaseDamage_;
    int step_ = 0;
};

class RetryJellyfishAI final : public IEnemyAI {
public:
    explicit RetryJellyfishAI(std::array<int, 3> cycle = {6, 10, 16}, int startPhaseOffset = 0);
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;

private:
    std::array<int, 3> cycle_;
    int startPhaseOffset_;
    int step_ = 0;
};

class ConcurrentOperatorAI final : public IEnemyAI {
public:
    explicit ConcurrentOperatorAI(int answerBlock = 6, int answerStrength = 2, int overloadHitDamage = 6, int disconnectDamage = 9, int startStep = 0);
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;

private:
    int answerBlock_;
    int answerStrength_;
    int overloadHitDamage_;
    int disconnectDamage_;
    int step_ = 0;
};

class ArchiveDestroyerAI final : public IEnemyAI {
public:
    explicit ArchiveDestroyerAI(int devourDamage = 9, int devourBlock = 6, int distillDamage = 17, int scanWeak = 1);
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;

private:
    int devourDamage_;
    int devourBlock_;
    int distillDamage_;
    int scanWeak_;
    int step_ = 0;
};

class PatchOctopusAI final : public IEnemyAI {
public:
    explicit PatchOctopusAI(ActorId beneficiaryId, int shieldAmount = 7, int attackDamage = 6, int soloAttackDamage = 7);
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;

private:
    ActorId beneficiaryId_;
    int shieldAmount_;
    int attackDamage_;
    int soloAttackDamage_;
    int step_ = 0;
};

class ComputeMonopolistAI final : public IEnemyAI {
public:
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;

private:
    int step_ = 0;
};

class SecurityParanoidAI final : public IEnemyAI {
public:
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;
    bool refreshIntentOnStateChange(const BattleEngine& engine,
                                    const EnemyState& self,
                                    EnemyIntent& intent) override;

private:
    int step_ = 0;
};

class TwinsDiscriminatorAI final : public IEnemyAI {
public:
    void setPartnerId(ActorId partnerId) { partnerId_ = partnerId; }
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;

private:
    ActorId partnerId_ = kInvalidActorId;
    int step_ = 0;
};

class TwinsGeneratorAI final : public IEnemyAI {
public:
    explicit TwinsGeneratorAI(ActorId partnerId);
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;

private:
    ActorId partnerId_;
    int step_ = 0;
};

class BanEnforcerAI final : public IEnemyAI {
public:
    explicit BanEnforcerAI(int normalDamage = 10, int enragedDamage = 17);
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;
    bool refreshIntentOnStateChange(const BattleEngine& engine,
                                    const EnemyState& self,
                                    EnemyIntent& intent) override;
    [[nodiscard]] int currentPhase() const override { return enraged_ ? 2 : 1; }

private:
    int normalDamage_;
    int enragedDamage_;
    bool enraged_ = false;
    bool enragedNextTurn_ = false;
};

class BossDarioAI final : public IEnemyAI {
public:
    [[nodiscard]] EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override;
    void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override;
    bool refreshIntentOnStateChange(const BattleEngine& engine,
                                    const EnemyState& self,
                                    EnemyIntent& intent) override;
    [[nodiscard]] int currentPhase() const override { return phase_; }

private:
    int phase_ = 1;
    bool phase2Triggered_ = false;
    bool pendingPhase2_ = false;
    int p1Step_ = 0;
    int p2Step_ = 0;
};

} // namespace spire::game
