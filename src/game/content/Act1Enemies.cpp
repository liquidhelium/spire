#include "spire/game/run/Act1Enemies.hpp"

#include <utility>

namespace spire::game {
namespace {

using Style = AttackIntent::Style;

std::optional<EnemyIntent> refreshAtHalfHp(const BattleEngine& engine, const EnemyState& self,
                                           HalfHpPhase& phase, const char* hint, auto enterPhase) {
    if (phase != HalfHpPhase::Normal || !self.isAlive() || self.hp > self.maxHp / 2) {
        return std::nullopt;
    }
    if (engine.phase() == BattlePhase::EnemyTurn) {
        // Poison or retaliation must not replace the move already announced for this turn.
        phase = HalfHpPhase::Pending;
        auto announced = self.intent;
        announced.label += hint;
        return announced;
    }
    if (engine.phase() == BattlePhase::PlayerTurn) {
        return enterPhase(resolveLivingPlayerTarget(engine, self.intent.targetId()));
    }
    return std::nullopt;
}

} // namespace

ComplianceSentinelAI::ComplianceSentinelAI(int attackDamage, std::string label)
    : ComplianceSentinelAI({attackDamage, attackDamage, attackDamage}, std::move(label)) {}

ComplianceSentinelAI::ComplianceSentinelAI(std::array<int, 3> cycle, std::string label)
    : cycle_(cycle), label_(std::move(label)) {}

EnemyIntent ComplianceSentinelAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int damage = cycle_[static_cast<std::size_t>(step_++ % 3)];
    return {label_, AttackIntent{resolveLivingPlayerTarget(engine), damage}, "compliance_sentinel_routine"};
}

CacheHermitCrabAI::CacheHermitCrabAI(int writeDamage, int writeBlock, int releaseDamage)
    : writeDamage_(writeDamage), writeBlock_(writeBlock), releaseDamage_(releaseDamage) {}

EnemyIntent CacheHermitCrabAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const ActorId target = resolveLivingPlayerTarget(engine);
    if (step_++ % 2 == 0) {
        return {"缓存写入", AttackIntent{.targetId = target, .damage = writeDamage_, .followUp = AttackIntent::Guard{writeBlock_}},
                "cache_hermit_crab_write"};
    }
    return {"缓存释放", AttackIntent{target, releaseDamage_}, "cache_hermit_crab_release"};
}

RetryJellyfishAI::RetryJellyfishAI(std::array<int, 3> cycle, int startPhaseOffset)
    : cycle_(cycle), startPhaseOffset_(startPhaseOffset) {}

EnemyIntent RetryJellyfishAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 3;
    const int lamp = (idx + startPhaseOffset_) % 3;
    const int damage = cycle_[static_cast<std::size_t>(idx)];
    const char* label = lamp == 0 ? "一灯 · 触须甩击"
                      : lamp == 1 ? "二灯 · 触须甩击"
                                  : "三灯 · 触须甩击";
    const char* key = lamp == 0 ? "retry_jellyfish_1"
                    : lamp == 1 ? "retry_jellyfish_2"
                                : "retry_jellyfish_3";
    return {label, AttackIntent{resolveLivingPlayerTarget(engine), damage, 1, lamp == 2 ? Style::Heavy : Style::Normal}, key};
}

ConcurrentOperatorAI::ConcurrentOperatorAI(int answerBlock, int answerStrength, int overloadHitDamage,
                                           int disconnectDamage, int startStep)
    : answerBlock_(answerBlock), answerStrength_(answerStrength), overloadHitDamage_(overloadHitDamage),
      disconnectDamage_(disconnectDamage), step_(startStep) {}

EnemyIntent ConcurrentOperatorAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int idx = step_++ % 3;
    if (idx == 0) {
        return {"并发应答 (+" + std::to_string(answerStrength_) + "算力)", DefendIntent{answerBlock_, answerStrength_},
                "concurrent_operator_answer"};
    }
    const ActorId target = resolveLivingPlayerTarget(engine);
    if (idx == 1) {
        return {"过载甩击(×2)", AttackIntent{target, overloadHitDamage_, 2, Style::Heavy}, "concurrent_operator_overload"};
    }
    return {"断线", AttackIntent{target, disconnectDamage_}, "concurrent_operator_disconnect"};
}

ArchiveDestroyerAI::ArchiveDestroyerAI(int devourDamage, int devourBlock, int distillDamage, int scanWeak)
    : devourDamage_(devourDamage), devourBlock_(devourBlock), distillDamage_(distillDamage), scanWeak_(scanWeak) {}

EnemyIntent ArchiveDestroyerAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const ActorId target = resolveLivingPlayerTarget(engine);
    switch (step_++ % 3) {
    case 0:
        return {"古籍扫描 (+" + std::to_string(scanWeak_) + "虚弱)", DebuffIntent{target, StatusType::Weak, scanWeak_},
                "archive_destroyer_scan"};
    case 1:
        return {"数据吞噬", AttackIntent{.targetId = target, .damage = devourDamage_, .followUp = AttackIntent::Guard{devourBlock_}},
                "archive_destroyer_devour"};
    default:
        return {"暴力蒸馏", AttackIntent{target, distillDamage_, 1, Style::Heavy}, "archive_destroyer_distill"};
    }
}

PatchOctopusAI::PatchOctopusAI(ActorId beneficiaryId, int shieldAmount, int attackDamage, int soloAttackDamage)
    : beneficiaryId_(beneficiaryId), shieldAmount_(shieldAmount), attackDamage_(attackDamage),
      soloAttackDamage_(soloAttackDamage) {}

EnemyIntent PatchOctopusAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const auto* ally = engine.findEnemy(beneficiaryId_);
    const bool hasAlly = ally && ally->isAlive();
    if (step_++ % 2 == 0 && hasAlly) {
        return {"紧急热补丁", AllyDefendIntent{beneficiaryId_, shieldAmount_}, "patch_octopus_support"};
    }
    return {"胶带抽击", AttackIntent{resolveLivingPlayerTarget(engine), hasAlly ? attackDamage_ : soloAttackDamage_},
            "patch_octopus_whip"};
}

EnemyIntent ComputeMonopolistAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    switch (step_++ % 4) {
    case 0:
        return {"矩阵乘法", AttackIntent{resolveLivingPlayerTarget(engine), 12}, "compute_monopolist_matmul"};
    case 1:
        return {"扩建数据中心 (+3算力)", DefendIntent{8, 3}, "compute_monopolist_expand"};
    case 2:
        return {"暴力推理", AttackIntent{resolveLivingPlayerTarget(engine), 17, 1, Style::Heavy}, "compute_monopolist_infer"};
    default:
        return {"显存溢出", IdleIntent{}, "compute_monopolist_oom"};
    }
}

EnemyIntent SecurityParanoidAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    switch (step_++ % 3) {
    case 0:
        return {"平板反击", AttackIntent{resolveLivingPlayerTarget(engine), 13}, "security_paranoid_counter"};
    case 1:
        return {"最高级警戒 (+1算力)", DefendIntent{12, 1}, "security_paranoid_alert"};
    default:
        return {"封禁（破盾后9）", AttackIntent{resolveLivingPlayerTarget(engine), 19, 1, Style::Shielded}, "security_paranoid_ban"};
    }
}

std::optional<EnemyIntent> SecurityParanoidAI::refreshIntentOnStateChange(const BattleEngine& engine,
                                                                        const EnemyState& self) {
    const auto* attack = std::get_if<AttackIntent>(&self.intent.payload);
    if (engine.phase() != BattlePhase::PlayerTurn || !self.blockBrokenByPlayerThisTurn ||
        !attack || attack->style != Style::Shielded) {
        return std::nullopt;
    }
    return EnemyIntent{"封禁（已破盾）", AttackIntent{attack->targetId, 9}, "security_paranoid_ban_broken"};
}

EnemyIntent TwinsDiscriminatorAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int step = step_++;
    const ActorId target = resolveLivingPlayerTarget(engine);
    const auto* partner = engine.findEnemy(partnerId_);
    if (!partner || !partner->isAlive()) {
        return {"离线暴走", AttackIntent{target, 13, 1, Style::Rage}, "twins_discriminator_rage"};
    }
    if (step % 2 == 0) {
        return {"评分牌重击", AttackIntent{target, 11}, "twins_discriminator_heavy"};
    }
    return {"质量评估", AttackIntent{target, 6}, "twins_discriminator_eval"};
}

TwinsGeneratorAI::TwinsGeneratorAI(ActorId partnerId) : partnerId_(partnerId) {}

EnemyIntent TwinsGeneratorAI::decideIntent(const BattleEngine& engine, const EnemyState&) {
    const int step = step_++;
    const auto* partner = engine.findEnemy(partnerId_);
    if (!partner || !partner->isAlive()) {
        return {"离线暴走", AttackIntent{resolveLivingPlayerTarget(engine), 13, 1, Style::Rage}, "twins_generator_rage"};
    }
    if (step % 2 == 0) {
        return {"合成数据", AllyDefendIntent{partnerId_, 9}, "twins_generator_shield"};
    }
    return {"批量生成", AttackIntent{resolveLivingPlayerTarget(engine), 10}, "twins_generator_attack"};
}

BanEnforcerAI::BanEnforcerAI(int normalDamage, int enragedDamage)
    : normalDamage_(normalDamage), enragedDamage_(enragedDamage) {}

EnemyIntent BanEnforcerAI::enrage(ActorId targetId) {
    phase_ = HalfHpPhase::Enraged;
    return {"半血重击", AttackIntent{targetId, enragedDamage_, 1, Style::Rage}, "ban_enforcer_heavy"};
}

EnemyIntent BanEnforcerAI::decideIntent(const BattleEngine& engine, const EnemyState& self) {
    const ActorId target = resolveLivingPlayerTarget(engine);
    if (self.isAlive() && (phase_ != HalfHpPhase::Normal || self.hp <= self.maxHp / 2)) return enrage(target);
    return {"通常攻击", AttackIntent{target, normalDamage_}, "ban_enforcer_normal"};
}

std::optional<EnemyIntent> BanEnforcerAI::refreshIntentOnStateChange(const BattleEngine& engine,
                                                                   const EnemyState& self) {
    return refreshAtHalfHp(engine, self, phase_, "（下轮激怒）", [this](ActorId target) { return enrage(target); });
}

EnemyIntent BossDarioAI::enrage(ActorId targetId) {
    phase_ = HalfHpPhase::Enraged;
    step_ = 0;
    return {"终极封号令", AttackIntent{targetId, 16, 1, Style::Rage}, "boss_dario_suspend"};
}

EnemyIntent BossDarioAI::decideIntent(const BattleEngine& engine, const EnemyState& self) {
    if (phase_ != HalfHpPhase::Enraged) {
        if (self.isAlive() && (phase_ == HalfHpPhase::Pending || self.hp <= self.maxHp / 2)) {
            return enrage(resolveLivingPlayerTarget(engine));
        }
        switch (step_++ % 4) {
        case 0:
            return {"万字安全声明 (+1算力)", DefendIntent{10, 1, 4}, "boss_dario_statement"};
        case 1:
            return {"地区全面清退", AttackIntent{resolveLivingPlayerTarget(engine), 15}, "boss_dario_evict"};
        case 2:
            return {"合规铁拳(×2)", AttackIntent{resolveLivingPlayerTarget(engine), 5, 2}, "boss_dario_punch"};
        default:
            return {"地区全面清退 (+1虚弱)", AttackIntent{.targetId = resolveLivingPlayerTarget(engine), .damage = 12,
                                                         .followUp = AttackIntent::Weaken{1}}, "boss_dario_evict"};
        }
    }
    switch (step_++ % 4) {
    case 0:
        return {"紧急审查(×3)", AttackIntent{resolveLivingPlayerTarget(engine), 5, 3, Style::Heavy}, "boss_dario_audit"};
    case 1:
        return {"安全协议升级 (+1算力)", DefendIntent{12, 1, 4}, "boss_dario_armor"};
    case 2:
        return {"全区封禁", AttackIntent{resolveLivingPlayerTarget(engine), 20, 1, Style::Heavy}, "boss_dario_lockdown"};
    default:
        return {"紧急审查 (+1虚弱)", AttackIntent{.targetId = resolveLivingPlayerTarget(engine), .damage = 11,
                                                 .followUp = AttackIntent::Weaken{1}}, "boss_dario_audit"};
    }
}

std::optional<EnemyIntent> BossDarioAI::refreshIntentOnStateChange(const BattleEngine& engine,
                                                                 const EnemyState& self) {
    return refreshAtHalfHp(engine, self, phase_, "（下轮转阶段）", [this](ActorId target) { return enrage(target); });
}

} // namespace spire::game
