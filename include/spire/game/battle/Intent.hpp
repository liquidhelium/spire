#pragma once

#include "spire/game/battle/BattleEvent.hpp"

#include <optional>
#include <string>
#include <variant>

namespace spire::game {

struct AttackIntent {
    enum class Style { Normal, Heavy, Rage, Shielded };
    struct Weaken { int stacks; };
    struct Guard { int block; };

    ActorId targetId;
    int damage;
    int hits = 1;
    Style style = Style::Normal;
    std::variant<std::monostate, Weaken, Guard> followUp{};

    [[nodiscard]] EnemyIntentKind kind() const {
        if (std::holds_alternative<Guard>(followUp)) return EnemyIntentKind::AttackDefend;
        switch (style) {
        case Style::Heavy:
        case Style::Shielded: return EnemyIntentKind::HeavyAttack;
        case Style::Rage: return EnemyIntentKind::Rage;
        case Style::Normal: return EnemyIntentKind::Attack;
        }
        return EnemyIntentKind::Attack;
    }
};

struct DefendIntent {
    int block;
    int strength = 0;
    std::optional<int> strengthCap = std::nullopt;
    [[nodiscard]] static constexpr EnemyIntentKind kind() { return EnemyIntentKind::Defend; }
};

struct AllyDefendIntent {
    ActorId targetId;
    int block;
    [[nodiscard]] static constexpr EnemyIntentKind kind() { return EnemyIntentKind::AllyDefend; }
};

struct DebuffIntent {
    ActorId targetId;
    StatusType status;
    int stacks;
    [[nodiscard]] static constexpr EnemyIntentKind kind() { return EnemyIntentKind::Debuff; }
};

struct IdleIntent {
    [[nodiscard]] static constexpr EnemyIntentKind kind() { return EnemyIntentKind::Stun; }
};

struct EnemyIntent {
    std::string label;
    std::variant<IdleIntent, AttackIntent, DefendIntent, AllyDefendIntent, DebuffIntent> payload;
    std::string actionKey{};

    [[nodiscard]] EnemyIntentKind kind() const {
        return std::visit([](const auto& action) { return action.kind(); }, payload);
    }

    [[nodiscard]] ActorId targetId() const {
        if (const auto* attack = std::get_if<AttackIntent>(&payload)) return attack->targetId;
        if (const auto* ally = std::get_if<AllyDefendIntent>(&payload)) return ally->targetId;
        if (const auto* debuff = std::get_if<DebuffIntent>(&payload)) return debuff->targetId;
        return kInvalidActorId;
    }

    [[nodiscard]] int damage() const {
        const auto* attack = std::get_if<AttackIntent>(&payload);
        return attack ? attack->damage : 0;
    }

    [[nodiscard]] int block() const {
        if (const auto* defense = std::get_if<DefendIntent>(&payload)) return defense->block;
        if (const auto* ally = std::get_if<AllyDefendIntent>(&payload)) return ally->block;
        if (const auto* attack = std::get_if<AttackIntent>(&payload)) {
            if (const auto* guard = std::get_if<AttackIntent::Guard>(&attack->followUp)) return guard->block;
        }
        return 0;
    }

    [[nodiscard]] BattleEvent event(BattleEventType type, int round, ActorId sourceId) const;
};

} // namespace spire::game
