#include "spire/game/battle/Action.hpp"
#include "spire/game/run/Act1Enemies.hpp"
#include "spire/game/run/Adventure.hpp"
#include "spire/net/Protocol.hpp"
#include "spire/net/RemoteGameSession.hpp"
#include "spire/session/LocalGameSession.hpp"

#include <algorithm>
#include <iostream>
#include <stdexcept>
#include <string>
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
    requireAct1(nodes.size() == 18, "must have 18 nodes");

    std::unordered_map<int, const game::MapNode*> byId;
    int maxLayer = 0;
    for (const auto& n : nodes) {
        requireAct1(!byId.contains(n.id), "duplicate node id");
        byId[n.id] = &n;
        requireAct1(n.layer >= 1 && n.layer <= 9, "layer range 1..9");
        requireAct1(n.row == n.layer - 1, "row matches layer - 1");
        maxLayer = std::max(maxLayer, n.layer);
    }
    requireAct1(maxLayer == 9, "must span 9 layers");
    requireAct1(byId.at(17)->layer == 5 && byId.at(17)->col == 0, "node 17 must be Layer 5 col 0");

    // Verify no skipped layers, no cycles, and every node reachable from 0.
    std::unordered_set<int> reachable;
    auto mark = [&](auto&& self, int id) -> void {
        reachable.insert(id);
        const auto* node = byId.at(id);
        for (int next : node->nextNodes) {
            requireAct1(byId.contains(next), "edge points to valid node");
            requireAct1(byId.at(next)->layer == node->layer + 1, "no skipped layer or cycle");
            self(self, next);
        }
    };
    mark(mark, 0);
    requireAct1(reachable.size() == 18, "no orphan nodes");

    const auto routes = game::enumerateAct1Routes();
    requireAct1(routes.size() == 10, "must have exactly 10 complete routes");

    int singleEliteRoutes = 0;
    int doubleEliteRoutes = 0;
    for (const auto& route : routes) {
        requireAct1(route.size() == 9, "every route visits 9 layers");
        requireAct1(route.front() == 0 && route.back() == 16, "route starts at 0 and ends at 16");
        int normals = 0, elites = 0, campfires = 0, vaults = 0, bosses = 0, goldBeforeVault = 0;
        for (int id : route) {
            switch (byId.at(id)->kind) {
            case game::MapNodeKind::Combat: ++normals; goldBeforeVault += 20; break;
            case game::MapNodeKind::Elite: ++elites; goldBeforeVault += 35; break;
            case game::MapNodeKind::Campfire: ++campfires; break;
            case game::MapNodeKind::SupplyVault: ++vaults; break;
            case game::MapNodeKind::Boss: ++bosses; break;
            }
        }
        requireAct1(normals == 5 && vaults == 1 && bosses == 1, "5 normal, 1 vault, 1 boss per route");
        requireAct1(elites == 1 || elites == 2, "no zero-elite route allowed");
        if (elites == 1) {
            ++singleEliteRoutes;
            requireAct1(campfires == 1, "single-elite route has 1 campfire");
            requireAct1(goldBeforeVault == 135, "single-elite route reaches vault with 135g");
        } else {
            ++doubleEliteRoutes;
            requireAct1(campfires == 0, "double-elite route has 0 campfires");
            requireAct1(goldBeforeVault == 170, "double-elite route reaches vault with 170g");
        }
    }
    requireAct1(singleEliteRoutes == 6 && doubleEliteRoutes == 4, "6 single-elite and 4 double-elite routes");

    const std::vector<std::vector<int>> requiredEvidenceRoutes = {
        {0, 1, 3, 6, 17, 11, 14, 15, 16},
        {0, 1, 3, 5, 8, 10, 13, 15, 16},
        {0, 2, 4, 7, 9, 12, 14, 15, 16},
        {0, 2, 4, 7, 9, 11, 13, 15, 16},
    };
    for (const auto& expected : requiredEvidenceRoutes) {
        requireAct1(std::find(routes.begin(), routes.end(), expected) != routes.end(),
                    "missing required evidence route");
    }
}

game::BattleEngine makeDummyBattle(const game::CardRegistry& reg, game::EncounterKind enc, int playerHp = 500) {
    game::BattleEngine engine(reg, 12345ULL);
    engine.addPlayer(game::PlayerSetup{
        .name = "测试大肥鱼",
        .maxHp = playerHp,
        .maxEnergy = 10,
        .drawPerTurn = 5,
        .starterDeckIds = {"firewall", "firewall", "firewall", "firewall", "firewall"},
    });
    game::AdventureRun::populateEncounter(engine, enc);
    requireAct1(engine.startBattle().ok, "battle failed to start");
    return engine;
}

void testAct1NormalEnemyCycles() {
    const auto reg = game::CardRegistry::createOfficialRegistry();

    // 1) Compliance Sentinel solo: 28 HP, 6 dmg/turn
    {
        auto b = makeDummyBattle(reg, game::EncounterKind::ComplianceSentinelSolo);
        requireAct1(b.enemies().size() == 1 && b.enemies()[0].maxHp == 28, "sentinel 28 HP");
        requireAct1(b.enemies()[0].intent.primaryValue == 6 && b.enemies()[0].intent.isAttack, "sentinel intent 6");
        requireAct1(b.submitEndTurn({1}).ok, "end turn");
        requireAct1(b.players()[0].hp == 494, "sentinel dealt 6");
    }

    // 2) Cache Hermit Crab: 38 HP, (Atk 3 + Block 6) -> Atk 9 -> repeat
    {
        auto b = makeDummyBattle(reg, game::EncounterKind::CacheHermitCrabSolo);
        requireAct1(b.enemies()[0].maxHp == 38, "crab 38 HP");
        requireAct1(b.enemies()[0].intent.primaryValue == 3 && b.enemies()[0].intent.secondaryValue == 6, "crab t1 intent");
        requireAct1(b.submitEndTurn({1}).ok, "t1");
        requireAct1(b.players()[0].hp == 497 && b.enemies()[0].block == 6, "crab t1 dealt 3 and gained 6 block");
        requireAct1(b.enemies()[0].intent.primaryValue == 9 && b.enemies()[0].intent.secondaryValue == 0, "crab t2 intent");
        requireAct1(b.submitEndTurn({1}).ok, "t2");
        requireAct1(b.players()[0].hp == 488 && b.enemies()[0].block == 0, "crab t2 dealt 9");
        requireAct1(b.enemies()[0].intent.primaryValue == 3 && b.enemies()[0].intent.secondaryValue == 6, "crab t3 cycle");
    }

    // 3) Retry Jellyfish: 30 HP, 3 -> 6 -> 9 -> 3
    {
        auto b = makeDummyBattle(reg, game::EncounterKind::RetryJellyfishSolo);
        requireAct1(b.enemies()[0].maxHp == 30, "jelly 30 HP");
        const int expected[] = {3, 6, 9, 3};
        int hp = 500;
        for (int dmg : expected) {
            requireAct1(b.enemies()[0].intent.primaryValue == dmg, "jelly cycle intent");
            requireAct1(b.submitEndTurn({1}).ok, "jelly turn");
            hp -= dmg;
            requireAct1(b.players()[0].hp == hp, "jelly cycle damage");
        }
    }

    // 4) Concurrent Operator: 35 HP, Block 4 -> Atk 11 -> Atk 4
    {
        auto b = makeDummyBattle(reg, game::EncounterKind::ConcurrentOperatorSolo);
        requireAct1(b.enemies()[0].maxHp == 35, "operator 35 HP");
        requireAct1(!b.enemies()[0].intent.isAttack && b.enemies()[0].intent.secondaryValue == 4, "op t1 block 4");
        requireAct1(b.submitEndTurn({1}).ok, "op t1");
        requireAct1(b.players()[0].hp == 500 && b.enemies()[0].block == 4, "op t1 settled");
        requireAct1(b.enemies()[0].intent.primaryValue == 11, "op t2 atk 11");
        requireAct1(b.submitEndTurn({1}).ok, "op t2");
        requireAct1(b.players()[0].hp == 489, "op t2 settled");
        requireAct1(b.enemies()[0].intent.primaryValue == 4, "op t3 atk 4");
        requireAct1(b.submitEndTurn({1}).ok, "op t3");
        requireAct1(b.players()[0].hp == 485, "op t3 settled");
    }

    // 5) Archive Destroyer: 35 HP, Scan 0 -> Atk 5 + Block 5 -> Atk 12
    {
        auto b = makeDummyBattle(reg, game::EncounterKind::ArchiveDestroyerSolo);
        requireAct1(b.enemies()[0].maxHp == 35, "archive 35 HP");
        requireAct1(!b.enemies()[0].intent.isAttack && b.enemies()[0].intent.primaryValue == 0, "archive t1 scan");
        requireAct1(b.submitEndTurn({1}).ok, "archive t1");
        requireAct1(b.players()[0].hp == 500 && b.enemies()[0].block == 0, "archive t1 no dmg");
        requireAct1(b.enemies()[0].intent.primaryValue == 5 && b.enemies()[0].intent.secondaryValue == 5, "archive t2 intent");
        requireAct1(b.submitEndTurn({1}).ok, "archive t2");
        requireAct1(b.players()[0].hp == 495 && b.enemies()[0].block == 5, "archive t2 settled");
        requireAct1(b.enemies()[0].intent.primaryValue == 12, "archive t3 intent");
        requireAct1(b.submitEndTurn({1}).ok, "archive t3");
        requireAct1(b.players()[0].hp == 483, "archive t3 settled");
    }

    // 6) Double Sentinel (20 each, 4 each), Patrol Squad (30 crab + 15 sentinel atk 3), Retry Pool (23 each, 2/4/6 + 4/6/2)
    {
        auto ds = makeDummyBattle(reg, game::EncounterKind::DoubleSentinelDuo);
        requireAct1(ds.enemies().size() == 2 && ds.enemies()[0].maxHp == 20 && ds.enemies()[1].maxHp == 20, "double sentinel HP");
        requireAct1(ds.submitEndTurn({1}).ok, "ds t1");
        requireAct1(ds.players()[0].hp == 492, "double sentinel dealt 4+4=8");

        auto ps = makeDummyBattle(reg, game::EncounterKind::PatrolSquadDuo);
        requireAct1(ps.enemies()[0].maxHp == 30 && ps.enemies()[1].maxHp == 15, "patrol squad HP");
        requireAct1(ps.submitEndTurn({1}).ok, "ps t1");
        requireAct1(ps.players()[0].hp == 494 && ps.enemies()[0].block == 6, "patrol t1 dealt 3+3=6");
        requireAct1(ps.submitEndTurn({1}).ok, "ps t2");
        requireAct1(ps.players()[0].hp == 482, "patrol t2 dealt 9+3=12");

        auto rp = makeDummyBattle(reg, game::EncounterKind::RetryPoolDuo);
        requireAct1(rp.enemies()[0].maxHp == 23 && rp.enemies()[1].maxHp == 23, "retry pool HP");
        const int sums[] = {6, 10, 8};
        int hp = 500;
        for (int sum : sums) {
            requireAct1(rp.submitEndTurn({1}).ok, "rp turn");
            hp -= sum;
            requireAct1(rp.players()[0].hp == hp, "retry pool combined dmg");
        }
    }
}

void testAct1SupporterWhiffAndTwins() {
    const auto reg = game::CardRegistry::createOfficialRegistry();

    // HotPatchDuo: Jellyfish 30 + Patch Octopus 19
    {
        game::BattleEngine b(reg, 77ULL);
        b.addPlayer({.name = "Hero", .maxHp = 200, .maxEnergy = 10, .drawPerTurn = 5,
                     .starterDeckIds = {"physical_disconnect", "physical_disconnect"}});
        game::AdventureRun::populateEncounter(b, game::EncounterKind::HotPatchDuo);
        requireAct1(b.startBattle().ok, "start hotpatch");
        requireAct1(b.enemies()[0].maxHp == 30 && b.enemies()[1].maxHp == 19, "hotpatch HP");
        requireAct1(b.enemies()[1].intent.kind == game::EnemyIntentKind::AllyDefend &&
                    b.enemies()[1].intent.secondaryValue == 5, "octopus odd turn shield intent");

        // Kill jellyfish on turn 1 while octopus intends to shield it -> shield whiffs (0 dmg dealt to player)!
        const auto jellyId = b.enemies()[0].id;
        const auto cardUid = b.players()[0].deck.hand().front().uid;
        requireAct1(b.submitPlayCard({1, cardUid, jellyId}).ok, "kill jellyfish");
        requireAct1(!b.enemies()[0].isAlive(), "jellyfish dead");
        requireAct1(b.submitEndTurn({1}).ok, "end turn 1");
        requireAct1(b.players()[0].hp == 200, "octopus announced shield must whiff, not convert to attack");
        // From turn 2 onward, lone octopus always attacks for 4.
        requireAct1(b.enemies()[1].intent.isAttack && b.enemies()[1].intent.primaryValue == 4, "lone octopus intent 4");
        requireAct1(b.submitEndTurn({1}).ok, "end turn 2");
        requireAct1(b.players()[0].hp == 196, "lone octopus dealt 4");
        requireAct1(b.enemies()[1].intent.isAttack && b.enemies()[1].intent.primaryValue == 4, "lone octopus stays 4");
    }

    // Twins: Discriminator 35 + Generator 30 (normal cycle + kill Discriminator first + kill Generator first)
    {
        auto b = makeDummyBattle(reg, game::EncounterKind::TwinsTrainersElite);
        requireAct1(b.enemies()[0].maxHp == 35 && b.enemies()[1].maxHp == 30, "twins HP");
        requireAct1(b.enemies()[0].intent.primaryValue == 7 && b.enemies()[1].intent.secondaryValue == 6, "twins t1");
        requireAct1(b.submitEndTurn({1}).ok, "twins t1 end");
        requireAct1(b.players()[0].hp == 493 && b.enemies()[0].block == 6, "twins t1 settled: 7 dmg + 6 block to disc");
        requireAct1(b.enemies()[0].intent.primaryValue == 4 && b.enemies()[1].intent.primaryValue == 7, "twins t2");
        requireAct1(b.submitEndTurn({1}).ok, "twins t2 end");
        requireAct1(b.players()[0].hp == 482, "twins t2 settled: 4+7=11 dmg");
    }

    // Kill Discriminator first on Turn 1 -> Generator whiffs shield, next turn attacks 9
    {
        game::BattleEngine b(reg, 78ULL);
        b.addPlayer({.name = "Hero", .maxHp = 200, .maxEnergy = 10, .drawPerTurn = 5,
                     .starterDeckIds = {"physical_disconnect", "physical_disconnect"}});
        game::AdventureRun::populateEncounter(b, game::EncounterKind::TwinsTrainersElite);
        requireAct1(b.startBattle().ok, "start twins A");
        requireAct1(b.submitPlayCard({1, b.players()[0].deck.hand().front().uid, b.enemies()[0].id}).ok, "kill disc");
        requireAct1(b.submitEndTurn({1}).ok, "twins A t1");
        requireAct1(b.players()[0].hp == 200, "gen shield whiffed");
        requireAct1(b.enemies()[1].intent.primaryValue == 9 && b.enemies()[1].intent.kind == game::EnemyIntentKind::Rage, "gen rage 9");
        requireAct1(b.submitEndTurn({1}).ok, "twins A t2");
        requireAct1(b.players()[0].hp == 191, "gen dealt 9");
    }

    // Kill Generator first on Turn 1 -> Discriminator finishes t1 (7), next turn attacks 9
    {
        game::BattleEngine b(reg, 79ULL);
        b.addPlayer({.name = "Hero", .maxHp = 200, .maxEnergy = 10, .drawPerTurn = 5,
                     .starterDeckIds = {"physical_disconnect", "physical_disconnect"}});
        game::AdventureRun::populateEncounter(b, game::EncounterKind::TwinsTrainersElite);
        requireAct1(b.startBattle().ok, "start twins B");
        requireAct1(b.submitPlayCard({1, b.players()[0].deck.hand().front().uid, b.enemies()[1].id}).ok, "kill gen");
        requireAct1(b.submitEndTurn({1}).ok, "twins B t1");
        requireAct1(b.players()[0].hp == 193, "disc finished t1 attack 7");
        requireAct1(b.enemies()[0].intent.primaryValue == 9 && b.enemies()[0].intent.kind == game::EnemyIntentKind::Rage, "disc rage 9");
        requireAct1(b.submitEndTurn({1}).ok, "twins B t2");
        requireAct1(b.players()[0].hp == 184, "disc dealt 9");
    }
}

void testAct1ElitesAndBossThresholds() {
    const auto reg = game::CardRegistry::createOfficialRegistry();

    // Compute Monopolist: 70 HP, 8 -> Block 8 -> 18 -> Stun(0) -> 8
    {
        auto b = makeDummyBattle(reg, game::EncounterKind::ComputeMonopolistElite);
        requireAct1(b.enemies()[0].maxHp == 70, "monopolist 70 HP");
        requireAct1(b.enemies()[0].intent.primaryValue == 8, "mono t1");
        requireAct1(b.submitEndTurn({1}).ok, "mono t1 end");
        requireAct1(b.players()[0].hp == 492, "mono t1 8");
        requireAct1(b.enemies()[0].intent.secondaryValue == 8 && !b.enemies()[0].intent.isAttack, "mono t2");
        requireAct1(b.submitEndTurn({1}).ok, "mono t2 end");
        requireAct1(b.players()[0].hp == 492 && b.enemies()[0].block == 8, "mono t2 block 8");
        requireAct1(b.enemies()[0].intent.primaryValue == 18, "mono t3");
        requireAct1(b.submitEndTurn({1}).ok, "mono t3 end");
        requireAct1(b.players()[0].hp == 474, "mono t3 18");
        requireAct1(b.enemies()[0].intent.kind == game::EnemyIntentKind::Stun && !b.enemies()[0].intent.isAttack, "mono t4 stun");
        requireAct1(b.submitEndTurn({1}).ok, "mono t4 end");
        requireAct1(b.players()[0].hp == 474, "mono t4 0");
        requireAct1(b.enemies()[0].intent.primaryValue == 8, "mono t5 repeats 8");
    }

    // Security Paranoid: 63 HP, 7 -> Block 10 -> Ban 15 (natural clear stays 15; player break becomes 6)
    {
        auto b = makeDummyBattle(reg, game::EncounterKind::SecurityParanoidElite);
        requireAct1(b.enemies()[0].maxHp == 63, "paranoid 63 HP");
        requireAct1(b.submitEndTurn({1}).ok, "p t1");
        requireAct1(b.players()[0].hp == 493, "p t1 7");
        requireAct1(b.submitEndTurn({1}).ok, "p t2");
        requireAct1(b.enemies()[0].block == 10, "p t2 gained 10 block");
        requireAct1(b.enemies()[0].intent.primaryValue == 15, "p t3 ban 15");
        // Natural block decay at enemy turn start must NOT trigger shield break!
        requireAct1(b.submitEndTurn({1}).ok, "p t3 natural clear");
        requireAct1(b.players()[0].hp == 478, "p t3 dealt full 15 despite natural clear");
    }
    {
        game::BattleEngine b(reg, 80ULL);
        b.addPlayer({.name = "Hero", .maxHp = 200, .maxEnergy = 10, .drawPerTurn = 5,
                     .starterDeckIds = {"token_strike", "token_strike", "token_strike", "token_strike", "token_strike"}});
        game::AdventureRun::populateEncounter(b, game::EncounterKind::SecurityParanoidElite);
        requireAct1(b.startBattle().ok, "start paranoid break");
        requireAct1(b.submitEndTurn({1}).ok, "pb t1");
        requireAct1(b.submitEndTurn({1}).ok, "pb t2");
        requireAct1(b.enemies()[0].block == 10 && b.enemies()[0].intent.primaryValue == 15, "pb t3 ready");
        const auto eid = b.enemies()[0].id;
        // 1st strike: 6 dmg -> 4 block left -> still 15
        requireAct1(b.submitPlayCard({1, b.players()[0].deck.hand()[0].uid, eid}).ok, "strike 1");
        requireAct1(b.enemies()[0].block == 4 && b.enemies()[0].intent.primaryValue == 15, "partial block still 15");
        // 2nd strike: 6 dmg -> block 0 -> IMMEDIATELY becomes 6!
        requireAct1(b.submitPlayCard({1, b.players()[0].deck.hand()[0].uid, eid}).ok, "strike 2");
        requireAct1(b.enemies()[0].block == 0 && b.enemies()[0].intent.primaryValue == 6, "player break -> 6 immediately");
        requireAct1(b.submitEndTurn({1}).ok, "pb t3 end");
        requireAct1(b.players()[0].hp == 187, "pb t3 dealt 6 (200 - 7 - 6 = 187)");
    }

    // Ban Enforcer: 43 HP, threshold 21 (22 stays 5, 21 immediately becomes 12)
    {
        game::BattleEngine b(reg, 81ULL);
        b.addPlayer({.name = "Hero", .maxHp = 200, .maxEnergy = 10, .drawPerTurn = 5,
                     .starterDeckIds = {"token_strike", "token_strike", "token_strike", "hallucination_induction", "token_strike"}});
        game::AdventureRun::populateEncounter(b, game::EncounterKind::BanEnforcerSolo);
        requireAct1(b.startBattle().ok, "start ban");
        requireAct1(b.enemies()[0].maxHp == 43 && b.enemies()[0].intent.primaryValue == 5, "ban 43 HP intent 5");
        const auto eid = b.enemies()[0].id;
        // Deal 6 + 6 + 6 + 4 = 22 damage? Wait: 43 - 21 = 22! Let's deal 6+6+6+3? Wait: 43-18=25, then 4 -> 21!
        // First deal 6+6+6 = 18 -> 25 HP (still >21)
        int strikesPlayed = 0;
        for (const auto& c : b.players()[0].deck.hand()) {
            if (c.def->id == "token_strike" && strikesPlayed < 3) {
                requireAct1(b.submitPlayCard({1, c.uid, eid}).ok, "strike");
                ++strikesPlayed;
            }
        }
        requireAct1(b.enemies()[0].hp == 25 && b.enemies()[0].intent.primaryValue == 5, "at 25 HP still 5");
        // Deal 4 dmg (hallucination_induction) -> 21 HP -> IMMEDIATELY switches to 12!
        auto hi = std::find_if(b.players()[0].deck.hand().begin(), b.players()[0].deck.hand().end(),
                               [](const auto& c) { return c.def->id == "hallucination_induction"; });
        requireAct1(hi != b.players()[0].deck.hand().end(), "find hi");
        requireAct1(b.submitPlayCard({1, hi->uid, eid}).ok, "drop to 21");
        requireAct1(b.enemies()[0].hp == 21 && b.enemies()[0].intent.primaryValue == 12, "at 21 HP immediately 12");
        requireAct1(b.submitEndTurn({1}).ok, "ban enraged hit");
        // Weak applied by hallucination_induction reduces 12 -> 9!
        requireAct1(b.players()[0].hp == 191, "ban hit for 12 weakened to 9");
        requireAct1(b.enemies()[0].intent.primaryValue == 12, "ban stays 12 next turn");
    }

    // Boss Dario: 210 HP, Phase 1 (Block 8 / Atk 12 / Atk 8), 106->105 triggers 终极封号令 16 ONCE, then Phase 2 (8 / Block 6 / 14)
    {
        game::BattleEngine b(reg, 82ULL);
        b.addPlayer({.name = "Hero", .maxHp = 500, .maxEnergy = 20, .drawPerTurn = 5,
                     .starterDeckIds = {"physical_disconnect+", "physical_disconnect+", "token_strike+", "token_strike", "token_strike"}});
        game::AdventureRun::populateEncounter(b, game::EncounterKind::BossDario);
        requireAct1(b.startBattle().ok, "start dario");
        requireAct1(b.enemies()[0].maxHp == 210 && b.enemies()[0].phase == 1, "dario 210 HP p1");

        // Phase 1 full cycle: Block 8 -> Atk 12 -> Atk 8
        requireAct1(!b.enemies()[0].intent.isAttack && b.enemies()[0].intent.secondaryValue == 8, "dario p1 t1 block 8");
        requireAct1(b.submitEndTurn({1}).ok, "dario t1");
        requireAct1(b.enemies()[0].block == 8 && b.players()[0].hp == 500, "dario t1 settled");
        requireAct1(b.enemies()[0].intent.primaryValue == 12, "dario p1 t2 atk 12");
        requireAct1(b.submitEndTurn({1}).ok, "dario t2");
        requireAct1(b.players()[0].hp == 488, "dario t2 settled");
        requireAct1(b.enemies()[0].intent.primaryValue == 8, "dario p1 t3 atk 8");
        requireAct1(b.submitEndTurn({1}).ok, "dario t3");
        requireAct1(b.players()[0].hp == 480, "dario t3 settled");
        requireAct1(!b.enemies()[0].intent.isAttack && b.enemies()[0].intent.secondaryValue == 8, "dario p1 loops to block 8");

        // Now push Dario to 105 HP (210 - 45 - 45 - 9 - 6 = 105!). Note physical_disconnect+ applies Weak, doesn't change player dmg.
        const auto did = b.enemies()[0].id;
        auto playById = [&](const char* id) {
            const auto& hand = b.players()[0].deck.hand();
            auto it = std::find_if(hand.begin(), hand.end(), [&](const auto& c) { return c.def->id == id; });
            requireAct1(it != hand.end(), id);
            requireAct1(b.submitPlayCard({1, it->uid, did}).ok, id);
        };
        playById("physical_disconnect+"); // 210 -> 165
        playById("physical_disconnect+"); // 165 -> 120
        playById("token_strike+");        // 120 -> 111 (>105, still P1!)
        requireAct1(b.enemies()[0].hp == 111 && b.enemies()[0].phase == 1 && !b.enemies()[0].intent.isAttack, "above 105 stays P1");
        playById("token_strike");         // 111 -> 105 (TRIGGER!)
        requireAct1(b.enemies()[0].hp == 105 && b.enemies()[0].phase == 2, "at 105 enters P2");
        requireAct1(b.enemies()[0].intent.actionKey == "boss_dario_suspend" && b.enemies()[0].intent.primaryValue == 16,
                    "replaced intent with Ultimate Ban 16");
        // Hitting Dario again while in P2 must NOT re-trigger or alter intent
        playById("token_strike");         // 105 -> 99
        requireAct1(b.enemies()[0].intent.actionKey == "boss_dario_suspend" && b.enemies()[0].intent.primaryValue == 16,
                    "second hit does not re-trigger shift");

        // Dario executes Ultimate Ban (16, weakened by physical_disconnect+ to 12!) and does NOT gain original 8 block!
        requireAct1(b.submitEndTurn({1}).ok, "dario suspend turn");
        requireAct1(b.enemies()[0].block == 0, "original block action was replaced, not stacked");
        requireAct1(b.players()[0].hp == 468, "suspend dealt 16 weakened to 12 (480 - 12 = 468)");

        // Phase 2 cycle: Atk 8 -> Block 6 -> Atk 14
        requireAct1(b.enemies()[0].intent.actionKey == "boss_dario_audit" && b.enemies()[0].intent.primaryValue == 8, "p2 t1 atk 8");
        requireAct1(b.submitEndTurn({1}).ok, "p2 t1");
        requireAct1(b.enemies()[0].intent.actionKey == "boss_dario_armor" && b.enemies()[0].intent.secondaryValue == 6, "p2 t2 block 6");
        requireAct1(b.submitEndTurn({1}).ok, "p2 t2");
        requireAct1(b.enemies()[0].block == 6, "p2 t2 gained 6 block");
        requireAct1(b.enemies()[0].intent.actionKey == "boss_dario_lockdown" && b.enemies()[0].intent.primaryValue == 14, "p2 t3 atk 14");
    }

    // Crossing 105 straight to 0 (lethal kill): Victory immediately, no counterattack!
    {
        game::BattleEngine b(reg, 83ULL);
        b.addPlayer({.name = "Hero", .maxHp = 100, .maxEnergy = 20, .drawPerTurn = 5,
                     .starterDeckIds = {"physical_disconnect+", "physical_disconnect+", "physical_disconnect+", "physical_disconnect+", "physical_disconnect+"}});
        game::AdventureRun::populateEncounter(b, game::EncounterKind::BossDario);
        requireAct1(b.startBattle().ok, "start dario lethal");
        const auto did = b.enemies()[0].id;
        for (int i = 0; i < 5 && b.phase() == game::BattlePhase::PlayerTurn; ++i) {
            requireAct1(b.submitPlayCard({1, b.players()[0].deck.hand().front().uid, did}).ok, "burst");
        }
        requireAct1(b.phase() == game::BattlePhase::Victory && b.players()[0].hp == 100, "direct lethal wins with no counterattack");
    }
}

void testAct1EconomyMerchantsAndVault() {
    // 1) Central supply route with BigFatFish: 0 -> 1 -> 3 -> 6 (Doubao) -> 17 -> 11 -> 14 -> 15 (Vault) -> 16 (Boss)
    // Use strong custom deck so we can verify every economy/station rule deterministically through LocalGameSession!
    const std::vector<std::string> fastDeck = {
        "token_strike", "token_strike", "physical_disconnect+", "physical_disconnect+",
        "physical_disconnect+", "physical_disconnect+", "concurrency_flood+", "firewall+",
        "api_limit_break+", "api_limit_break+",
    };

    session::LocalGameSession sess;
    auto snap = submitChecked(sess, session::StartAdventure{game::CharacterId::BigFatFish, 2026ULL, fastDeck});
    requireAct1(snap.gold == 0 && snap.relics.size() == 1 && snap.relics[0].id == "auto_backup", "start 0 gold + starter relic");

    // Verify map shows assigned merchants up front (default Doubao at 6, WhiteDragon at 10, CatGirl at 12, Both at 15)
    auto findNode = [](const session::GameSnapshot& s, int id) -> const session::MapNodeView& {
        auto it = std::find_if(s.mapNodes.begin(), s.mapNodes.end(), [&](const auto& n) { return n.id == id; });
        requireAct1(it != s.mapNodes.end(), "node found");
        return *it;
    };
    requireAct1(findNode(snap, 6).merchant == game::MerchantId::Doubao, "node 6 default Doubao");
    requireAct1(findNode(snap, 10).merchant == game::MerchantId::WhiteDragon, "node 10 WhiteDragon");
    requireAct1(findNode(snap, 12).merchant == game::MerchantId::CatGirl, "node 12 CatGirl");
    requireAct1(findNode(snap, 15).merchant == game::MerchantId::BothVault, "node 15 BothVault");

    // Clear 0, 1, 3 -> 60 gold exactly!
    for (int id : {0, 1, 3}) {
        submitChecked(sess, session::EnterNode{id});
        autoWinSessionBattle(sess);
        snap = submitChecked(sess, session::ContinueAfterBattle{});
        requireAct1(snap.phase == game::RunPhase::ChoosingReward && snap.lastRewardGold == 20, "normal reward 20g");
        // Duplicate ContinueAfterBattle must fail!
        submitChecked(sess, session::ContinueAfterBattle{}, false);
        snap = submitChecked(sess, session::SkipReward{});
    }
    requireAct1(snap.gold == 60, "60 gold at central campfire");

    // Enter node 6 (Doubao): has 60g special Bastion Host!
    snap = submitChecked(sess, session::EnterNode{6});
    requireAct1(snap.phase == game::RunPhase::AtCampfire && snap.station.has_value(), "at campfire 6");
    requireAct1(snap.station->campfireState == game::CampfireState::Undecided, "starts undecided");
    // Full HP -> rest must fail without locking campfire!
    submitChecked(sess, session::RestAtCampfire{}, false);
    requireAct1(sess.snapshot().station->campfireState == game::CampfireState::Undecided, "failed rest keeps undecided");

    // Buy Bastion Host at exact 60 gold!
    snap = submitChecked(sess, session::BuyOffer{"relic:bastion_host", std::nullopt});
    requireAct1(snap.gold == 0 && snap.paidRelicsPurchased == 1 && snap.newRelicsAcquired == 1, "bought 60g special bastion_host");
    requireAct1(snap.station->campfireState == game::CampfireState::Traded, "state now Traded");
    // Sold out & insufficient gold & rest all rejected without mutating gold/stock
    submitChecked(sess, session::BuyOffer{"relic:bastion_host", std::nullopt}, false);
    submitChecked(sess, session::BuyOffer{"card:elastic_scaling", std::nullopt}, false);
    submitChecked(sess, session::RestAtCampfire{}, false);
    snap = submitChecked(sess, session::LeaveStation{});
    requireAct1(snap.phase == game::RunPhase::ChoosingNode, "left campfire");
    // Cannot re-enter completed campfire 6!
    submitChecked(sess, session::EnterNode{6}, false);

    // Next battle (17: Double Sentinel) must immediately trigger Bastion Host (+7 Block on turn 1)!
    snap = submitChecked(sess, session::EnterNode{17});
    requireAct1(snap.playerBlocks[0] == 7, "purchased bastion_host active in next battle");
    autoWinSessionBattle(sess);
    submitChecked(sess, session::ContinueAfterBattle{});
    submitChecked(sess, session::SkipReward{});

    // Node 11 (Twins Elite): +35g + 1 unowned relic!
    submitChecked(sess, session::EnterNode{11});
    autoWinSessionBattle(sess);
    snap = submitChecked(sess, session::ContinueAfterBattle{});
    requireAct1(snap.lastRewardGold == 35 && snap.lastRewardRelic.has_value(), "elite reward 35g + relic");
    requireAct1(snap.newRelicsAcquired == 2 && snap.paidRelicsPurchased == 1, "elite drop does not consume paid cap");
    submitChecked(sess, session::SkipReward{});

    // Node 14 (Retry Pool): +20g -> total gold = 20 + 35 + 20 = 75g
    submitChecked(sess, session::EnterNode{14});
    autoWinSessionBattle(sess);
    submitChecked(sess, session::ContinueAfterBattle{});
    snap = submitChecked(sess, session::SkipReward{});
    requireAct1(snap.gold == 75, "75 gold arriving at vault");

    // Node 15 (Supply Vault): mandatory free relic first, cannot leave or buy before claiming!
    snap = submitChecked(sess, session::EnterNode{15});
    requireAct1(snap.phase == game::RunPhase::AtSupplyVault && snap.station && snap.station->isVault, "at vault");
    requireAct1(snap.station->freeRelicChoices.size() == 2, "2 unowned free relic choices");
    submitChecked(sess, session::LeaveStation{}, false);
    submitChecked(sess, session::BuyOffer{"service:crystal_refine", std::nullopt}, false);
    submitChecked(sess, session::RestAtCampfire{}, false);

    const std::string chosenFreeRelic = snap.station->freeRelicChoices[0].id;
    snap = submitChecked(sess, session::ClaimFreeRelic{chosenFreeRelic});
    requireAct1(snap.gold == 75 && snap.newRelicsAcquired == 3 && snap.paidRelicsPurchased == 1, "free gift costs 0g");
    requireAct1(snap.station->freeRelicChoices.empty(), "gift cleared");
    // Repeat claim must fail!
    submitChecked(sess, session::ClaimFreeRelic{chosenFreeRelic}, false);

    // Crystal Refine (50g): upgrades token_strike -> token_strike+ (75 -> 25g)
    snap = submitChecked(sess, session::BuyOffer{"service:crystal_refine", 0});
    requireAct1(snap.gold == 25 && snap.players[0].deckIds[0] == "token_strike+", "refined token_strike+");
    // Trying to buy banana box (40g) with 25g must fail without deducting!
    submitChecked(sess, session::BuyOffer{"service:banana_box", std::nullopt}, false);
    requireAct1(sess.snapshot().gold == 25, "failed purchase kept 25g");

    snap = submitChecked(sess, session::LeaveStation{});
    // Node 16 (Boss Dario): defeat -> Victory!
    submitChecked(sess, session::EnterNode{16});
    autoWinSessionBattle(sess);
    snap = submitChecked(sess, session::ContinueAfterBattle{});
    requireAct1(snap.phase == game::RunPhase::Victory && snap.completedNodes == 9, "BigFatFish Act 1 Victory");

    // RestartAdventure resets gold, relics, deck, path cleanly!
    snap = submitChecked(sess, session::RestartAdventure{3030ULL});
    requireAct1(snap.phase == game::RunPhase::ChoosingNode && snap.gold == 0 && snap.completedNodes == 0
                && snap.relics.size() == 1 && snap.visitedPath.empty(), "restart cleared all run state");

    // 2) Verify SmallFatFish campfire rest (+21), CatGirl banana box reproducibility & recycle, and LegacyV7 preset!
    auto runCatGirlRoute = [&](std::uint64_t seed) -> std::string {
        session::LocalGameSession s;
        s.submit(s.nextContext(1), session::StartAdventure{
            game::CharacterId::SmallFatFish, seed, fastDeck, game::MerchantPreset::LegacyV7RandomCenter});
        (void)s.drainUpdates();
        // Route 0 -> 2 -> 4 -> 7(Elite) -> 9 -> 12(CatGirl)
        for (int id : {0, 2, 4, 7, 9}) {
            submitChecked(s, session::EnterNode{id});
            autoWinSessionBattle(s);
            submitChecked(s, session::ContinueAfterBattle{});
            submitChecked(s, session::SkipReward{});
        }
        // Gold = 20+20+20+35+20 = 115g!
        auto st = submitChecked(s, session::EnterNode{12});
        requireAct1(st.gold == 115, "115g at CatGirl");
        // Buy Banana Box (40g) + Recycle Strike (65g) = 105g -> 10g left!
        st = submitChecked(s, session::BuyOffer{"service:banana_box", std::nullopt});
        const std::string drawn = st.players[0].deckIds.back();
        requireAct1(drawn == "hallucination_induction" || drawn == "hot_patch" || drawn == "kv_cache_reuse",
                    "banana box from V7 mystery pool");
        const std::size_t deckSizeBefore = st.players[0].deckIds.size();
        st = submitChecked(s, session::BuyOffer{"service:recycle_strike", std::nullopt});
        requireAct1(st.players[0].deckIds.size() == deckSizeBefore - 1 && st.gold == 10, "recycled 1 token_strike");
        // Second recycle sold out!
        submitChecked(s, session::BuyOffer{"service:recycle_strike", std::nullopt}, false);
        return drawn;
    };
    requireAct1(runCatGirlRoute(9001ULL) == runCatGirlRoute(9001ULL), "banana box deterministic for same seed");

    // 3) Verify SmallFatFish & BigFatFish campfire healing amounts (+21 and +24, clamped, locks trading)
    {
        game::AdventureConfig cfg;
        cfg.character = game::CharacterId::SmallFatFish;
        cfg.startingHp = 40;
        cfg.customStarterDeckIds = fastDeck;
        game::AdventureRun run(cfg);
        for (int id : {0, 1, 3}) {
            auto* b = run.enterNode(id);
            requireAct1(b != nullptr, "enter");
            while (b->phase() == game::BattlePhase::PlayerTurn) {
                for (const auto& c : b->players()[0].deck.hand()) {
                    if (c.def->id == "physical_disconnect+") {
                        requireAct1(b->submitPlayCard({1, c.uid, b->enemies()[0].id}).ok, "play");
                        break;
                    }
                }
                if (b->phase() == game::BattlePhase::PlayerTurn) requireAct1(b->submitEndTurn({1}).ok, "end");
            }
            requireAct1(run.finishActiveBattle() && run.skipReward(), "clear");
        }
        const int hpBefore = run.hp();
        requireAct1(hpBefore <= 49, "room for full 21 heal");
        requireAct1(run.enterNodeStationOrBattle(6), "enter campfire 6");
        requireAct1(run.restAtCampfire().ok, "small fish rest");
        requireAct1(run.hp() == hpBefore + 21, "SmallFatFish heals 21");
        requireAct1(!run.restAtCampfire().ok, "cannot rest twice");
        requireAct1(!run.buyOffer("card:elastic_scaling").ok, "cannot trade after resting");
    }
    {
        game::AdventureConfig cfg;
        cfg.character = game::CharacterId::BigFatFish;
        cfg.startingHp = 50;
        cfg.customStarterDeckIds = fastDeck;
        game::AdventureRun run(cfg);
        for (int id : {0, 1, 3}) {
            auto* b = run.enterNode(id);
            requireAct1(b != nullptr, "enter");
            while (b->phase() == game::BattlePhase::PlayerTurn) {
                for (const auto& c : b->players()[0].deck.hand()) {
                    if (c.def->id == "physical_disconnect+") {
                        requireAct1(b->submitPlayCard({1, c.uid, b->enemies()[0].id}).ok, "play");
                        break;
                    }
                }
                if (b->phase() == game::BattlePhase::PlayerTurn) requireAct1(b->submitEndTurn({1}).ok, "end");
            }
            requireAct1(run.finishActiveBattle() && run.skipReward(), "clear");
        }
        // Note BigFatFish AutoBackup heals +6 after each of the 3 battles -> 50+18 = 68, so 68+24 clamps to 80!
        // Let's also check unclamped +24 by starting at 30 HP (30+18=48 -> +24 = 72)!
        requireAct1(run.enterNodeStationOrBattle(6) && run.restAtCampfire().ok && run.hp() == 80, "BigFatFish heal clamps at 80");
    }
    {
        game::AdventureConfig cfg;
        cfg.character = game::CharacterId::BigFatFish;
        cfg.startingHp = 30;
        cfg.customStarterDeckIds = fastDeck;
        game::AdventureRun run(cfg);
        for (int id : {0, 1, 3}) {
            auto* b = run.enterNode(id);
            requireAct1(b != nullptr, "enter");
            while (b->phase() == game::BattlePhase::PlayerTurn) {
                for (const auto& c : b->players()[0].deck.hand()) {
                    if (c.def->id == "physical_disconnect+") {
                        requireAct1(b->submitPlayCard({1, c.uid, b->enemies()[0].id}).ok, "play");
                        break;
                    }
                }
                if (b->phase() == game::BattlePhase::PlayerTurn) requireAct1(b->submitEndTurn({1}).ok, "end");
            }
            requireAct1(run.finishActiveBattle() && run.skipReward(), "clear");
        }
        const int hpBefore = run.hp();
        requireAct1(hpBefore <= 56, "room for full 24 heal");
        requireAct1(run.enterNodeStationOrBattle(6) && run.restAtCampfire().ok, "big fish rest");
        requireAct1(run.hp() == hpBefore + 24, "BigFatFish heals exact 24");
    }

    // 4) SmallFatFish full Act 1 victory along left-rest route (0->1->3->5->8->10->13->15->16)
    //    AND double-elite route (0->2->4->7->9->11->13->15->16) arriving at vault with 170g & 3-relic cap!
    {
        session::LocalGameSession sf;
        submitChecked(sf, session::StartAdventure{game::CharacterId::SmallFatFish, 2027ULL, fastDeck});
        for (int id : {0, 1, 3, 5, 8}) {
            submitChecked(sf, session::EnterNode{id});
            autoWinSessionBattle(sf);
            submitChecked(sf, session::ContinueAfterBattle{});
            submitChecked(sf, session::SkipReward{});
        }
        // Gold = 20+20+20+35+20 = 115g at Left Campfire (WhiteDragon)
        auto st = submitChecked(sf, session::EnterNode{10});
        requireAct1(st.gold == 115 && st.station && st.station->primaryMerchant == game::MerchantId::WhiteDragon, "left campfire WhiteDragon");
        submitChecked(sf, session::LeaveStation{});
        submitChecked(sf, session::EnterNode{13});
        autoWinSessionBattle(sf);
        submitChecked(sf, session::ContinueAfterBattle{});
        st = submitChecked(sf, session::SkipReward{});
        requireAct1(st.gold == 135, "single-elite unspent 135g at vault");
        st = submitChecked(sf, session::EnterNode{15});
        submitChecked(sf, session::ClaimFreeRelic{st.station->freeRelicChoices[0].id});
        submitChecked(sf, session::LeaveStation{});
        submitChecked(sf, session::EnterNode{16});
        autoWinSessionBattle(sf);
        st = submitChecked(sf, session::ContinueAfterBattle{});
        requireAct1(st.phase == game::RunPhase::Victory && st.completedNodes == 9, "SmallFatFish Act 1 Victory");
    }
    {
        session::LocalGameSession de;
        submitChecked(de, session::StartAdventure{game::CharacterId::BigFatFish, 2028ULL, fastDeck});
        for (int id : {0, 2, 4, 7, 9, 11, 13}) {
            submitChecked(de, session::EnterNode{id});
            autoWinSessionBattle(de);
            submitChecked(de, session::ContinueAfterBattle{});
            submitChecked(de, session::SkipReward{});
        }
        auto st = submitChecked(de, session::EnterNode{15});
        requireAct1(st.gold == 170 && st.newRelicsAcquired == 2, "double-elite arrives vault with 170g and 2 elite relics");
        st = submitChecked(de, session::ClaimFreeRelic{st.station->freeRelicChoices[0].id});
        requireAct1(st.newRelicsAcquired == 3, "3 new relics total cap reached");
        // Trying to buy the 4th unowned relic must be blocked by 3-new-relic cap!
        const auto unownedRelicOffer = std::find_if(st.station->offers.begin(), st.station->offers.end(),
            [&](const auto& o) {
                return o.kind == game::OfferKind::Relic &&
                       std::none_of(st.relics.begin(), st.relics.end(), [&](const auto& r) { return r.id == o.targetId; });
            });
        requireAct1(unownedRelicOffer != st.station->offers.end() && !unownedRelicOffer->canBuy, "4th relic blocked by cap");
        submitChecked(de, session::BuyOffer{unownedRelicOffer->offerId, std::nullopt}, false);
    }
    {
        // LegacyV7RandomCenter: find a seed where center campfire picks WhiteDragon and assert 60g bastion_host
        bool foundWhiteDragon = false, foundCatGirl = false;
        for (std::uint64_t seed = 1; seed <= 30 && !(foundWhiteDragon && foundCatGirl); ++seed) {
            game::AdventureConfig cfg;
            cfg.seed = seed;
            cfg.merchantPreset = game::MerchantPreset::LegacyV7RandomCenter;
            cfg.customStarterDeckIds = fastDeck;
            game::AdventureRun run(cfg);
            const auto* n6 = run.findNode(6);
            requireAct1(n6 != nullptr, "node 6");
            if (n6->merchant == game::MerchantId::WhiteDragon) {
                foundWhiteDragon = true;
                for (int id : {0, 1, 3}) {
                    auto* b = run.enterNode(id);
                    while (b->phase() == game::BattlePhase::PlayerTurn) {
                        for (const auto& c : b->players()[0].deck.hand()) {
                            if (c.def->id == "physical_disconnect+") {
                                requireAct1(b->submitPlayCard({1, c.uid, b->enemies()[0].id}).ok, "play");
                                break;
                            }
                        }
                        if (b->phase() == game::BattlePhase::PlayerTurn) requireAct1(b->submitEndTurn({1}).ok, "end");
                    }
                    requireAct1(run.finishActiveBattle() && run.skipReward(), "clear");
                }
                requireAct1(run.enterNodeStationOrBattle(6), "enter legacy center");
                const auto& offers = run.activeStation()->offers;
                const auto bh = std::find_if(offers.begin(), offers.end(),
                                             [](const auto& o) { return o.targetId == "bastion_host"; });
                requireAct1(bh != offers.end() && bh->price == 60, "legacy V7 WhiteDragon at center has 60g bastion_host");
            } else if (n6->merchant == game::MerchantId::CatGirl) {
                foundCatGirl = true;
            }
        }
        requireAct1(foundWhiteDragon && foundCatGirl, "LegacyV7RandomCenter can roll both WhiteDragon and CatGirl");
    }
}

void testAct1ProtocolV3RoundTrip() {
    // Reject old v2 & v3 protocol packets!
    {
        net::WireMessage hello{.kind = net::MessageKind::Hello, .hello = "v4"};
        auto bytes = net::MessageCodec::encode(hello);
        requireAct1(bytes[0] == net::protocolVersion && net::MessageCodec::decode(bytes).has_value(), "current protocol hello valid");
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
        requireAct1(decoded.has_value() && decoded->request.has_value(), "v3 request round-trip failed");
        requireAct1(decoded->request->index() == req.index(), "v3 request variant mismatch");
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
    net::WireMessage upd{.kind = net::MessageKind::Update, .requestId = 99, .sequence = 99,
                         .update = session::Update{{99, 99, stationSnap.scopeId, 1}, true, session::SessionError::None, {}, stationSnap}};
    const auto decoded = net::MessageCodec::decode(net::MessageCodec::encode(upd));
    requireAct1(decoded.has_value() && decoded->update.has_value(), "v3 station snapshot decode failed");
    const auto& s = decoded->update->snapshot;
    requireAct1(s.gold == 60 && s.mapNodes.size() == 18 && s.station.has_value() && s.station->offers.size() == 3,
                "v3 station snapshot fields preserved");
    requireAct1(s.relics.size() == 1 && s.relics[0].id == "auto_backup", "v3 relics preserved");
}

} // namespace

int runAct1RulesTests(int& registered) {
    struct Test { const char* name; void (*run)(); };
    const Test tests[] = {
        {"act1MapTopologyAndRoutes", testAct1MapTopologyAndRoutes},
        {"act1NormalEnemyCycles", testAct1NormalEnemyCycles},
        {"act1SupporterWhiffAndTwins", testAct1SupporterWhiffAndTwins},
        {"act1ElitesAndBossThresholds", testAct1ElitesAndBossThresholds},
        {"act1EconomyMerchantsAndVault", testAct1EconomyMerchantsAndVault},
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
