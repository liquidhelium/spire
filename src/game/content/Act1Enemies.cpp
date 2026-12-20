#include "spire/game/run/Act1Enemies.hpp"

#include "spire/game/battle/Action.hpp"

#include <utility>

namespace spire::game {
namespace {

ActorId firstLivingPlayerId(const BattleEngine& engine) {
    for (const auto& player : engine.players()) {
        if (player.isAlive()) {
            return player.id;
        }
    }
    return kInvalidActorId;
}

ActorId resolveLivingPlayerTarget(const BattleEngine& engine, ActorId preferredId) {
    const auto* preferred = engine.findPlayer(preferredId);
    if (preferred && preferred->isAlive()) {
        return preferredId;
    }
    return firstLivingPlayerId(engine);
}

void enqueueStandardAttack(BattleEngine& engine, const EnemyState& self, const EnemyIntent& intent) {
    const ActorId targetId = resolveLivingPlayerTarget(engine, intent.preferredTargetId);
    if (targetId != kInvalidActorId && intent.primaryValue > 0) {
        engine.enqueueBottom(std::make_unique<DamageAction>(self.id, targetId, intent.primaryValue, false));
    }
}

} // namespace

ComplianceSentinelAI::ComplianceSentinelAI(int attackDamage, std::string label)
    : attackDamage_(attackDamage), label_(std::move(label)) {}

EnemyIntent ComplianceSentinelAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    return EnemyIntent{
        .label = label_,
        .primaryValue = attackDamage_,
        .isAttack = true,
        .preferredTargetId = firstLivingPlayerId(engine),
        .secondaryValue = 0,
        .kind = EnemyIntentKind::Attack,
        .actionKey = "compliance_sentinel_routine",
    };
}

void ComplianceSentinelAI::enqueueIntentActions(BattleEngine& engine,
                                                EnemyState& self,
                                                const EnemyIntent& intent) {
    enqueueStandardAttack(engine, self, intent);
}

EnemyIntent CacheHermitCrabAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int step = step_++;
    const ActorId targetId = firstLivingPlayerId(engine);
    if (step % 2 == 0) {
        return EnemyIntent{
            .label = "缓存写入",
            .primaryValue = 3,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 6,
            .kind = EnemyIntentKind::AttackDefend,
            .actionKey = "cache_hermit_crab_write",
        };
    }
    return EnemyIntent{
        .label = "缓存释放",
        .primaryValue = 9,
        .isAttack = true,
        .preferredTargetId = targetId,
        .secondaryValue = 0,
        .kind = EnemyIntentKind::Attack,
        .actionKey = "cache_hermit_crab_release",
    };
}

void CacheHermitCrabAI::enqueueIntentActions(BattleEngine& engine,
                                             EnemyState& self,
                                             const EnemyIntent& intent) {
    enqueueStandardAttack(engine, self, intent);
    if (intent.secondaryValue > 0) {
        engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, self.id, intent.secondaryValue));
    }
}

RetryJellyfishAI::RetryJellyfishAI(std::array<int, 3> cycle, int startPhaseOffset)
    : cycle_(cycle), startPhaseOffset_(startPhaseOffset) {}

EnemyIntent RetryJellyfishAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 3;
    const int lamp = (idx + startPhaseOffset_) % 3;
    const int dmg = cycle_[static_cast<std::size_t>(idx)];
    const char* label = lamp == 0 ? "一灯 · 触须甩击"
                      : lamp == 1 ? "二灯 · 触须甩击"
                                  : "三灯 · 触须甩击";
    const char* key = lamp == 0 ? "retry_jellyfish_1"
                    : lamp == 1 ? "retry_jellyfish_2"
                                : "retry_jellyfish_3";
    return EnemyIntent{
        .label = label,
        .primaryValue = dmg,
        .isAttack = true,
        .preferredTargetId = firstLivingPlayerId(engine),
        .secondaryValue = 0,
        .kind = lamp == 2 ? EnemyIntentKind::HeavyAttack : EnemyIntentKind::Attack,
        .actionKey = key,
    };
}

void RetryJellyfishAI::enqueueIntentActions(BattleEngine& engine,
                                            EnemyState& self,
                                            const EnemyIntent& intent) {
    enqueueStandardAttack(engine, self, intent);
}

EnemyIntent ConcurrentOperatorAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 3;
    const ActorId targetId = firstLivingPlayerId(engine);
    if (idx == 0) {
        return EnemyIntent{
            .label = "接听来电",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = kInvalidActorId,
            .secondaryValue = 4,
            .kind = EnemyIntentKind::Defend,
            .actionKey = "concurrent_operator_answer",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "过载甩击",
            .primaryValue = 11,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::HeavyAttack,
            .actionKey = "concurrent_operator_overload",
        };
    }
    return EnemyIntent{
        .label = "断线",
        .primaryValue = 4,
        .isAttack = true,
        .preferredTargetId = targetId,
        .secondaryValue = 0,
        .kind = EnemyIntentKind::Attack,
        .actionKey = "concurrent_operator_disconnect",
    };
}

void ConcurrentOperatorAI::enqueueIntentActions(BattleEngine& engine,
                                                EnemyState& self,
                                                const EnemyIntent& intent) {
    if (intent.secondaryValue > 0) {
        engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, self.id, intent.secondaryValue));
    }
    if (intent.isAttack) {
        enqueueStandardAttack(engine, self, intent);
    }
}

EnemyIntent ArchiveDestroyerAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 3;
    const ActorId targetId = firstLivingPlayerId(engine);
    if (idx == 0) {
        return EnemyIntent{
            .label = "古籍扫描",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = kInvalidActorId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Charge,
            .actionKey = "archive_destroyer_scan",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "数据吞噬",
            .primaryValue = 5,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 5,
            .kind = EnemyIntentKind::AttackDefend,
            .actionKey = "archive_destroyer_devour",
        };
    }
    return EnemyIntent{
        .label = "暴力蒸馏",
        .primaryValue = 12,
        .isAttack = true,
        .preferredTargetId = targetId,
        .secondaryValue = 0,
        .kind = EnemyIntentKind::HeavyAttack,
        .actionKey = "archive_destroyer_distill",
    };
}

void ArchiveDestroyerAI::enqueueIntentActions(BattleEngine& engine,
                                              EnemyState& self,
                                              const EnemyIntent& intent) {
    if (intent.isAttack) {
        enqueueStandardAttack(engine, self, intent);
    }
    if (intent.secondaryValue > 0) {
        engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, self.id, intent.secondaryValue));
    }
}

PatchOctopusAI::PatchOctopusAI(ActorId beneficiaryId, int shieldAmount, int attackDamage)
    : beneficiaryId_(beneficiaryId), shieldAmount_(shieldAmount), attackDamage_(attackDamage) {}

EnemyIntent PatchOctopusAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int step = step_++;
    const auto* ally = engine.findEnemy(beneficiaryId_);
    if (ally && ally->isAlive() && step % 2 == 0) {
        return EnemyIntent{
            .label = "紧急热补丁",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = beneficiaryId_,
            .secondaryValue = shieldAmount_,
            .kind = EnemyIntentKind::AllyDefend,
            .actionKey = "patch_octopus_support",
        };
    }
    return EnemyIntent{
        .label = "胶带抽击",
        .primaryValue = attackDamage_,
        .isAttack = true,
        .preferredTargetId = firstLivingPlayerId(engine),
        .secondaryValue = 0,
        .kind = EnemyIntentKind::Attack,
        .actionKey = "patch_octopus_whip",
    };
}

void PatchOctopusAI::enqueueIntentActions(BattleEngine& engine,
                                          EnemyState& self,
                                          const EnemyIntent& intent) {
    if (intent.kind == EnemyIntentKind::AllyDefend) {
        const auto* ally = engine.findEnemy(intent.preferredTargetId);
        if (ally && ally->isAlive() && intent.secondaryValue > 0) {
            engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, ally->id, intent.secondaryValue));
        }
        return;
    }
    enqueueStandardAttack(engine, self, intent);
}

EnemyIntent ComputeMonopolistAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 4;
    const ActorId targetId = firstLivingPlayerId(engine);
    if (idx == 0) {
        return EnemyIntent{
            .label = "矩阵乘法",
            .primaryValue = 8,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Attack,
            .actionKey = "compute_monopolist_matmul",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "扩建数据中心",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = kInvalidActorId,
            .secondaryValue = 8,
            .kind = EnemyIntentKind::Defend,
            .actionKey = "compute_monopolist_expand",
        };
    }
    if (idx == 2) {
        return EnemyIntent{
            .label = "暴力推理",
            .primaryValue = 18,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::HeavyAttack,
            .actionKey = "compute_monopolist_infer",
        };
    }
    return EnemyIntent{
        .label = "显存溢出",
        .primaryValue = 0,
        .isAttack = false,
        .preferredTargetId = kInvalidActorId,
        .secondaryValue = 0,
        .kind = EnemyIntentKind::Stun,
        .actionKey = "compute_monopolist_oom",
    };
}

void ComputeMonopolistAI::enqueueIntentActions(BattleEngine& engine,
                                               EnemyState& self,
                                               const EnemyIntent& intent) {
    if (intent.secondaryValue > 0) {
        engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, self.id, intent.secondaryValue));
    }
    if (intent.isAttack) {
        enqueueStandardAttack(engine, self, intent);
    }
}

EnemyIntent SecurityParanoidAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 3;
    const ActorId targetId = firstLivingPlayerId(engine);
    if (idx == 0) {
        return EnemyIntent{
            .label = "平板反击",
            .primaryValue = 7,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Attack,
            .actionKey = "security_paranoid_counter",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "警戒升级",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = kInvalidActorId,
            .secondaryValue = 10,
            .kind = EnemyIntentKind::Defend,
            .actionKey = "security_paranoid_alert",
        };
    }
    return EnemyIntent{
        .label = "封禁（破盾后6）",
        .primaryValue = 15,
        .isAttack = true,
        .preferredTargetId = targetId,
        .secondaryValue = 0,
        .kind = EnemyIntentKind::HeavyAttack,
        .actionKey = "security_paranoid_ban",
    };
}

void SecurityParanoidAI::enqueueIntentActions(BattleEngine& engine,
                                              EnemyState& self,
                                              const EnemyIntent& intent) {
    if (intent.secondaryValue > 0) {
        engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, self.id, intent.secondaryValue));
    }
    if (intent.isAttack) {
        enqueueStandardAttack(engine, self, intent);
    }
}

bool SecurityParanoidAI::refreshIntentOnStateChange(const BattleEngine&,
                                                    const EnemyState& self,
                                                    EnemyIntent& intent) {
    if (intent.actionKey == "security_paranoid_ban" && self.blockBrokenByPlayerThisTurn) {
        intent.label = "封禁（已破盾）";
        intent.primaryValue = 6;
        intent.kind = EnemyIntentKind::Attack;
        intent.actionKey = "security_paranoid_ban_broken";
        return true;
    }
    return false;
}

EnemyIntent TwinsDiscriminatorAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int step = step_++;
    const ActorId targetId = firstLivingPlayerId(engine);
    const auto* partner = engine.findEnemy(partnerId_);
    if (!partner || !partner->isAlive()) {
        return EnemyIntent{
            .label = "离线暴走",
            .primaryValue = 9,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Rage,
            .actionKey = "twins_discriminator_rage",
        };
    }
    if (step % 2 == 0) {
        return EnemyIntent{
            .label = "评分牌重击",
            .primaryValue = 7,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Attack,
            .actionKey = "twins_discriminator_heavy",
        };
    }
    return EnemyIntent{
        .label = "质量评估",
        .primaryValue = 4,
        .isAttack = true,
        .preferredTargetId = targetId,
        .secondaryValue = 0,
        .kind = EnemyIntentKind::Attack,
        .actionKey = "twins_discriminator_eval",
    };
}

void TwinsDiscriminatorAI::enqueueIntentActions(BattleEngine& engine,
                                                EnemyState& self,
                                                const EnemyIntent& intent) {
    enqueueStandardAttack(engine, self, intent);
}

TwinsGeneratorAI::TwinsGeneratorAI(ActorId partnerId) : partnerId_(partnerId) {}

EnemyIntent TwinsGeneratorAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int step = step_++;
    const ActorId targetId = firstLivingPlayerId(engine);
    const auto* partner = engine.findEnemy(partnerId_);
    if (!partner || !partner->isAlive()) {
        return EnemyIntent{
            .label = "离线暴走",
            .primaryValue = 9,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Rage,
            .actionKey = "twins_generator_rage",
        };
    }
    if (step % 2 == 0) {
        return EnemyIntent{
            .label = "合成数据",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = partnerId_,
            .secondaryValue = 6,
            .kind = EnemyIntentKind::AllyDefend,
            .actionKey = "twins_generator_shield",
        };
    }
    return EnemyIntent{
        .label = "批量生成",
        .primaryValue = 7,
        .isAttack = true,
        .preferredTargetId = targetId,
        .secondaryValue = 0,
        .kind = EnemyIntentKind::Attack,
        .actionKey = "twins_generator_attack",
    };
}

void TwinsGeneratorAI::enqueueIntentActions(BattleEngine& engine,
                                            EnemyState& self,
                                            const EnemyIntent& intent) {
    if (intent.kind == EnemyIntentKind::AllyDefend) {
        const auto* partner = engine.findEnemy(intent.preferredTargetId);
        if (partner && partner->isAlive() && intent.secondaryValue > 0) {
            engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, partner->id, intent.secondaryValue));
        }
        return;
    }
    enqueueStandardAttack(engine, self, intent);
}

BanEnforcerAI::BanEnforcerAI(int normalDamage, int enragedDamage)
    : normalDamage_(normalDamage), enragedDamage_(enragedDamage) {}

EnemyIntent BanEnforcerAI::decideIntent(const BattleEngine& engine, const EnemyState& self) {
    const ActorId targetId = firstLivingPlayerId(engine);
    if (enraged_ || (self.isAlive() && self.hp <= self.maxHp / 2)) {
        enraged_ = true;
        return EnemyIntent{
            .label = "半血重击",
            .primaryValue = enragedDamage_,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Rage,
            .actionKey = "ban_enforcer_heavy",
        };
    }
    return EnemyIntent{
        .label = "通常攻击",
        .primaryValue = normalDamage_,
        .isAttack = true,
        .preferredTargetId = targetId,
        .secondaryValue = 0,
        .kind = EnemyIntentKind::Attack,
        .actionKey = "ban_enforcer_normal",
    };
}

void BanEnforcerAI::enqueueIntentActions(BattleEngine& engine,
                                         EnemyState& self,
                                         const EnemyIntent& intent) {
    enqueueStandardAttack(engine, self, intent);
}

bool BanEnforcerAI::refreshIntentOnStateChange(const BattleEngine& engine,
                                               const EnemyState& self,
                                               EnemyIntent& intent) {
    if (!enraged_ && self.isAlive() && self.hp <= self.maxHp / 2) {
        enraged_ = true;
        intent = EnemyIntent{
            .label = "半血重击",
            .primaryValue = enragedDamage_,
            .isAttack = true,
            .preferredTargetId = resolveLivingPlayerTarget(engine, intent.preferredTargetId),
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Rage,
            .actionKey = "ban_enforcer_heavy",
        };
        return true;
    }
    return false;
}

EnemyIntent BossDarioAI::decideIntent(const BattleEngine& engine, const EnemyState& self) {
    const ActorId targetId = firstLivingPlayerId(engine);
    if (!phase2Triggered_ && self.isAlive() && self.hp <= self.maxHp / 2) {
        phase2Triggered_ = true;
        phase_ = 2;
        return EnemyIntent{
            .label = "终极封号令",
            .primaryValue = 16,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Rage,
            .actionKey = "boss_dario_suspend",
        };
    }
    if (!phase2Triggered_) {
        const int idx = p1Step_++ % 3;
        if (idx == 0) {
            return EnemyIntent{
                .label = "万字安全声明",
                .primaryValue = 0,
                .isAttack = false,
                .preferredTargetId = kInvalidActorId,
                .secondaryValue = 8,
                .kind = EnemyIntentKind::Defend,
                .actionKey = "boss_dario_statement",
            };
        }
        if (idx == 1) {
            return EnemyIntent{
                .label = "地区全面清退",
                .primaryValue = 12,
                .isAttack = true,
                .preferredTargetId = targetId,
                .secondaryValue = 0,
                .kind = EnemyIntentKind::Attack,
                .actionKey = "boss_dario_evict",
            };
        }
        return EnemyIntent{
            .label = "合规铁拳",
            .primaryValue = 8,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Attack,
            .actionKey = "boss_dario_punch",
        };
    }

    const int idx = p2Step_++ % 3;
    if (idx == 0) {
        return EnemyIntent{
            .label = "紧急审查",
            .primaryValue = 8,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Attack,
            .actionKey = "boss_dario_audit",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "安全协议升级",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = kInvalidActorId,
            .secondaryValue = 6,
            .kind = EnemyIntentKind::Defend,
            .actionKey = "boss_dario_armor",
        };
    }
    return EnemyIntent{
        .label = "全区封禁",
        .primaryValue = 14,
        .isAttack = true,
        .preferredTargetId = targetId,
        .secondaryValue = 0,
        .kind = EnemyIntentKind::HeavyAttack,
        .actionKey = "boss_dario_lockdown",
    };
}

void BossDarioAI::enqueueIntentActions(BattleEngine& engine,
                                       EnemyState& self,
                                       const EnemyIntent& intent) {
    if (intent.secondaryValue > 0) {
        engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, self.id, intent.secondaryValue));
    }
    if (intent.isAttack) {
        enqueueStandardAttack(engine, self, intent);
    }
}

bool BossDarioAI::refreshIntentOnStateChange(const BattleEngine& engine,
                                             const EnemyState& self,
                                             EnemyIntent& intent) {
    if (!phase2Triggered_ && self.isAlive() && self.hp <= self.maxHp / 2) {
        phase2Triggered_ = true;
        phase_ = 2;
        intent = EnemyIntent{
            .label = "终极封号令",
            .primaryValue = 16,
            .isAttack = true,
            .preferredTargetId = resolveLivingPlayerTarget(engine, intent.preferredTargetId),
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Rage,
            .actionKey = "boss_dario_suspend",
        };
        return true;
    }
    return false;
}

} // namespace spire::game
