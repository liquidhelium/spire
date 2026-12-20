#pragma once

#include "spire/session/GameSession.hpp"

#include <algorithm>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace spire::battleui {

enum class Pose { Idle, Attack, Guard, Skill, Hurt, Defeat };

struct Cue {
    game::ActorId id;
    Pose pose;
    float delay;
};

constexpr float poseDuration(Pose pose) {
    if (pose == Pose::Hurt) return .25f;
    if (pose == Pose::Defeat) return .32f;
    return .34f;
}

// Event indices are absolute for both full snapshots and incremental updates.
// Strike reactions start on contact. Different targets can react simultaneously.
inline std::vector<Cue> motionPlan(const session::GameSnapshot& before, const session::GameSnapshot& after) {
    using namespace game;
    std::vector<Cue> cues;
    std::unordered_map<ActorId, float> freeAt;
    std::unordered_set<ActorId> defeated;
    std::unordered_map<ActorId, unsigned> hits;
    float nextAction = 0, contact = 0;
    auto schedule = [&](ActorId id, Pose pose, float time) {
        if (id == kInvalidActorId || defeated.contains(id)) return;
        const float start = std::max(freeAt[id], time);
        cues.push_back({id, pose, start});
        freeAt[id] = start + poseDuration(pose);
        if (pose == Pose::Defeat) defeated.insert(id);
    };

    if (before.battleId != after.battleId || after.eventBegin > before.eventEnd ||
        after.eventEnd <= before.eventEnd || after.eventEnd - after.eventBegin != after.events.size()) return cues;
    for (std::size_t i = static_cast<std::size_t>(before.eventEnd - after.eventBegin); i < after.events.size(); ++i) {
        const auto& e = after.events[i];
        if (e.type == BattleEventType::CardPlayed || e.type == BattleEventType::EnemyActed) {
            const bool enemy = e.type == BattleEventType::EnemyActed;
            Pose pose = Pose::Attack;
            if (!enemy) {
                const auto card = std::find_if(before.hand.begin(), before.hand.end(),
                    [&](const auto& c) { return c.uid == e.cardUid && c.ownerId == e.sourceId; });
                if (card == before.hand.end()) continue;
                if (card->definitionId == "firewall" || card->definitionId == "firewall+") pose = Pose::Guard;
                else if (card->type != CardType::Attack) pose = Pose::Skill;
            } else if (!e.flag) continue;
            if (defeated.contains(e.sourceId)) continue;
            const float start = std::max(nextAction, freeAt[e.sourceId]);
            schedule(e.sourceId, pose, start);
            nextAction = start + (enemy ? .36f : poseDuration(pose));
            contact = start + .15f;
            hits.clear();
        } else if (e.type == BattleEventType::DamageDealt) {
            const bool hurt = e.tertiaryValue > 0;
            if (!hurt && (e.secondaryValue <= 0 || std::none_of(before.battlePlayers.begin(),
                before.battlePlayers.end(), [&](const auto& p) { return p.id == e.targetId; }))) continue;
            // Cap repeated reactions for large X-cost cards without delaying the next turn indefinitely.
            if (++hits[e.targetId] <= 3) schedule(e.targetId, hurt ? Pose::Hurt : Pose::Guard, contact);
        } else if (e.type == BattleEventType::ActorDied) {
            if (defeated.contains(e.targetId)) continue;
            contact = std::max(contact, freeAt[e.targetId]);
            schedule(e.targetId, Pose::Defeat, contact);
        }
    }
    return cues;
}

} // namespace spire::battleui
