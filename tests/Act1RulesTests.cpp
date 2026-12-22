#include "spire/game/battle/Action.hpp"
#include "spire/game/run/Act1Enemies.hpp"
#include "spire/game/run/Adventure.hpp"
#include "spire/net/Protocol.hpp"
#include "spire/net/RemoteGameSession.hpp"
#include "spire/session/LocalGameSession.hpp"

#include <algorithm>
#include <array>
#include <set>
#include <utility>
#include <iostream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace {

using namespace spire;

void requireAct1(bool cond, const char* msg) {
    if (!cond) {
        throw std::runtime_error(std::string("Act1 check failed: ") + msg);
    }
}

session::GameSnapshot submitChecked(session::LocalGameSession& sess,
                                    session::Request req,
                                    bool expectAccepted = true) {
    const auto ctx = sess.nextContext(1);
    sess.submit(ctx, std::move(req));
    const auto updates = sess.drainUpdates();
    requireAct1(updates.size() == 1, "expected 1 session update");
    requireAct1(updates.front().accepted == expectAccepted,
                expectAccepted ? "expected command accepted" : "expected command rejected");
    return updates.front().snapshot;
}

void autoWinSessionBattle(session::LocalGameSession& sess) {
    for (int turn = 0; turn < 60; ++turn) {
        auto snap = sess.snapshot();
        if (snap.phase != game::RunPhase::InBattle || snap.battlePhase != game::BattlePhase::PlayerTurn) {
            break;
        }
        while (true) {
            snap = sess.snapshot();
            if (snap.battlePhase != game::BattlePhase::PlayerTurn) break;
            if (snap.selection && !snap.selection->candidates.empty()) {
                submitChecked(sess, session::SelectCard{snap.selection->candidates.front().uid});
                continue;
            }
            const auto targetIt = std::find_if(snap.enemies.begin(), snap.enemies.end(),
                                               [](const auto& e) { return e.alive(); });
            if (targetIt == snap.enemies.end()) break;
            bool played = false;
            for (const auto& card : snap.hand) {
                if (!card.affordable) continue;
                std::optional<game::ActorId> tgt;
                if (game::requiresExplicitTarget(card.target)) tgt = targetIt->id;
                const auto ctx = sess.nextContext(1);
                sess.submit(ctx, session::PlayCard{card.uid, tgt});
                const auto u = sess.drainUpdates();
                if (!u.empty() && u.front().accepted) {
                    played = true;
                    break;
                }
            }
            if (!played) break;
        }
        snap = sess.snapshot();
        if (snap.battlePhase == game::BattlePhase::PlayerTurn) {
            submitChecked(sess, session::EndTurn{});
        }
    }
    requireAct1(sess.snapshot().battlePhase == game::BattlePhase::Victory, "expected battle victory");
}

void testAct1MapTopologyAndRoutes() {
    const auto nodes = game::buildAct1Map();
    requireAct1(nodes.size() == 21, "21 nodes");
    std::unordered_map<int, const game::MapNode*> byId;
    for (const auto& n : nodes) {
        requireAct1(n.id >= 0 && n.id <= 20 && byId.emplace(n.id, &n).second, "unique ids 0..20");
        requireAct1(n.layer >= 1 && n.layer <= 11 && n.row == n.layer - 1, "layer and row");
        requireAct1(n.nextNodes.empty() == (n.id == 20), "only boss is terminal");
    }
    for (const auto& n : nodes) {
        for (int next : n.nextNodes) requireAct1(byId.at(next)->layer == n.layer + 1, "edge skips layer");
    }
    const auto routes = game::enumerateAct1Routes();
    requireAct1(routes.size() == 96 && std::set<std::vector<int>>(routes.begin(), routes.end()).size() == 96,
                "96 distinct routes");
    std::unordered_set<int> visited;
    std::array<int, 3> distribution{};
    for (const auto& route : routes) {
        requireAct1(route.size() == 11 && route.front() == 0 && route.back() == 20, "route endpoints");
        std::size_t elites = 0;
        for (std::size_t i = 0; i < route.size(); ++i) {
            const auto& n = *byId.at(route[i]);
            visited.insert(n.id);
            requireAct1(n.layer == static_cast<int>(i) + 1, "one node per layer");
            if (i > 0) {
                const auto& edges = byId.at(route[i - 1])->nextNodes;
                requireAct1(std::find(edges.begin(), edges.end(), n.id) != edges.end(), "invalid route edge");
            }
            using K = game::MapNodeKind;
            if (n.layer == 4 || n.layer == 10) requireAct1(n.kind == K::Campfire, "campfire layer");
            else if (n.layer == 7) requireAct1(n.kind == K::SupplyVault, "vault layer");
            else if (n.layer == 11) requireAct1(n.kind == K::Boss, "boss layer");
            else {
                requireAct1(n.kind == K::Combat || n.kind == K::Elite, "seven pre-boss battles");
                if (n.kind == K::Elite) ++elites;
            }
        }
        ++distribution.at(elites);
    }
    requireAct1(visited.size() == nodes.size() && distribution == std::array{16, 48, 32}, "reachability and elite counts");
}

game::BattleEngine makeDummyBattle(const game::CardRegistry& reg, game::EncounterKind enc, int playerHp = 500) {
    game::BattleEngine engine(reg, 12345ULL);
    engine.addPlayer(game::PlayerSetup{
        .name = "测试大肥鱼",
        .maxHp = playerHp,
        .maxEnergy = 10,
        .drawPerTurn = 5,
        .starterDeckIds = std::vector<std::string>(5, "token_strike"),
    });
    game::AdventureRun::populateEncounter(engine, enc);
    requireAct1(engine.startBattle().ok, "battle failed to start");
    return engine;
}

using Encounter = game::EncounterKind;
using Status = game::StatusType;
using Event = game::BattleEventType;

game::CommandResult endRound(game::BattleEngine& b, int damage) {
    const int before = b.players().front().hp;
    auto result = b.submitEndTurn({1});
    requireAct1(result.ok && before - b.players().front().hp == damage, "unexpected enemy round damage");
    return result;
}

void strike(game::BattleEngine& b, std::size_t index = 0) {
    const auto& hand = b.players().front().deck.hand();
    requireAct1(!hand.empty() && b.submitPlayCard({1, hand.front().uid, b.enemies().at(index).id}).ok, "play strike");
}

void testAct1NormalEnemyCycles() {
    const auto reg = game::CardRegistry::createOfficialRegistry();
    const auto cycle = [&](Encounter enc, int hp, std::array<int, 3> hits) {
        auto b = makeDummyBattle(reg, enc);
        const auto& e = b.enemies().front();
        requireAct1(b.enemies().size() == 1 && e.maxHp == hp, "solo HP");
        for (int hit : hits) {
            requireAct1(e.intent.isAttack && e.intent.primaryValue == hit, "solo attack intent");
            endRound(b, hit);
        }
        requireAct1(e.intent.primaryValue == hits.front(), "solo cycle repeats");
    };
    cycle(Encounter::ComplianceSentinelSolo, 42, {10, 9, 12});
    cycle(Encounter::RetryJellyfishSolo, 41, {6, 10, 16});
    {
        auto b = makeDummyBattle(reg, Encounter::CacheHermitCrabSolo);
        const auto& e = b.enemies()[0];
        requireAct1(e.maxHp == 44 && e.intent.primaryValue == 7 && e.intent.secondaryValue == 7, "crab opening");
        endRound(b, 7);
        requireAct1(e.block == 7 && e.intent.primaryValue == 13, "crab release");
        endRound(b, 13);
        requireAct1(e.block == 0 && e.intent.primaryValue == 7 && e.intent.secondaryValue == 7, "crab repeats");
    }
    {
        auto b = makeDummyBattle(reg, Encounter::ConcurrentOperatorSolo);
        const auto& e = b.enemies()[0];
        requireAct1(e.maxHp == 48 && !e.intent.isAttack && e.intent.secondaryValue == 6, "operator opening");
        endRound(b, 0);
        requireAct1(e.block == 6 && e.statusStacks(Status::Strength) == 2 && e.intent.primaryValue == 6, "operator overload");
        endRound(b, 16);
        requireAct1(e.intent.primaryValue == 9, "disconnect");
        endRound(b, 11);
        requireAct1(e.intent.secondaryValue == 6, "operator repeats");
    }
    {
        auto b = makeDummyBattle(reg, Encounter::ArchiveDestroyerSolo);
        const auto& e = b.enemies()[0];
        requireAct1(e.maxHp == 46 && !e.intent.isAttack && e.intent.primaryValue == 1, "archive scan");
        endRound(b, 0);
        requireAct1(b.players()[0].statusStacks(Status::Weak) == 1 && e.intent.primaryValue == 9 &&
                    e.intent.secondaryValue == 6, "archive devour");
        endRound(b, 9);
        requireAct1(e.block == 6 && e.intent.primaryValue == 17, "archive distill");
        endRound(b, 17);
        requireAct1(e.intent.kind == game::EnemyIntentKind::Debuff, "archive repeats");
    }
    {
        auto ds = makeDummyBattle(reg, Encounter::DoubleSentinelDuo);
        requireAct1(ds.enemies().size() == 2 && ds.enemies()[0].maxHp == 20 && ds.enemies()[1].maxHp == 20, "double sentinel HP");
        endRound(ds, 8);
        auto b = makeDummyBattle(reg, Encounter::PatrolSquadDuo);
        const auto& pair = b.enemies();
        requireAct1(pair.size() == 2 && pair[0].maxHp == 36 && pair[1].maxHp == 22, "patrol HP");
        for (int hit : {6, 11}) {
            requireAct1(pair[0].intent.primaryValue == hit && pair[1].intent.primaryValue == 5, "patrol intents");
            endRound(b, hit + 5);
            requireAct1(pair[0].block == (hit == 6 ? 6 : 0), "patrol block");
        }
    }
    {
        auto b = makeDummyBattle(reg, Encounter::RetryPoolDuo);
        const auto& pair = b.enemies();
        requireAct1(pair.size() == 2 && pair[0].maxHp == 34 && pair[1].maxHp == 32, "retry pool HP");
        for (const auto& [a, c] : std::array{std::pair{4, 8}, std::pair{7, 10}, std::pair{10, 5}}) {
            requireAct1(pair[0].intent.primaryValue == a && pair[1].intent.primaryValue == c, "retry pool attacks");
            endRound(b, a + c);
        }
    }
    {
        auto b = makeDummyBattle(reg, Encounter::BanEnforcerSolo);
        const auto& guard = b.enemies()[0];
        requireAct1(guard.maxHp == 64 && guard.intent.primaryValue == 10, "solo guard");
        endRound(b, 10);
        b.findEnemy(guard.id)->hp = 38;
        strike(b);
        requireAct1(guard.hp == 32 && guard.intent.primaryValue == 17, "guard half HP");
        endRound(b, 17);
    }
    {
        auto b = makeDummyBattle(reg, Encounter::BanGuardDuo);
        const auto& guard = b.enemies().at(0);
        const auto& support = b.enemies().at(1);
        requireAct1(guard.maxHp == 44 && support.maxHp == 26 && guard.intent.primaryValue == 9 &&
                    support.intent.preferredTargetId == guard.id && support.intent.secondaryValue == 8, "guard duo opening");
        std::vector<game::ActorId> order;
        for (const auto& ev : endRound(b, 9).events) if (ev.type == Event::EnemyActed) order.push_back(ev.sourceId);
        requireAct1(order == std::vector{guard.id, support.id} && guard.block == 8 && support.intent.primaryValue == 7,
                    "guard acts before octopus");
        endRound(b, 16);
        b.findEnemy(guard.id)->hp = 28;
        strike(b);
        requireAct1(guard.hp == 22 && guard.intent.primaryValue == 15, "duo half HP");
        for (int i = 0; i < 4; ++i) strike(b);
        endRound(b, 0);
        requireAct1(!guard.isAlive() && support.intent.primaryValue == 8, "lone octopus");
        endRound(b, 8);
    }
    {
        auto b = makeDummyBattle(reg, Encounter::DestroyerOperatorDuo);
        const auto& archive = b.enemies().at(0);
        const auto& op = b.enemies().at(1);
        requireAct1(archive.maxHp == 37 && op.maxHp == 34 && op.intent.primaryValue == 8, "offset operator");
        endRound(b, 8);
        requireAct1(b.players()[0].statusStacks(Status::Weak) == 1 && archive.intent.primaryValue == 7 &&
                    op.intent.secondaryValue == 5, "duo scan and answer");
        endRound(b, 7);
        requireAct1(archive.block == 5 && archive.intent.primaryValue == 11 && op.block == 5 &&
                    op.statusStacks(Status::Strength) == 1 && op.intent.primaryValue == 3, "duo overload");
        endRound(b, 19);
        requireAct1(op.intent.primaryValue == 8, "offset repeats");
    }
}

void testAct1SupporterWhiffAndTwins() {
    const auto reg = game::CardRegistry::createOfficialRegistry();
    for (bool twins : {false, true}) {
        const auto enc = twins ? Encounter::TwinsTrainersElite : Encounter::HotPatchDuo;
        auto b = makeDummyBattle(reg, enc);
        const auto& a = b.enemies().at(0);
        const auto& s = b.enemies().at(1);
        const int shield = twins ? 9 : 7;
        requireAct1(a.maxHp == (twins ? 50 : 34) && s.maxHp == (twins ? 46 : 22), "support pair HP");
        requireAct1(a.intent.primaryValue == (twins ? 11 : 6) && s.intent.kind == game::EnemyIntentKind::AllyDefend &&
                    s.intent.secondaryValue == shield && s.intent.preferredTargetId == a.id, "support intent");
        endRound(b, twins ? 11 : 6);
        requireAct1(a.block == shield && a.intent.primaryValue == (twins ? 6 : 9) &&
                    s.intent.primaryValue == (twins ? 10 : 6), "pair attacks");
        endRound(b, twins ? 16 : 15);
        requireAct1(a.intent.primaryValue == (twins ? 11 : 13), "pair third turn");
        for (std::size_t dead = 0; dead < (twins ? 2u : 1u); ++dead) {
            auto fight = makeDummyBattle(reg, enc);
            const auto& survivor = fight.enemies()[1 - dead];
            fight.findEnemy(fight.enemies()[dead].id)->hp = 6;
            strike(fight, dead);
            requireAct1(!fight.enemies()[dead].isAlive(), "partner killed");
            endRound(fight, dead == 0 ? 0 : 11);
            const int solo = twins ? 13 : 7;
            requireAct1(survivor.intent.primaryValue == solo && (!twins || survivor.intent.kind == game::EnemyIntentKind::Rage),
                        "solo attack begins next round");
            endRound(fight, solo);
            requireAct1(survivor.intent.primaryValue == solo, "solo attack persists");
        }
    }
}

void testAct1ElitesAndBossThresholds() {
    const auto reg = game::CardRegistry::createOfficialRegistry();
    {
        auto b = makeDummyBattle(reg, Encounter::ComputeMonopolistElite);
        const auto& e = b.enemies()[0];
        requireAct1(e.maxHp == 90 && e.intent.primaryValue == 12, "monopolist opening");
        endRound(b, 12);
        requireAct1(e.intent.secondaryValue == 8 && !e.intent.isAttack, "expand");
        endRound(b, 0);
        requireAct1(e.block == 8 && e.statusStacks(Status::Strength) == 3 && e.intent.primaryValue == 17, "inference");
        endRound(b, 20);
        requireAct1(e.intent.kind == game::EnemyIntentKind::Stun && e.intent.actionKey == "compute_monopolist_oom", "oom");
        endRound(b, 0);
        requireAct1(e.intent.primaryValue == 12, "monopolist repeats");
    }
    for (bool breakShield : {false, true}) {
        auto b = makeDummyBattle(reg, Encounter::SecurityParanoidElite);
        const auto& e = b.enemies()[0];
        requireAct1(e.maxHp == 86 && e.intent.primaryValue == 13, "paranoid opening");
        endRound(b, 13);
        requireAct1(e.intent.secondaryValue == 12, "alert");
        endRound(b, 0);
        requireAct1(e.block == 12 && e.statusStacks(Status::Strength) == 1 && e.intent.primaryValue == 19, "ban");
        if (breakShield) {
            strike(b);
            requireAct1(e.block == 6 && e.intent.primaryValue == 19, "partial shield");
            strike(b);
            requireAct1(e.block == 0 && e.intent.primaryValue == 9, "player broke shield");
        }
        endRound(b, breakShield ? 10 : 20);
        requireAct1(e.intent.primaryValue == 13, "paranoid repeats");
    }
    // 两个阶段分别从零算力开始，连续六次结算增益，覆盖到顶后的重复施放。
    for (bool phaseTwo : {false, true}) {
        auto b = makeDummyBattle(reg, Encounter::BossDario, 1000);
        auto& e = *b.findEnemy(b.enemies()[0].id);
        requireAct1(e.maxHp == 210 && e.phase == 1, "Dario opening");
        if (phaseTwo) {
            e.hp = 111;
            strike(b);
            requireAct1(e.hp == 105 && e.phase == 2 && e.intent.label == "终极封号令" && e.intent.primaryValue == 16,
                        "Dario transition");
            strike(b);
            requireAct1(e.intent.actionKey == "boss_dario_suspend", "transition persists");
            endRound(b, 16);
            requireAct1(e.block == 0 && e.statusStacks(Status::Strength) == 0, "statement replaced");
        }
        for (int cycle = 0; cycle < 6; ++cycle) {
            const int str = std::min(4, cycle + 1);
            if (phaseTwo) {
                requireAct1(e.intent.actionKey == "boss_dario_audit" && e.intent.primaryValue == 5, "audit x3");
                endRound(b, 3 * (5 + std::min(4, cycle)));
            }
            const int block = phaseTwo ? 12 : 10;
            requireAct1(e.intent.actionKey == (phaseTwo ? "boss_dario_armor" : "boss_dario_statement") &&
                        e.intent.secondaryValue == block, "Dario defense");
            endRound(b, 0);
            requireAct1(e.block == block && e.statusStacks(Status::Strength) == str, "Dario strength capped at 4");
            requireAct1(e.intent.primaryValue == (phaseTwo ? 20 : 15), "lockdown or eviction");
            endRound(b, (phaseTwo ? 20 : 15) + str);
            if (!phaseTwo) {
                requireAct1(e.intent.actionKey == "boss_dario_punch" && e.intent.primaryValue == 5, "punch x2");
                endRound(b, 2 * (5 + str));
            }
            requireAct1(e.intent.primaryValue == (phaseTwo ? 11 : 12) && e.intent.secondaryValue == 1, "weak attack");
            endRound(b, (phaseTwo ? 11 : 12) + str);
            requireAct1(b.players()[0].statusStacks(Status::Weak) == 1, "one weak applied");
        }
    }
    auto lethal = makeDummyBattle(reg, Encounter::BossDario);
    lethal.enqueueBottom(std::make_unique<game::DamageAction>(1, lethal.enemies()[0].id, 210));
    endRound(lethal, 0);
    requireAct1(lethal.phase() == game::BattlePhase::Victory, "lethal skips transition");
}

void testAct1MultiHitRetaliation() {
    const auto reg = game::CardRegistry::createOfficialRegistry();
    for (const std::string label : {"过载甩击(×2)", "合规铁拳(×2)", "紧急审查(×3)"}) {
        const bool op = label == "过载甩击(×2)";
        const bool audit = label == "紧急审查(×3)";
        for (bool lethal : {false, true}) {
            auto b = makeDummyBattle(reg, op ? Encounter::ConcurrentOperatorSolo : Encounter::BossDario);
            auto& e = *b.findEnemy(b.enemies()[0].id);
            if (audit) {
                e.hp = 111;
                strike(b);
                endRound(b, 16);
            } else {
                endRound(b, 0);
                if (!op) endRound(b, 16);
            }
            const int base = op ? 6 : 5;
            requireAct1(e.intent.label == label && e.intent.primaryValue == base, "single hit base");
            e.addStatus(Status::Strength, 3 - e.statusStacks(Status::Strength));
            e.addStatus(Status::Weak, 1);
            const int thorns = lethal ? e.hp : 3;
            b.findPlayer(1)->addStatus(Status::ThornsThisTurn, thorns);
            const int hp = e.hp;
            const int hits = lethal ? 1 : (audit ? 3 : 2);
            const int damage = (base + 3) * 3 / 4;
            const auto result = endRound(b, hits * damage);
            int count = 0;
            for (const auto& ev : result.events) {
                if (ev.type != Event::DamageDealt) continue;
                const bool attack = count++ % 2 == 0;
                requireAct1(ev.sourceId == (attack ? e.id : b.players()[0].id) &&
                            ev.targetId == (attack ? b.players()[0].id : e.id) && ev.value == (attack ? damage : thorns),
                            "each modified hit immediately followed by thorns");
            }
            requireAct1(count == 2 * hits && e.hp == hp - hits * thorns &&
                        (b.phase() == game::BattlePhase::Victory) == lethal, "lethal thorns stop remaining hits");
        }
    }
}

void testAct1EnemyTurnPoisonDelaysPhaseTransition() {
    const auto reg = game::CardRegistry::createOfficialRegistry();
    for (bool boss : {false, true}) {
        const auto enc = boss ? Encounter::BossDario : Encounter::BanEnforcerSolo;
        const int half = boss ? 105 : 32;
        const auto key = boss ? "boss_dario_suspend" : "ban_enforcer_heavy";
        const auto hint = boss ? "下轮转阶段" : "下轮激怒";
        for (bool poison : {false, true}) {
            auto b = makeDummyBattle(reg, enc);
            auto& e = *b.findEnemy(b.enemies()[0].id);
            // 让达里奥公示第二轮攻击，确保可以区分原攻击与封号令的实际伤害。
            if (boss) endRound(b, 0);
            const auto announced = e.intent;
            requireAct1(announced.primaryValue == (boss ? 15 : 10), "announced normal attack");
            e.hp = half + 6 + (poison ? 1 : 0);
            e.block = 0;
            strike(b);
            if (poison) {
                requireAct1(e.hp == half + 1 && e.intent.actionKey == announced.actionKey, "above half");
                e.addStatus(Status::Poison, 1);
                const auto result = endRound(b, boss ? 16 : 10);
                int step = 0;
                for (const auto& ev : result.events) {
                    if (ev.sourceId != e.id) continue;
                    if (ev.type == Event::DamageDealt && ev.targetId == e.id) {
                        requireAct1(step == 0 && ev.value == 1, "poison first");
                        ++step;
                    } else if (ev.type == Event::EnemyIntentUpdated && ev.cardDefId == key) {
                        requireAct1(step == 3, "transition only after announced action");
                        ++step;
                    } else if (ev.type == Event::EnemyIntentUpdated || ev.type == Event::EnemyActed) {
                        requireAct1(step == (ev.type == Event::EnemyActed ? 2 : 1) && ev.cardDefId == announced.actionKey &&
                                    ev.value == announced.primaryValue && ev.detail.find(hint) != std::string::npos,
                                    "retained action and delayed label");
                        ++step;
                    }
                }
                requireAct1(step == 4, "poison, hint, action, next intent");
            }
            requireAct1(e.hp == half && e.intent.actionKey == key && e.intent.primaryValue == (boss ? 16 : 17) &&
                        (!boss || (e.phase == 2 && e.intent.label == "终极封号令")), "half HP intent");
            endRound(b, 17); // 达里奥已有 1 算力，卫士基础伤害为 17。
        }
    }
}

using Run = game::AdventureRun;
using Hero = game::CharacterId;
using Merchant = game::MerchantId;
using Offer = game::OfferKind;
using Camp = game::CampfireState;
constexpr auto chipId = "malicious_payload_chip";
constexpr auto upgradeId = "service:campfire_upgrade";
constexpr auto recycleId = "service:recycle_strike";

void clearBattle(Run& run, int node) {
    auto* b = run.enterNode(node);
    requireAct1(b != nullptr, "enter battle");
    for (const auto& e : b->enemies()) {
        b->enqueueBottom(std::make_unique<game::DamageAction>(1, e.id, e.maxHp, true));
    }
    requireAct1(b->submitEndTurn({1}).ok, "resolve queued lethal damage");
    requireAct1(b->phase() == game::BattlePhase::Victory && run.finishActiveBattle(), "settle victory");
    if (node != 20) requireAct1(run.skipReward(), "skip reward");
}

void reachCamp(Run& run, int node) {
    clearBattle(run, 0);
    clearBattle(run, node == 7 ? 2 : 1);
    clearBattle(run, node == 7 ? 4 : 3);
    requireAct1(run.gold() == 60 && run.enterNodeStationOrBattle(node) && run.phase() == game::RunPhase::AtCampfire,
                "L4 camp with 60 gold");
}

void reachVault(Run& run, int sixth) {
    requireAct1(run.leaveStation().ok, "leave camp");
    clearBattle(run, 8);
    clearBattle(run, sixth);
    requireAct1(run.enterNodeStationOrBattle(12) && run.phase() == game::RunPhase::AtSupplyVault, "enter L7 vault");
}

const game::StationOffer& offerById(const Run& run, std::string_view id) {
    const auto& offers = run.activeStation()->offers;
    const auto it = std::find_if(offers.begin(), offers.end(), [&](const auto& o) { return o.offerId == id; });
    requireAct1(it != offers.end(), "missing offer");
    return *it;
}

void testAct1EconomyMerchantsAndVault() {
    // 保留本地会话的完整通关、重复请求拒绝与重新开始覆盖。
    for (const auto hero : {Hero::BigFatFish, Hero::SmallFatFish}) {
        session::LocalGameSession sess;
        const std::vector<std::string> deck(10, "moe_sparse_activation+");
        auto snap = submitChecked(sess, session::StartAdventure{hero, 2026ULL, deck});
        requireAct1(snap.gold == 0 && snap.relics.size() == 1 && snap.relics[0].id == game::starterRelic(hero), "starter");
        for (int node : {0, 1, 3, 6, 8, 9, 12, 13, 15, 18, 20}) {
            snap = submitChecked(sess, session::EnterNode{node});
            if (node == 6 || node == 18) {
                requireAct1(snap.station && snap.station->primaryMerchant == (node == 6 ? Merchant::Doubao : Merchant::WhiteDragon),
                            "camp merchant");
                if (snap.station->canRest) submitChecked(sess, session::RestAtCampfire{});
                else submitChecked(sess, session::RestAtCampfire{}, false);
                submitChecked(sess, session::LeaveStation{});
                submitChecked(sess, session::EnterNode{node}, false);
            } else if (node == 12) {
                requireAct1(snap.gold == 115 && snap.station && snap.station->isVault && snap.station->freeRelicChoices.size() == 2,
                            "mandatory vault gift");
                submitChecked(sess, session::LeaveStation{}, false);
                submitChecked(sess, session::BuyOffer{"service:crystal_refine", 0}, false);
                submitChecked(sess, session::RestAtCampfire{}, false);
                const auto gift = snap.station->freeRelicChoices[0].id;
                snap = submitChecked(sess, session::ClaimFreeRelic{gift});
                requireAct1(snap.gold == 115 && snap.newRelicsAcquired == 2 && snap.paidRelicsPurchased == 0, "free gift");
                submitChecked(sess, session::ClaimFreeRelic{gift}, false);
                submitChecked(sess, session::LeaveStation{});
            } else {
                autoWinSessionBattle(sess);
                snap = submitChecked(sess, session::ContinueAfterBattle{});
                submitChecked(sess, session::ContinueAfterBattle{}, false);
                if (node == 20) break;
                requireAct1(snap.lastRewardGold == (node == 9 ? 35 : 20) && snap.lastRewardRelic.has_value() == (node == 9),
                            "session battle rewards");
                submitChecked(sess, session::SkipReward{});
            }
        }
        requireAct1(snap.phase == game::RunPhase::Victory && snap.completedNodes == 11, "session victory");
        snap = submitChecked(sess, session::RestartAdventure{3030ULL});
        requireAct1(snap.phase == game::RunPhase::ChoosingNode && snap.gold == 0 && snap.completedNodes == 0 &&
                    snap.relics.size() == 1 && snap.visitedPath.empty(), "restart cleared run");
    }

    for (const auto hero : {Hero::BigFatFish, Hero::SmallFatFish}) {
        Run run({.character = hero, .startingHp = 30});
        reachCamp(run, 6);
        requireAct1(run.activeStation()->offers.size() == 5 && offerById(run, "card:elastic_scaling").price == 40 &&
                    offerById(run, "card:concurrency_flood").price == 60 && offerById(run, "relic:bastion_host").price == 85 &&
                    offerById(run, upgradeId).price == 0, "Doubao prices");
        requireAct1(!run.buyOffer("relic:bastion_host").ok && run.gold() == 60, "insufficient gold");
        const int hp = run.hp();
        requireAct1(run.restAtCampfire().ok && run.hp() == hp + (hero == Hero::BigFatFish ? 24 : 21), "exact rest heal");
        requireAct1(!run.restAtCampfire().ok && !run.buyOffer(upgradeId, 4).ok, "rest excludes free upgrade");
        requireAct1(run.buyOffer("card:concurrency_flood").ok && run.gold() == 0 &&
                    run.activeStation()->campfireState == Camp::Rested, "trade after rest");
    }
    Run capped({.startingHp = 50});
    reachCamp(capped, 6);
    requireAct1(capped.restAtCampfire().ok && capped.hp() == 80, "rest clamp");

    // L4 只有 60 金。保留金币到 L10，逐种商品验证休整和免费升级前后的购买行为。
    for (const auto kind : {Offer::Card, Offer::BananaBox, Offer::RemoveCard, Offer::Relic}) {
        for (bool rest : {false, true}) {
            for (bool tradeFirst : {false, true}) {
                Run run({.character = Hero::SmallFatFish, .startingHp = 30});
                reachCamp(run, 7);
                reachVault(run, 10);
                const auto gifts = run.activeStation()->freeRelicChoices;
                requireAct1(gifts.size() == 2 && run.claimFreeRelic(gifts.front()).ok && run.leaveStation().ok, "claim gift");
                clearBattle(run, 13);
                clearBattle(run, 15);
                requireAct1(run.gold() == 140 && run.enterNodeStationOrBattle(kind == Offer::Relic ? 18 : 19), "L10 camp");
                const auto trade = [&] {
                    const auto state = run.activeStation()->campfireState;
                    const auto& offers = run.activeStation()->offers;
                    const auto it = std::find_if(offers.begin(), offers.end(), [&](const auto& o) { return o.kind == kind; });
                    requireAct1(it != offers.end() && run.canBuyOffer(*it), "ordinary purchase available");
                    const int gold = run.gold();
                    const auto size = run.masterDeck().size();
                    requireAct1(run.buyOffer(it->offerId, 9).ok && run.gold() == gold - it->price && it->remainingStock == 0 &&
                                run.activeStation()->campfireState == state, "purchase preserves camp choice");
                    if (kind == Offer::RemoveCard) {
                        requireAct1(run.cardRemovedCount() == 1 && run.masterDeck().size() == size - 1 &&
                                    run.masterDeck().back() == "shallow_thinking", "remove class card");
                    } else if (kind == Offer::Relic) {
                        requireAct1(run.hasRelic(it->targetId) && run.paidRelicsPurchased() == 1, "paid relic");
                        for (const auto& other : offers) if (other.kind == Offer::Relic) requireAct1(!run.canBuyOffer(other), "paid cap");
                    } else {
                        requireAct1(run.masterDeck().size() == size + 1, "card added");
                    }
                    requireAct1(!run.buyOffer(it->offerId).ok && run.gold() == gold - it->price, "sold out");
                };
                if (tradeFirst) trade();
                requireAct1(run.canRestAtCampfire() && run.canBuyOffer(offerById(run, upgradeId)), "camp options independent");
                if (rest) {
                    requireAct1(run.restAtCampfire().ok && !run.buyOffer(upgradeId, 4).ok &&
                                run.activeStation()->campfireState == Camp::Rested, "rest locks upgrade");
                } else {
                    const int gold = run.gold();
                    requireAct1(run.buyOffer(upgradeId, 4).ok && run.masterDeck()[4] == "firewall+" && run.gold() == gold &&
                                !run.restAtCampfire().ok && !run.buyOffer(upgradeId, 5).ok &&
                                run.activeStation()->campfireState == Camp::Traded, "upgrade locks rest");
                }
                if (!tradeFirst) trade();
            }
        }
    }
    Run services({.character = Hero::SmallFatFish});
    reachCamp(services, 7);
    requireAct1(services.eligibleDeckIndices(Offer::UpgradeCard).size() == services.masterDeck().size(), "all starters eligible");
    const auto* def = services.registry().find(services.masterDeck()[9]);
    requireAct1(def && services.buyOffer(upgradeId, 9).ok && services.masterDeck()[9] == def->upgradedId, "class upgrade");
    requireAct1(services.eligibleDeckIndices(Offer::UpgradeCard).size() == 9 &&
                services.eligibleDeckIndices(Offer::RemoveCard).size() == 10, "upgraded card removable only");
    reachVault(services, 10);
    const auto gift = services.activeStation()->freeRelicChoices.at(0);
    requireAct1(services.claimFreeRelic(gift).ok && services.buyOffer(recycleId, 9).ok && services.gold() == 25 &&
                services.masterDeck().back() == "shallow_thinking", "recycle upgraded card at vault");
    requireAct1(services.leaveStation().ok, "leave vault");
    clearBattle(services, 13);
    clearBattle(services, 16);
    requireAct1(services.enterNodeStationOrBattle(19) && services.gold() >= 75 && services.cardRemovedCount() == 1 &&
                offerById(services, recycleId).remainingStock == 0 && !services.buyOffer(recycleId, 0).ok &&
                services.cardRemovedCount() == 1, "chapter-wide recycle limit");
}

void testAct1ShopSeedsAndRewards() {
    const auto reg = game::CardRegistry::createOfficialRegistry();
    for (auto hero : {Hero::BigFatFish, Hero::SmallFatFish}) {
        for (auto tier : {game::RewardTier::FirstBattle, game::RewardTier::NormalBattle, game::RewardTier::EliteBattle}) {
            std::mt19937_64 rng(101);
            int rare = 0;
            for (int i = 0; i < 500; ++i) {
                const auto cards = game::drawRewards(hero, reg, rng, tier);
                requireAct1(cards.size() == 3, "three reward cards");
                for (const auto& id : cards) if (reg.find(id)->rarity == game::CardRarity::Rare) ++rare;
            }
            requireAct1(tier == game::RewardTier::EliteBattle ? rare > 0 : rare == 0, "rare cards only in elite rewards");
        }
    }
    std::set<Merchant> legacy;
    std::set<std::vector<std::string>> shelves;
    for (std::uint64_t seed = 1; seed <= 12; ++seed) {
        Run old({.seed = seed, .merchantPreset = game::MerchantPreset::LegacyV7RandomCenter});
        legacy.insert(old.findNode(6)->merchant);
        std::vector<std::string> previous;
        for (int repeat = 0; repeat < 2; ++repeat) {
            Run run({.seed = seed});
            reachCamp(run, 7);
            const auto& station = *run.activeStation();
            requireAct1(station.primaryMerchant == Merchant::CatGirl && station.offers.size() == 7 &&
                        offerById(run, recycleId).price == 75 && offerById(run, "service:banana_box").price == 35,
                        "CatGirl services");
            std::vector<std::string> cards;
            for (const auto& o : station.offers) {
                if (o.kind != Offer::Card) continue;
                requireAct1(o.targetId != "api_limit_break", "no fixed rare card");
                cards.push_back(o.targetId);
            }
            requireAct1(cards.size() == 4 && cards[0] == "elastic_scaling" && cards[1] == "concurrency_flood" &&
                        reg.find(cards[2])->rarity == game::CardRarity::Common && reg.find(cards[3])->rarity == game::CardRarity::Uncommon &&
                        std::set<std::string>(cards.begin(), cards.end()).size() == 4, "CatGirl card slots");
            shelves.insert(cards);
            requireAct1(run.buyOffer("service:banana_box").ok && run.gold() == 25, "banana box");
            const auto& drawn = run.masterDeck().back();
            requireAct1(drawn == "hallucination_induction" || drawn == "hot_patch" || drawn == "kv_cache_reuse", "banana pool");
            cards.push_back(drawn);
            if (repeat) requireAct1(cards == previous, "same seed reproduces offers and box");
            previous = cards;
        }
    }
    requireAct1(legacy == std::set{Merchant::WhiteDragon, Merchant::CatGirl} && shelves.size() > 1, "seed variation");

    // 独立推进战斗种子与奖励抽取，参考序列完全不访问商店。
    for (int node : {5, 6, 7}) {
        Run run({.seed = 4096});
        std::mt19937_64 expected(4096);
        reachCamp(run, node);
        for (int i = 0; i < 3; ++i) {
            (void)expected();
            (void)game::drawRewards(Hero::BigFatFish, reg, expected,
                                    i == 0 ? game::RewardTier::FirstBattle : game::RewardTier::NormalBattle);
        }
        requireAct1(run.leaveStation().ok, "leave shop");
        auto* b = run.enterNode(8);
        game::BattleEngine reference(reg, expected());
        reference.addPlayer({.name = "大肥鱼", .maxHp = 80, .maxEnergy = 3, .drawPerTurn = 5, .starterDeckIds = run.masterDeck()});
        Run::populateEncounter(reference, Encounter::HotPatchDuo);
        requireAct1(b && reference.startBattle().ok && b->rng() == reference.rng(), "shop preserves battle RNG");
        for (const auto& e : b->enemies()) b->enqueueBottom(std::make_unique<game::DamageAction>(1, e.id, 100));
        endRound(*b, 0);
        requireAct1(run.finishActiveBattle() && run.rewardChoices() == game::drawRewards(Hero::BigFatFish, reg, expected),
                    "shop preserves reward RNG");
    }
}

void testAct1RelicPoolsAndCompensation() {
    for (auto hero : {Hero::BigFatFish, Hero::SmallFatFish}) {
        const bool small = hero == Hero::SmallFatFish;
        // 占满共享池，让职业过滤成为三个来源能否产出芯片的唯一条件。
        for (int sixth : {9, 10}) {
            Run run({.character = hero});
            for (const auto& id : game::relicRewardPool()) if (id != chipId) requireAct1(run.addRelic(id), "fill shared pool");
            reachCamp(run, 5);
            const auto& shop = *run.activeStation();
            requireAct1(shop.primaryMerchant == Merchant::WhiteDragon && shop.offers.size() == (small ? 2u : 1u), "filtered shelf");
            if (small) requireAct1(offerById(run, "relic:malicious_payload_chip").price == 100, "chip price");
            reachVault(run, sixth);
            if (sixth == 9) {
                requireAct1(run.lastRewardGold() == (small ? 35 : 75) && run.hasRelic(chipId) == small &&
                            (small ? run.lastRewardRelicId() == chipId : !run.lastRewardRelicId()), "elite chip or +40");
            }
            const int before = 80 + run.lastRewardGold();
            const auto& vault = *run.activeStation();
            if (small && sixth == 10) {
                requireAct1(vault.freeRelicChoices == std::vector<std::string>{chipId} && run.gold() == before &&
                            run.claimFreeRelic(chipId).ok && run.hasRelic(chipId), "small fish claims chip");
            } else {
                requireAct1(vault.freeRelicChoices.empty() && run.gold() == before + 40 && run.goldEarnedTotal() == run.gold() &&
                            !vault.offers.empty() && !run.claimFreeRelic(chipId).ok, "empty vault compensates immediately");
            }
            requireAct1(!run.hasRelic(chipId) || small, "big fish excluded");
            requireAct1(!run.buyOffer("service:crystal_refine", 100).ok && run.buyOffer("service:crystal_refine", 4).ok &&
                        run.masterDeck()[4] == "firewall+" && run.goldSpentTotal() == 75, "paid refine any base card");
            requireAct1(run.leaveStation().ok, "vault unlocked");
        }
    }
    // 小肥鱼有四件合法遗物，达到三件上限时池中仍有一件。
    Run run({.character = Hero::SmallFatFish});
    reachCamp(run, 5);
    requireAct1(run.activeStation()->offers.size() == 3, "two WhiteDragon relic slots plus upgrade");
    reachVault(run, 11);
    const auto gift = run.activeStation()->freeRelicChoices.at(0);
    requireAct1(run.claimFreeRelic(gift).ok, "claim second relic");
    const auto& offers = run.activeStation()->offers;
    const auto it = std::find_if(offers.begin(), offers.end(), [](const auto& o) { return o.kind == Offer::Relic; });
    requireAct1(it != offers.end() && run.buyOffer(it->offerId).ok && run.newRelicsAcquired() == Run::kMaxNewRelics &&
                run.availableRewardRelics().size() == 1 && run.leaveStation().ok, "relic cap before second elite");
    clearBattle(run, 14);
    const int before = run.gold();
    clearBattle(run, 16);
    requireAct1(run.lastRewardGold() == 75 && run.gold() == before + 75 && !run.lastRewardRelicId() &&
                run.newRelicsAcquired() == 3 && run.availableRewardRelics().size() == 1, "capped elite compensates +40");
}

void testAct1ProtocolV3RoundTrip() {
    // Reject old v2 & v3 protocol packets!
    {
        net::WireMessage hello{.kind = net::MessageKind::Hello, .hello = "v4"};
        auto bytes = net::MessageCodec::encode(hello);
        requireAct1(net::protocolVersion == 4 && bytes[0] == net::protocolVersion && net::MessageCodec::decode(bytes).has_value(), "current protocol hello valid");
        bytes[0] = 2;
        requireAct1(!net::MessageCodec::decode(bytes).has_value(), "v2 packet must be rejected");
        bytes[0] = 3;
        requireAct1(!net::MessageCodec::decode(bytes).has_value(), "v3 packet must be rejected");
    }

    // Round-trip all new station Requests
    const std::vector<session::Request> reqs = {
        session::StartAdventure{game::CharacterId::SmallFatFish, 42ULL, std::nullopt, game::MerchantPreset::LegacyV7RandomCenter},
        session::ClaimFreeRelic{"bastion_host"},
        session::BuyOffer{"service:crystal_refine", 2},
        session::BuyOffer{"card:elastic_scaling", std::nullopt},
        session::RestAtCampfire{},
        session::LeaveStation{},
    };
    for (const auto& req : reqs) {
        net::WireMessage msg{.kind = net::MessageKind::Request, .requestId = 7, .sequence = 7,
                             .context = {7, 7, "adventure:42", 1}, .request = req};
        const auto bytes = net::MessageCodec::encode(msg);
        const auto decoded = net::MessageCodec::decode(bytes);
        requireAct1(decoded.has_value() && decoded->request.has_value(), "v4 request round-trip failed");
        requireAct1(decoded->request->index() == req.index(), "v4 request variant mismatch");
        requireAct1(net::MessageCodec::encode(*decoded) == bytes, "v4 request payload round trip");
    }

    // Round-trip a populated Station snapshot from LocalGameSession
    session::LocalGameSession local;
    const std::vector<std::string> fastDeck = {
        "token_strike", "physical_disconnect+", "physical_disconnect+",
        "physical_disconnect+", "physical_disconnect+", "api_limit_break+",
    };
    submitChecked(local, session::StartAdventure{game::CharacterId::BigFatFish, 555ULL, fastDeck});
    for (int id : {0, 1, 3}) {
        submitChecked(local, session::EnterNode{id});
        autoWinSessionBattle(local);
        submitChecked(local, session::ContinueAfterBattle{});
        submitChecked(local, session::SkipReward{});
    }
    const auto stationSnap = submitChecked(local, session::EnterNode{6});
    requireAct1(stationSnap.station.has_value(), "station snapshot before encoding");
    net::WireMessage upd{.kind = net::MessageKind::Update, .requestId = 99, .sequence = 99,
                         .update = session::Update{{99, 99, stationSnap.scopeId, 1}, true, session::SessionError::None, {}, stationSnap}};
    const auto decoded = net::MessageCodec::decode(net::MessageCodec::encode(upd));
    requireAct1(decoded.has_value() && decoded->update.has_value(), "v4 station snapshot decode failed");
    const auto& s = decoded->update->snapshot;
    requireAct1(s.gold == 60 && s.mapNodes.size() == 21 && s.station.has_value() && s.station->offers.size() == 5,
                "v4 station snapshot fields preserved");
    requireAct1(s.station->nodeId == 6 && s.station->primaryMerchant == Merchant::Doubao &&
                s.station->offers.size() == stationSnap.station->offers.size(), "v4 Doubao station");
    for (std::size_t i = 0; i < s.station->offers.size(); ++i) {
        const auto& sent = stationSnap.station->offers[i];
        const auto& received = s.station->offers[i];
        requireAct1(received.offerId == sent.offerId && received.kind == sent.kind && received.targetId == sent.targetId &&
                    received.price == sent.price && received.remainingStock == sent.remainingStock && received.canBuy == sent.canBuy &&
                    received.eligibleDeckIndices == sent.eligibleDeckIndices, "v4 offer round trip");
    }
    requireAct1(s.relics.size() == 1 && s.relics[0].id == "auto_backup", "v4 relics preserved");
}

} // namespace

int runAct1RulesTests(int& registered) {
    struct Test { const char* name; void (*run)(); };
    const Test tests[] = {
        {"act1MapTopologyAndRoutes", testAct1MapTopologyAndRoutes},
        {"act1NormalEnemyCycles", testAct1NormalEnemyCycles},
        {"act1SupporterWhiffAndTwins", testAct1SupporterWhiffAndTwins},
        {"act1ElitesAndBossThresholds", testAct1ElitesAndBossThresholds},
        {"act1MultiHitRetaliation", testAct1MultiHitRetaliation},
        {"act1EnemyTurnPoisonDelaysPhaseTransition", testAct1EnemyTurnPoisonDelaysPhaseTransition},
        {"act1EconomyMerchantsAndVault", testAct1EconomyMerchantsAndVault},
        {"act1ShopSeedsAndRewards", testAct1ShopSeedsAndRewards},
        {"act1RelicPoolsAndCompensation", testAct1RelicPoolsAndCompensation},
        {"act1ProtocolV3RoundTrip", testAct1ProtocolV3RoundTrip},
    };
    int passed = 0;
    registered += static_cast<int>(sizeof(tests) / sizeof(tests[0]));
    for (const auto& t : tests) {
        try {
            t.run();
            std::cout << "[PASS] " << t.name << std::endl;
            ++passed;
        } catch (const std::exception& ex) {
            std::cerr << "[FAIL] " << t.name << ": " << ex.what() << std::endl;
        }
    }
    return passed;
}
