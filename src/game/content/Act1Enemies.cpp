#include "spire/game/run/Act1Enemies.hpp"

#include "spire/game/battle/Action.hpp"

#include <algorithm>
#include <utility>
#include <vector>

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

void enqueueStandardAttack(BattleEngine& engine, const EnemyState& self, const EnemyIntent& intent,
                           int hits = 1, int weak = 0) {
    const ActorId targetId = resolveLivingPlayerTarget(engine, intent.preferredTargetId);
    if (targetId == kInvalidActorId) {
        return;
    }
    if (intent.primaryValue > 0) {
        engine.enqueueBottom(std::make_unique<DamageAction>(
            self.id, std::vector<ActorId>{targetId}, intent.primaryValue, DamageKind::Attack, 1, hits, DamagePattern::Fixed));
    }
    if (weak > 0) {
        engine.enqueueBottom(std::make_unique<ApplyStatusAction>(self.id, targetId, StatusType::Weak, weak));
    }
}

void enqueueDefense(BattleEngine& engine, const EnemyState& self, int block, int strength) {
    if (block > 0) {
        engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, self.id, block));
    }
    if (strength > 0) {
        engine.enqueueBottom(std::make_unique<ApplyStatusAction>(self.id, self.id, StatusType::Strength, strength));
    }
}

bool markPending(EnemyIntent& intent, bool& pending, const char* suffix) {
    pending = true;
    if (intent.label.find(suffix) != std::string::npos) {
        return false;
    }
    intent.label += suffix;
    return true;
}

} // namespace

ComplianceSentinelAI::ComplianceSentinelAI(int attackDamage, std::string label)
    : ComplianceSentinelAI({attackDamage, attackDamage, attackDamage}, std::move(label)) {}

ComplianceSentinelAI::ComplianceSentinelAI(std::array<int, 3> cycle, std::string label)
    : cycle_(cycle), label_(std::move(label)) {}

EnemyIntent ComplianceSentinelAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    return EnemyIntent{
        .label = label_,
        .primaryValue = cycle_[static_cast<std::size_t>(step_++ % 3)],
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

CacheHermitCrabAI::CacheHermitCrabAI(int writeDamage, int writeBlock, int releaseDamage)
    : writeDamage_(writeDamage),
      writeBlock_(writeBlock),
      releaseDamage_(releaseDamage) {}

EnemyIntent CacheHermitCrabAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int step = step_++;
    const ActorId targetId = firstLivingPlayerId(engine);
    if (step % 2 == 0) {
        return EnemyIntent{
            .label = "缓存写入",
            .primaryValue = writeDamage_,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = writeBlock_,
            .kind = EnemyIntentKind::AttackDefend,
            .actionKey = "cache_hermit_crab_write",
        };
    }
    return EnemyIntent{
        .label = "缓存释放",
        .primaryValue = releaseDamage_,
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

ConcurrentOperatorAI::ConcurrentOperatorAI(int answerBlock, int answerStrength, int overloadHitDamage, int disconnectDamage, int startStep)
    : answerBlock_(answerBlock),
      answerStrength_(answerStrength),
      overloadHitDamage_(overloadHitDamage),
      disconnectDamage_(disconnectDamage),
      step_(startStep) {}

EnemyIntent ConcurrentOperatorAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 3;
    const ActorId targetId = firstLivingPlayerId(engine);
    if (idx == 0) {
        return EnemyIntent{
            .label = "并发应答 (+" + std::to_string(answerStrength_) + "算力)",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = kInvalidActorId,
            .secondaryValue = answerBlock_,
            .kind = EnemyIntentKind::Defend,
            .actionKey = "concurrent_operator_answer",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "过载甩击(×2)",
            .primaryValue = overloadHitDamage_,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::HeavyAttack,
            .actionKey = "concurrent_operator_overload",
        };
    }
    return EnemyIntent{
        .label = "断线",
        .primaryValue = disconnectDamage_,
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
    if (intent.kind == EnemyIntentKind::Defend) {
        enqueueDefense(engine, self, intent.secondaryValue, answerStrength_);
    } else if (intent.isAttack) {
        enqueueStandardAttack(engine, self, intent, intent.actionKey == "concurrent_operator_overload" ? 2 : 1);
    }
}

ArchiveDestroyerAI::ArchiveDestroyerAI(int devourDamage, int devourBlock, int distillDamage, int scanWeak)
    : devourDamage_(devourDamage),
      devourBlock_(devourBlock),
      distillDamage_(distillDamage),
      scanWeak_(scanWeak) {}

EnemyIntent ArchiveDestroyerAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 3;
    const ActorId targetId = firstLivingPlayerId(engine);
    if (idx == 0) {
        return EnemyIntent{
            .label = "古籍扫描 (+" + std::to_string(scanWeak_) + "虚弱)",
            .primaryValue = scanWeak_,
            .isAttack = false,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Debuff,
            .actionKey = "archive_destroyer_scan",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "数据吞噬",
            .primaryValue = devourDamage_,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = devourBlock_,
            .kind = EnemyIntentKind::AttackDefend,
            .actionKey = "archive_destroyer_devour",
        };
    }
    return EnemyIntent{
        .label = "暴力蒸馏",
        .primaryValue = distillDamage_,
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
    if (intent.kind == EnemyIntentKind::Debuff) {
        const ActorId targetId = resolveLivingPlayerTarget(engine, intent.preferredTargetId);
        if (targetId != kInvalidActorId && intent.primaryValue > 0) {
            engine.enqueueBottom(std::make_unique<ApplyStatusAction>(self.id, targetId, StatusType::Weak, intent.primaryValue));
        }
        return;
    }
    enqueueStandardAttack(engine, self, intent);
    enqueueDefense(engine, self, intent.secondaryValue, 0);
}

PatchOctopusAI::PatchOctopusAI(ActorId beneficiaryId, int shieldAmount, int attackDamage, int soloAttackDamage)
    : beneficiaryId_(beneficiaryId), shieldAmount_(shieldAmount), attackDamage_(attackDamage),
      soloAttackDamage_(soloAttackDamage) {}

EnemyIntent PatchOctopusAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int step = step_++;
    const auto* ally = engine.findEnemy(beneficiaryId_);
    const bool hasAlly = ally && ally->isAlive();
    if (hasAlly && step % 2 == 0) {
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
        .primaryValue = hasAlly ? attackDamage_ : soloAttackDamage_,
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
            .primaryValue = 12,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Attack,
            .actionKey = "compute_monopolist_matmul",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "扩建数据中心 (+3算力)",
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
            .primaryValue = 17,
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
    if (intent.kind == EnemyIntentKind::Defend) {
        enqueueDefense(engine, self, intent.secondaryValue, 3);
    } else if (intent.isAttack) {
        enqueueStandardAttack(engine, self, intent);
    }
}

EnemyIntent SecurityParanoidAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 3;
    const ActorId targetId = firstLivingPlayerId(engine);
    if (idx == 0) {
        return EnemyIntent{
            .label = "平板反击",
            .primaryValue = 13,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Attack,
            .actionKey = "security_paranoid_counter",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "最高级警戒 (+1算力)",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = kInvalidActorId,
            .secondaryValue = 12,
            .kind = EnemyIntentKind::Defend,
            .actionKey = "security_paranoid_alert",
        };
    }
    return EnemyIntent{
        .label = "封禁（破盾后9）",
        .primaryValue = 19,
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
    if (intent.kind == EnemyIntentKind::Defend) {
        enqueueDefense(engine, self, intent.secondaryValue, 1);
    } else if (intent.isAttack) {
        enqueueStandardAttack(engine, self, intent);
    }
}

bool SecurityParanoidAI::refreshIntentOnStateChange(const BattleEngine& engine,
                                                    const EnemyState& self,
                                                    EnemyIntent& intent) {
    if (engine.phase() == BattlePhase::PlayerTurn && self.blockBrokenByPlayerThisTurn &&
        intent.actionKey == "security_paranoid_ban") {
        intent.label = "封禁（已破盾）";
        intent.primaryValue = 9;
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
            .primaryValue = 13,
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
            .primaryValue = 11,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::Attack,
            .actionKey = "twins_discriminator_heavy",
        };
    }
    return EnemyIntent{
        .label = "质量评估",
        .primaryValue = 6,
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
            .primaryValue = 13,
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
            .secondaryValue = 9,
            .kind = EnemyIntentKind::AllyDefend,
            .actionKey = "twins_generator_shield",
        };
    }
    return EnemyIntent{
        .label = "批量生成",
        .primaryValue = 10,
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
    if (self.isAlive() && (enraged_ || enragedNextTurn_ || self.hp <= self.maxHp / 2)) {
        enragedNextTurn_ = false;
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
    if (enraged_ || !self.isAlive() || self.hp > self.maxHp / 2) {
        return false;
    }
    if (engine.phase() == BattlePhase::EnemyTurn) {
        return markPending(intent, enragedNextTurn_, "（下轮激怒）");
    }
    if (engine.phase() != BattlePhase::PlayerTurn) {
        return false;
    }
    const ActorId targetId = resolveLivingPlayerTarget(engine, intent.preferredTargetId);
    intent = decideIntent(engine, self);
    intent.preferredTargetId = targetId;
    return true;
}

EnemyIntent BossDarioAI::decideIntent(const BattleEngine& engine, const EnemyState& self) {
    const ActorId targetId = firstLivingPlayerId(engine);
    if (!phase2Triggered_ && self.isAlive() && (pendingPhase2_ || self.hp <= self.maxHp / 2)) {
        pendingPhase2_ = false;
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
        const int idx = p1Step_++ % 4;
        if (idx == 0) {
            return EnemyIntent{
                .label = "万字安全声明 (+1算力)",
                .primaryValue = 0,
                .isAttack = false,
                .preferredTargetId = kInvalidActorId,
                .secondaryValue = 10,
                .kind = EnemyIntentKind::Defend,
                .actionKey = "boss_dario_statement",
            };
        }
        if (idx == 1) {
            return EnemyIntent{
                .label = "地区全面清退",
                .primaryValue = 15,
                .isAttack = true,
                .preferredTargetId = targetId,
                .secondaryValue = 0,
                .kind = EnemyIntentKind::Attack,
                .actionKey = "boss_dario_evict",
            };
        }
        if (idx == 2) {
            return EnemyIntent{
                .label = "合规铁拳(×2)",
                .primaryValue = 5,
                .isAttack = true,
                .preferredTargetId = targetId,
                .secondaryValue = 0,
                .kind = EnemyIntentKind::Attack,
                .actionKey = "boss_dario_punch",
            };
        }
        return EnemyIntent{
            .label = "地区全面清退 (+1虚弱)",
            .primaryValue = 12,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 1,
            .kind = EnemyIntentKind::Attack,
            .actionKey = "boss_dario_evict",
        };
    }

    const int idx = p2Step_++ % 4;
    if (idx == 0) {
        return EnemyIntent{
            .label = "紧急审查(×3)",
            .primaryValue = 5,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::HeavyAttack,
            .actionKey = "boss_dario_audit",
        };
    }
    if (idx == 1) {
        return EnemyIntent{
            .label = "安全协议升级 (+1算力)",
            .primaryValue = 0,
            .isAttack = false,
            .preferredTargetId = kInvalidActorId,
            .secondaryValue = 12,
            .kind = EnemyIntentKind::Defend,
            .actionKey = "boss_dario_armor",
        };
    }
    if (idx == 2) {
        return EnemyIntent{
            .label = "全区封禁",
            .primaryValue = 20,
            .isAttack = true,
            .preferredTargetId = targetId,
            .secondaryValue = 0,
            .kind = EnemyIntentKind::HeavyAttack,
            .actionKey = "boss_dario_lockdown",
        };
    }
    return EnemyIntent{
        .label = "紧急审查 (+1虚弱)",
        .primaryValue = 11,
        .isAttack = true,
        .preferredTargetId = targetId,
        .secondaryValue = 1,
        .kind = EnemyIntentKind::Attack,
        .actionKey = "boss_dario_audit",
    };
}

void BossDarioAI::enqueueIntentActions(BattleEngine& engine,
                                       EnemyState& self,
                                       const EnemyIntent& intent) {
    if (intent.kind == EnemyIntentKind::Defend) {
        const int curStr = self.statusStacks(StatusType::Strength);
        const int gain = curStr < 4 ? std::min(1, 4 - curStr) : 0;
        enqueueDefense(engine, self, intent.secondaryValue, gain);
        return;
    }

    int hits = 1;
    if (intent.actionKey == "boss_dario_punch") {
        hits = 2;
    } else if (intent.actionKey == "boss_dario_audit" && intent.kind == EnemyIntentKind::HeavyAttack) {
        hits = 3;
    }
    // 攻击意图的副值表示虚弱层数，防御意图的副值表示护盾。
    enqueueStandardAttack(engine, self, intent, hits, intent.secondaryValue);
}

bool BossDarioAI::refreshIntentOnStateChange(const BattleEngine& engine,
                                             const EnemyState& self,
                                             EnemyIntent& intent) {
    if (phase2Triggered_ || !self.isAlive() || self.hp > self.maxHp / 2) {
        return false;
    }
    if (engine.phase() == BattlePhase::EnemyTurn) {
        return markPending(intent, pendingPhase2_, "（下轮转阶段）");
    }
    if (engine.phase() != BattlePhase::PlayerTurn) {
        return false;
    }
    const ActorId targetId = resolveLivingPlayerTarget(engine, intent.preferredTargetId);
    intent = decideIntent(engine, self);
    intent.preferredTargetId = targetId;
    return true;
}

} // namespace spire::game
