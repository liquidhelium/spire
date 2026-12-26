#include "spire/game/battle/Action.hpp"
#include "spire/game/run/Act1Enemies.hpp"
#include "spire/game/run/Adventure.hpp"
#include "spire/net/Protocol.hpp"
#include "spire/session/LocalGameSession.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <initializer_list>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace {

using namespace spire;

using Encounter = game::EncounterKind;
using Kind = game::MapNodeKind;
using Merchant = game::MerchantId;
using Hero = game::CharacterId;
using Run = game::AdventureRun;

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
    auto updates = sess.drainUpdates();
    requireAct1(updates.size() == 1, "expected 1 session update");
    requireAct1(updates.front().accepted == expectAccepted,
                expectAccepted ? "expected command accepted" : "expected command rejected");
    return std::move(updates.front().snapshot);
}

bool sameGeometry(const auto& a, const auto& b) {
    return a.id == b.id && a.layer == b.layer && a.row == b.row && a.col == b.col && a.nextNodes == b.nextNodes;
}

bool sameMapDescription(const auto& a, const auto& b) {
    return sameGeometry(a, b) && a.kind == b.kind && a.merchant == b.merchant &&
           a.title == b.title && a.subtitle == b.subtitle && a.enemiesSummary == b.enemiesSummary &&
           a.rewardSummary == b.rewardSummary;
}

bool sameMapViews(const session::GameSnapshot& a, const session::GameSnapshot& b) {
    return std::equal(a.mapNodes.begin(), a.mapNodes.end(), b.mapNodes.begin(), b.mapNodes.end(),
                      [](const auto& x, const auto& y) {
                          return sameMapDescription(x, y) && x.available == y.available &&
                                 x.completed == y.completed && x.inProgress == y.inProgress && x.missed == y.missed;
                      });
}

void checkAct1Map(const std::vector<game::MapNode>& nodes) {
    const std::set easy{Encounter::ComplianceSentinelSolo, Encounter::CacheHermitCrabSolo, Encounter::RetryJellyfishSolo};
    const std::set elite{Encounter::ComputeMonopolistElite, Encounter::SecurityParanoidElite, Encounter::TwinsTrainersElite};
    const std::set merchants{Merchant::Doubao, Merchant::WhiteDragon, Merchant::CatGirl};
    std::array<int, 17> widths{};
    std::array<bool, 17> nonElite{};
    std::array<std::set<Encounter>, 4> opening;
    std::set<Merchant> earlyShops, finalShops;
    int earlyEliteLayer = 0;
    bool lateCamp = false, lateElite = false;
    std::vector<bool> reachable(nodes.size());
    int previousRightmost = -1;
    for (std::size_t i = 0; i < nodes.size(); ++i) {
        const auto& n = nodes[i];
        requireAct1(n.id == static_cast<int>(i) && n.layer >= 1 && n.layer <= 16 &&
                    n.row == n.layer - 1 && n.col >= -3 && n.col <= 3, "node id and coordinates");
        if (i > 0) {
            const auto& prev = nodes[i - 1];
            requireAct1(prev.layer < n.layer || (prev.layer == n.layer && prev.col < n.col), "distinct ordered positions");
        }
        if (widths[n.layer]++ == 0) previousRightmost = -1;
        if (n.kind != Kind::Elite) nonElite[n.layer] = true;
        requireAct1(!n.concealed || n.kind == Kind::Combat || n.kind == Kind::Campfire, "only normal rooms or camps hidden");
        if (n.layer <= 5) {
            requireAct1(n.kind == Kind::Combat, "five opening combats");
            if (n.layer <= 3) opening[n.layer].insert(n.encounter);
            else requireAct1(!easy.contains(n.encounter), "stronger encounters after opening");
        }
        requireAct1((n.kind == Kind::SupplyVault) == (n.layer == 9) &&
                    (n.kind == Kind::Boss) == (n.layer == 16), "vault and boss floors");
        if (n.layer == 15) requireAct1(n.kind == Kind::Campfire, "pre-boss camp");
        if (n.kind == Kind::Campfire) {
            requireAct1(n.layer != 13 && n.layer != 14 && merchants.contains(n.merchant) &&
                        n.encounter == Encounter::None, "camp placement and merchant");
            if (n.layer < 9) earlyShops.insert(n.merchant);
            else if (n.layer == 15) finalShops.insert(n.merchant);
            else lateCamp = true;
        } else if (n.kind == Kind::Elite) {
            requireAct1(elite.contains(n.encounter), "elite encounter");
            if (n.layer < 9) {
                requireAct1(n.layer >= 7 && (!earlyEliteLayer || earlyEliteLayer == n.layer), "one early elite floor");
                earlyEliteLayer = n.layer;
            } else {
                lateElite = true;
            }
        } else if (n.kind == Kind::SupplyVault) {
            requireAct1(n.encounter == Encounter::None && n.merchant == Merchant::BothVault, "vault merchants");
        } else if (n.kind == Kind::Boss) {
            requireAct1(n.encounter == Encounter::BossDario, "Dario finale");
        } else {
            requireAct1(n.kind == Kind::Combat && n.encounter != Encounter::None &&
                        n.encounter != Encounter::BossDario && !elite.contains(n.encounter), "normal encounter");
        }

        // 按层传播可达性；每个非终点都向上连一层，因此每个节点都在一条完整路线中。
        requireAct1(n.layer == 1 || reachable[i], "unreachable map node");
        requireAct1(n.nextNodes.empty() == (n.layer == 16) && n.nextNodes.size() <= 3, "exit count");
        bool avoidsElite = false;
        int rightmost = previousRightmost;
        for (int next : n.nextNodes) {
            const auto& dest = nodes.at(next);
            requireAct1(dest.layer == n.layer + 1 && next >= previousRightmost &&
                        std::count(n.nextNodes.begin(), n.nextNodes.end(), next) == 1, "adjacent, non-crossing, unique edges");
            requireAct1(dest.kind == Kind::Boss || std::abs(n.col - dest.col) <= 1, "no lane jumps before boss");
            requireAct1(dest.kind != n.kind || (n.kind != Kind::Elite && n.kind != Kind::Campfire),
                        "no consecutive elites or camps");
            if (dest.kind != Kind::Elite) avoidsElite = true;
            rightmost = std::max(rightmost, next);
            reachable[next] = true;
        }
        requireAct1(n.nextNodes.empty() || avoidsElite, "no forced elite battle");
        previousRightmost = rightmost;
    }
    for (int layer = 1; layer <= 15; ++layer) {
        requireAct1(widths[layer] >= 3 && widths[layer] <= 5 && nonElite[layer], "floor width and non-elite choice");
        if (layer <= 3) requireAct1(opening[layer] == easy, "all three opening solos on each floor");
    }
    requireAct1(widths[16] == 1 && earlyEliteLayer && lateElite && lateCamp, "elite and camp opportunities in both halves");
    requireAct1(earlyShops == merchants && finalShops == merchants, "all merchants before vault and before boss");
}

void testAct1MapTopologyAndRoutes() {
    const auto baseline = game::buildAct1Map(0);
    bool differentEdges = false, differentEncounters = false, differentMerchants = false;
    for (std::uint64_t seed = 0; seed < 64; ++seed) {
        const auto nodes = game::buildAct1Map(seed);
        checkAct1Map(nodes);
        const auto replay = game::buildAct1Map(seed);
        requireAct1(std::equal(nodes.begin(), nodes.end(), replay.begin(), replay.end(), [](const auto& a, const auto& b) {
            return sameMapDescription(a, b) && a.encounter == b.encounter && a.concealed == b.concealed;
        }), "same seed reproduces layout, shops and encounters");
        if (nodes[nodes.size() - 2].merchant != baseline[baseline.size() - 2].merchant) differentMerchants = true;
        for (std::size_t i = 0; i < std::min(nodes.size(), baseline.size()); ++i) {
            if (nodes[i].nextNodes != baseline[i].nextNodes) differentEdges = true;
            if (nodes[i].layer == 1 && baseline[i].layer == 1 && nodes[i].encounter != baseline[i].encounter)
                differentEncounters = true;
        }
    }
    requireAct1(differentEdges && differentEncounters && differentMerchants, "seeds change routes, opening matchups and shops");
}

void testAct1MapState() {
    session::LocalGameSession sess;
    constexpr std::uint64_t seed = 0x123456780000002aULL;
    const auto initial = submitChecked(sess, session::StartAdventure{Hero::SmallFatFish, seed});
    const auto nodes = game::buildAct1Map(seed);
    requireAct1(initial.seed == seed && initial.mapNodes.size() == nodes.size(), "initial map seed");
    for (const auto& n : nodes) {
        const auto& view = initial.mapNodes.at(n.id);
        requireAct1(sameGeometry(view, n) && view.available == (n.layer == 1) &&
                    !view.inProgress && !view.completed && !view.missed, "all and only starts selectable");
        if (n.concealed) {
            requireAct1(view.kind == Kind::Unknown && view.merchant == Merchant::None && view.title != n.title &&
                        view.enemiesSummary != n.enemiesSummary && view.rewardSummary != n.rewardSummary,
                        "unopened mystery room hides encounter, merchant and rewards");
        } else {
            requireAct1(sameMapDescription(view, n), "visible room matches run");
        }
        if (n.layer != 1) continue;
        submitChecked(sess, session::EnterNode{n.nextNodes.at(0)}, false);
        const auto entered = submitChecked(sess, session::EnterNode{n.id});
        requireAct1(entered.phase == game::RunPhase::InBattle && entered.visitedPath.empty(), "start is active, not completed");
        for (const auto& v : entered.mapNodes) {
            requireAct1(!v.available && !v.completed && v.inProgress == (v.id == n.id), "only chosen node active");
            if (v.layer == 1) requireAct1(v.missed == (v.id != n.id), "other starts missed");
        }
        const auto reset = submitChecked(sess, session::RestartAdventure{seed});
        requireAct1(reset.phase == game::RunPhase::ChoosingNode && reset.seed == seed && sameMapViews(initial, reset),
                    "same-seed restart restores all choices");
    }
    const auto changed = submitChecked(sess, session::RestartAdventure{seed + 1});
    const auto other = game::buildAct1Map(seed + 1);
    requireAct1(changed.seed == seed + 1 && !sameMapViews(initial, changed) &&
                std::equal(other.begin(), other.end(), changed.mapNodes.begin(), changed.mapNodes.end(),
                           [](const auto& n, const auto& v) { return sameGeometry(n, v); }), "new seed replaces the map");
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
            requireAct1(std::holds_alternative<game::AttackIntent>(e.intent.payload) && e.intent.damage() == hit,
                        "solo attack intent");
            endRound(b, hit);
        }
        requireAct1(e.intent.damage() == hits.front(), "solo cycle repeats");
    };
    cycle(Encounter::ComplianceSentinelSolo, 42, {10, 9, 12});
    cycle(Encounter::RetryJellyfishSolo, 41, {6, 10, 16});
    {
        auto b = makeDummyBattle(reg, Encounter::CacheHermitCrabSolo);
        const auto& e = b.enemies()[0];
        requireAct1(e.maxHp == 44 && e.intent.damage() == 7 && e.intent.block() == 7, "crab opening");
        endRound(b, 7);
        requireAct1(e.block == 7 && e.intent.damage() == 13, "crab release");
        endRound(b, 13);
        requireAct1(e.block == 0 && e.intent.damage() == 7 && e.intent.block() == 7, "crab repeats");
    }
    {
        auto b = makeDummyBattle(reg, Encounter::ConcurrentOperatorSolo);
        const auto& e = b.enemies()[0];
        requireAct1(e.maxHp == 48 && e.intent.kind() == game::EnemyIntentKind::Defend && e.intent.block() == 6, "operator opening");
        endRound(b, 0);
        requireAct1(e.block == 6 && e.statusStacks(Status::Strength) == 2 && e.intent.damage() == 6, "operator overload");
        endRound(b, 16);
        requireAct1(e.intent.damage() == 9, "disconnect");
        endRound(b, 11);
        requireAct1(e.intent.block() == 6, "operator repeats");
    }
    {
        auto b = makeDummyBattle(reg, Encounter::ArchiveDestroyerSolo);
        const auto& e = b.enemies()[0];
        const auto* scan = std::get_if<game::DebuffIntent>(&e.intent.payload);
        requireAct1(e.maxHp == 46 && scan && scan->status == Status::Weak && scan->stacks == 1 &&
                    e.intent.damage() == 0, "archive scan");
        endRound(b, 0);
        requireAct1(b.players()[0].statusStacks(Status::Weak) == 1 && e.intent.damage() == 9 &&
                    e.intent.block() == 6, "archive devour");
        endRound(b, 9);
        requireAct1(e.block == 6 && e.intent.damage() == 17, "archive distill");
        endRound(b, 17);
        requireAct1(e.intent.kind() == game::EnemyIntentKind::Debuff, "archive repeats");
    }
    {
        auto ds = makeDummyBattle(reg, Encounter::DoubleSentinelDuo);
        requireAct1(ds.enemies().size() == 2 && ds.enemies()[0].maxHp == 20 && ds.enemies()[1].maxHp == 20, "double sentinel HP");
        endRound(ds, 8);
        auto b = makeDummyBattle(reg, Encounter::PatrolSquadDuo);
        const auto& pair = b.enemies();
        requireAct1(pair.size() == 2 && pair[0].maxHp == 36 && pair[1].maxHp == 22, "patrol HP");
        for (int hit : {6, 11}) {
            requireAct1(pair[0].intent.damage() == hit && pair[1].intent.damage() == 5, "patrol intents");
            endRound(b, hit + 5);
            requireAct1(pair[0].block == (hit == 6 ? 6 : 0), "patrol block");
        }
    }
    {
        auto b = makeDummyBattle(reg, Encounter::RetryPoolDuo);
        const auto& pair = b.enemies();
        requireAct1(pair.size() == 2 && pair[0].maxHp == 34 && pair[1].maxHp == 32, "retry pool HP");
        for (const auto& [a, c] : std::array{std::pair{4, 8}, std::pair{7, 10}, std::pair{10, 5}}) {
            requireAct1(pair[0].intent.damage() == a && pair[1].intent.damage() == c, "retry pool attacks");
            endRound(b, a + c);
        }
    }
    {
        auto b = makeDummyBattle(reg, Encounter::BanEnforcerSolo);
        const auto& guard = b.enemies()[0];
        requireAct1(guard.maxHp == 64 && guard.intent.damage() == 10, "solo guard");
        endRound(b, 10);
        b.findEnemy(guard.id)->hp = 38;
        strike(b);
        requireAct1(guard.hp == 32 && guard.intent.damage() == 17, "guard half HP");
        endRound(b, 17);
    }
    {
        auto b = makeDummyBattle(reg, Encounter::BanGuardDuo);
        const auto& guard = b.enemies().at(0);
        const auto& support = b.enemies().at(1);
        requireAct1(guard.maxHp == 44 && support.maxHp == 26 && guard.intent.damage() == 9 &&
                    support.intent.targetId() == guard.id && support.intent.block() == 8, "guard duo opening");
        std::vector<game::ActorId> order;
        for (const auto& ev : endRound(b, 9).events) if (ev.type == Event::EnemyActed) order.push_back(ev.sourceId);
        requireAct1(order == std::vector{guard.id, support.id} && guard.block == 8 && support.intent.damage() == 7,
                    "guard acts before octopus");
        endRound(b, 16);
        b.findEnemy(guard.id)->hp = 28;
        strike(b);
        requireAct1(guard.hp == 22 && guard.intent.damage() == 15, "duo half HP");
        for (int i = 0; i < 4; ++i) strike(b);
        endRound(b, 0);
        requireAct1(!guard.isAlive() && support.intent.damage() == 8, "lone octopus");
        endRound(b, 8);
    }
    {
        auto b = makeDummyBattle(reg, Encounter::DestroyerOperatorDuo);
        const auto& archive = b.enemies().at(0);
        const auto& op = b.enemies().at(1);
        requireAct1(archive.maxHp == 37 && op.maxHp == 34 && op.intent.damage() == 8, "offset operator");
        endRound(b, 8);
        requireAct1(b.players()[0].statusStacks(Status::Weak) == 1 && archive.intent.damage() == 7 &&
                    op.intent.block() == 5, "duo scan and answer");
        endRound(b, 7);
        requireAct1(archive.block == 5 && archive.intent.damage() == 11 && op.block == 5 &&
                    op.statusStacks(Status::Strength) == 1 && op.intent.damage() == 3, "duo overload");
        endRound(b, 19);
        requireAct1(op.intent.damage() == 8, "offset repeats");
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
        requireAct1(a.intent.damage() == (twins ? 11 : 6) && s.intent.kind() == game::EnemyIntentKind::AllyDefend &&
                    s.intent.block() == shield && s.intent.targetId() == a.id, "support intent");
        endRound(b, twins ? 11 : 6);
        requireAct1(a.block == shield && a.intent.damage() == (twins ? 6 : 9) &&
                    s.intent.damage() == (twins ? 10 : 6), "pair attacks");
        endRound(b, twins ? 16 : 15);
        requireAct1(a.intent.damage() == (twins ? 11 : 13), "pair third turn");
        for (std::size_t dead = 0; dead < (twins ? 2u : 1u); ++dead) {
            auto fight = makeDummyBattle(reg, enc);
            const auto& survivor = fight.enemies()[1 - dead];
            fight.findEnemy(fight.enemies()[dead].id)->hp = 6;
            strike(fight, dead);
            requireAct1(!fight.enemies()[dead].isAlive(), "partner killed");
            endRound(fight, dead == 0 ? 0 : 11);
            const int solo = twins ? 13 : 7;
            requireAct1(survivor.intent.damage() == solo && (!twins || survivor.intent.kind() == game::EnemyIntentKind::Rage),
                        "solo attack begins next round");
            endRound(fight, solo);
            requireAct1(survivor.intent.damage() == solo, "solo attack persists");
        }
    }
}

void testAct1ElitesAndBossThresholds() {
    const auto reg = game::CardRegistry::createOfficialRegistry();
    {
        auto b = makeDummyBattle(reg, Encounter::ComputeMonopolistElite);
        const auto& e = b.enemies()[0];
        requireAct1(e.maxHp == 90 && e.intent.damage() == 12, "monopolist opening");
        endRound(b, 12);
        requireAct1(e.intent.block() == 8 && e.intent.kind() == game::EnemyIntentKind::Defend, "expand");
        endRound(b, 0);
        requireAct1(e.block == 8 && e.statusStacks(Status::Strength) == 3 && e.intent.damage() == 17, "inference");
        endRound(b, 20);
        requireAct1(e.intent.kind() == game::EnemyIntentKind::Stun && e.intent.actionKey == "compute_monopolist_oom", "oom");
        endRound(b, 0);
        requireAct1(e.intent.damage() == 12, "monopolist repeats");
    }
    for (bool breakShield : {false, true}) {
        auto b = makeDummyBattle(reg, Encounter::SecurityParanoidElite);
        auto& e = *b.findEnemy(b.enemies()[0].id);
        requireAct1(e.maxHp == 86 && e.intent.damage() == 13, "paranoid opening");
        endRound(b, 13);
        requireAct1(e.intent.block() == 12, "alert");
        endRound(b, 0);
        requireAct1(e.block == 12 && e.statusStacks(Status::Strength) == 1 && e.intent.damage() == 19, "ban");
        if (breakShield) {
            e.intent.actionKey.clear();
            strike(b);
            requireAct1(e.block == 6 && e.intent.damage() == 19, "partial shield");
            strike(b);
            requireAct1(e.block == 0 && e.intent.damage() == 9, "player broke shield");
        }
        endRound(b, breakShield ? 10 : 20);
        requireAct1(e.intent.damage() == 13, "paranoid repeats");
    }
    // 两个阶段分别从零算力开始，连续六次结算增益，覆盖到顶后的重复施放。
    for (bool phaseTwo : {false, true}) {
        auto b = makeDummyBattle(reg, Encounter::BossDario, 1000);
        auto& e = *b.findEnemy(b.enemies()[0].id);
        requireAct1(e.maxHp == 210 && e.phase == 1, "Dario opening");
        if (phaseTwo) {
            e.hp = 111;
            strike(b);
            requireAct1(e.hp == 105 && e.phase == 2 && e.intent.label == "终极封号令" && e.intent.damage() == 16,
                        "Dario transition");
            strike(b);
            requireAct1(e.intent.actionKey == "boss_dario_suspend", "transition persists");
            endRound(b, 16);
            requireAct1(e.block == 0 && e.statusStacks(Status::Strength) == 0, "statement replaced");
        }
        for (int cycle = 0; cycle < 6; ++cycle) {
            const int str = std::min(4, cycle + 1);
            if (phaseTwo) {
                requireAct1(e.intent.actionKey == "boss_dario_audit" && e.intent.damage() == 5, "audit x3");
                endRound(b, 3 * (5 + std::min(4, cycle)));
            }
            const int block = phaseTwo ? 12 : 10;
            requireAct1(e.intent.actionKey == (phaseTwo ? "boss_dario_armor" : "boss_dario_statement") &&
                        e.intent.block() == block, "Dario defense");
            endRound(b, 0);
            requireAct1(e.block == block && e.statusStacks(Status::Strength) == str, "Dario strength capped at 4");
            requireAct1(e.intent.damage() == (phaseTwo ? 20 : 15), "lockdown or eviction");
            endRound(b, (phaseTwo ? 20 : 15) + str);
            if (!phaseTwo) {
                requireAct1(e.intent.actionKey == "boss_dario_punch" && e.intent.damage() == 5, "punch x2");
                endRound(b, 2 * (5 + str));
            }
            const int base = phaseTwo ? 11 : 12;
            requireAct1(e.intent.damage() == base && e.intent.block() == 0, "weak attack does not grant block");
            const auto result = endRound(b, base + str);
            const auto acted = std::find_if(result.events.begin(), result.events.end(),
                                            [](const auto& ev) { return ev.type == Event::EnemyActed; });
            requireAct1(acted != result.events.end() && acted->flag && acted->value == base && acted->secondaryValue == 1,
                        "weak attack announcement");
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
            requireAct1(e.intent.label == label && e.intent.damage() == base, "single hit base");
            e.intent.actionKey.clear();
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
            requireAct1(announced.damage() == (boss ? 15 : 10), "announced normal attack");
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
                                    ev.value == announced.damage() && ev.detail.find(hint) != std::string::npos,
                                    "retained action and delayed label");
                        ++step;
                    }
                }
                requireAct1(step == 4, "poison, hint, action, next intent");
            }
            requireAct1(e.hp == half && e.intent.actionKey == key && e.intent.damage() == (boss ? 16 : 17) &&
                        (!boss || (e.phase == 2 && e.intent.label == "终极封号令")), "half HP intent");
            endRound(b, 17); // 达里奥已有 1 算力，卫士基础伤害为 17。
        }
    }
}

using Offer = game::OfferKind;
using Camp = game::CampfireState;
constexpr auto chipId = "malicious_payload_chip";
constexpr auto upgradeId = "service:campfire_upgrade";
constexpr auto recycleId = "service:recycle_strike";

struct Stop {
    Kind kind;
    Merchant merchant = Merchant::None;
    int layer = 0;
    bool concealed = false;
};

struct Route {
    std::uint64_t seed;
    std::vector<int> ids;
};

// 只在指定站点之间穿插普通战。商人、精英与后续分支不一定在同一条路上。
Route findRoute(std::initializer_list<Stop> stops, std::uint64_t firstSeed = 1) {
    for (std::uint64_t seed = firstSeed; seed < firstSeed + 128; ++seed) {
        const auto nodes = game::buildAct1Map(seed);
        Route route{seed, {}};
        const auto visit = [&](auto&& self, int id, const Stop* stop) -> bool {
            const auto& n = nodes.at(id);
            if (n.kind == stop->kind && (stop->merchant == Merchant::None || n.merchant == stop->merchant) &&
                (!stop->layer || n.layer == stop->layer) && (!stop->concealed || n.concealed)) {
                ++stop;
            } else if (n.kind != Kind::Combat) {
                return false;
            }
            route.ids.push_back(id);
            if (stop == stops.end()) return true;
            for (int next : n.nextNodes) if (self(self, next, stop)) return true;
            route.ids.pop_back();
            return false;
        };
        for (const auto& n : nodes) {
            if (n.layer != 1) break;
            if (visit(visit, n.id, stops.begin())) return route;
        }
    }
    throw std::runtime_error("No seeded route through requested Act 1 stops");
}

const game::MapNode& nextNode(const Run& run, const Route& route) {
    return run.nodes().at(route.ids.at(run.visitedPath().size()));
}

void clearBattle(Run& run, int node) {
    auto* b = run.enterNode(node);
    requireAct1(b != nullptr, "enter battle");
    for (const auto& e : b->enemies()) {
        b->enqueueBottom(std::make_unique<game::DamageAction>(1, e.id, e.maxHp, true));
    }
    requireAct1(b->submitEndTurn({1}).ok, "resolve queued lethal damage");
    requireAct1(b->phase() == game::BattlePhase::Victory && run.finishActiveBattle(), "settle victory");
    requireAct1(run.skipReward(), "skip reward");
}

void clearOrdinaryBattles(Run& run, const Route& route) {
    while (nextNode(run, route).kind == Kind::Combat) {
        const int gold = run.gold();
        clearBattle(run, nextNode(run, route).id);
        requireAct1(run.gold() == gold + 20 && !run.lastRewardRelicId(), "ordinary battle pays 20 gold");
    }
}

void reachStation(Run& run, const Route& route) {
    clearOrdinaryBattles(run, route);
    const auto& node = nextNode(run, route);
    const auto phase = node.kind == Kind::Campfire ? game::RunPhase::AtCampfire : game::RunPhase::AtSupplyVault;
    requireAct1(run.enterNodeStationOrBattle(node.id) && run.phase() == phase && run.activeStation() &&
                run.activeStation()->primaryMerchant == node.merchant, "enter planned station");
}

void clearElite(Run& run, const Route& route) {
    clearOrdinaryBattles(run, route);
    const auto& node = nextNode(run, route);
    requireAct1(node.kind == Kind::Elite, "next battle is an elite");
    clearBattle(run, node.id);
}

// 五张牌每回合都能抽齐：先叠盾再反冲，不依赖洗牌顺序或所选路线的敌人。
const std::vector<std::string> sessionDeck{
    "reverse_proxy+", "shallow_thinking", "compute_recoil+", "compute_recoil+", "compute_recoil+",
};

void autoWinSessionBattle(session::LocalGameSession& sess) {
    auto snap = sess.snapshot();
    for (int turn = 0; turn < 10 && snap.battlePhase == game::BattlePhase::PlayerTurn; ++turn) {
        for (const auto& id : sessionDeck) {
            const auto card = std::find_if(snap.hand.begin(), snap.hand.end(), [&](const auto& c) { return c.definitionId == id; });
            requireAct1(card != snap.hand.end() && card->affordable, "expected shield deck card");
            std::optional<game::ActorId> target;
            if (game::requiresExplicitTarget(card->target)) {
                const auto enemy = std::find_if(snap.enemies.begin(), snap.enemies.end(), [](const auto& e) { return e.alive(); });
                requireAct1(enemy != snap.enemies.end(), "live target for recoil");
                target = enemy->id;
            }
            snap = submitChecked(sess, session::PlayCard{card->uid, target});
            if (snap.battlePhase != game::BattlePhase::PlayerTurn) break;
        }
        if (snap.battlePhase == game::BattlePhase::PlayerTurn) snap = submitChecked(sess, session::EndTurn{});
    }
    requireAct1(snap.battlePhase == game::BattlePhase::Victory, "expected battle victory");
}

const game::StationOffer& offerById(const Run& run, std::string_view id) {
    const auto& offers = run.activeStation()->offers;
    const auto it = std::find_if(offers.begin(), offers.end(), [&](const auto& o) { return o.offerId == id; });
    requireAct1(it != offers.end(), "missing offer");
    return *it;
}

void testAct1EconomyMerchantsAndVault() {
    // 保留本地会话的完整通关、重复请求拒绝与重新开始覆盖。
    const auto route = findRoute({{Kind::Campfire}, {Kind::Elite}, {Kind::SupplyVault},
                                  {Kind::Campfire, Merchant::None, 15}, {Kind::Boss}});
    const auto nodes = game::buildAct1Map(route.seed);
    for (const auto hero : {Hero::BigFatFish, Hero::SmallFatFish}) {
        session::LocalGameSession sess;
        auto snap = submitChecked(sess, session::StartAdventure{hero, route.seed, sessionDeck});
        requireAct1(snap.gold == 0 && snap.relics.size() == 1 && snap.relics[0].id == game::characterProfile(hero).starterRelic, "starter");
        int gold = 0;
        for (int id : route.ids) {
            const auto& node = nodes.at(id);
            snap = submitChecked(sess, session::EnterNode{id});
            requireAct1(snap.mapNodes.at(id).inProgress && snap.mapNodes.at(id).kind == node.kind, "entered room revealed");
            if (node.kind == Kind::Campfire) {
                requireAct1(snap.station && snap.station->primaryMerchant == node.merchant, "camp merchant");
                submitChecked(sess, session::RestAtCampfire{}, snap.station->canRest);
                snap = submitChecked(sess, session::LeaveStation{});
                submitChecked(sess, session::EnterNode{id}, false);
            } else if (node.kind == Kind::SupplyVault) {
                requireAct1(snap.gold == gold && snap.station && snap.station->isVault && snap.station->freeRelicChoices.size() == 2,
                            "mandatory vault gift");
                submitChecked(sess, session::LeaveStation{}, false);
                submitChecked(sess, session::BuyOffer{"service:crystal_refine", 0}, false);
                submitChecked(sess, session::RestAtCampfire{}, false);
                const auto gift = snap.station->freeRelicChoices[0].id;
                snap = submitChecked(sess, session::ClaimFreeRelic{gift});
                requireAct1(snap.gold == gold && snap.newRelicsAcquired == 2 && snap.paidRelicsPurchased == 0, "free gift");
                submitChecked(sess, session::ClaimFreeRelic{gift}, false);
                snap = submitChecked(sess, session::LeaveStation{});
            } else {
                autoWinSessionBattle(sess);
                snap = submitChecked(sess, session::ContinueAfterBattle{});
                submitChecked(sess, session::ContinueAfterBattle{}, false);
                if (node.kind != Kind::Boss) {
                    const bool elite = node.kind == Kind::Elite;
                    const int reward = elite ? 35 : 20;
                    gold += reward;
                    requireAct1(snap.lastRewardGold == reward && snap.lastRewardRelic.has_value() == elite, "session battle rewards");
                    snap = submitChecked(sess, session::SkipReward{});
                }
            }
            requireAct1(snap.gold == gold && snap.goldEarnedTotal == gold && snap.completedNodes == node.layer &&
                        snap.mapNodes.at(id).completed && snap.visitedPath.at(node.row) == id, "settled room and cumulative gold");
            for (const auto& v : snap.mapNodes) {
                const bool adjacent = std::find(node.nextNodes.begin(), node.nextNodes.end(), v.id) != node.nextNodes.end();
                requireAct1(v.available == adjacent && (!adjacent || !v.missed), "only connected rooms selectable");
                if (v.layer <= node.layer) requireAct1(v.missed == !v.completed, "unvisited alternatives missed");
            }
        }
        requireAct1(snap.phase == game::RunPhase::Victory && snap.visitedPath == route.ids &&
                    snap.completedNodes == 16 && snap.elitesWon == 1, "session victory");
        snap = submitChecked(sess, session::RestartAdventure{route.seed + 1});
        requireAct1(snap.phase == game::RunPhase::ChoosingNode && snap.gold == 0 && snap.completedNodes == 0 &&
                    snap.relics.size() == 1 && snap.visitedPath.empty(), "restart cleared run");
    }

    const auto doubao = findRoute({{Kind::Campfire, Merchant::Doubao}});
    for (const auto hero : {Hero::BigFatFish, Hero::SmallFatFish}) {
        Run run({.character = hero, .seed = doubao.seed, .startingHp = 20});
        reachStation(run, doubao);
        requireAct1(run.activeStation()->offers.size() == 5 && offerById(run, "card:elastic_scaling").price == 40 &&
                    offerById(run, "card:concurrency_flood").price == 60 && offerById(run, "relic:bastion_host").price == 85 &&
                    offerById(run, upgradeId).price == 0, "Doubao prices");
        const int hp = run.hp();
        requireAct1(run.restAtCampfire().ok && run.hp() == hp + (hero == Hero::BigFatFish ? 24 : 21), "exact rest heal");
        requireAct1(!run.restAtCampfire().ok && !run.buyOffer(upgradeId, 4).ok, "rest excludes free upgrade");
        const int gold = run.gold();
        requireAct1(run.buyOffer("card:concurrency_flood").ok && run.gold() == gold - 60 &&
                    run.activeStation()->campfireState == Camp::Rested, "trade after rest");
        requireAct1(run.gold() < 85 && !run.buyOffer("relic:bastion_host").ok && run.gold() == gold - 60, "insufficient gold");
    }
    Run capped({.seed = doubao.seed, .startingHp = 50});
    reachStation(capped, doubao);
    requireAct1(capped.restAtCampfire().ok && capped.hp() == 80, "rest clamp");

    // 保留金币到首领前，逐种商品验证休整和免费升级前后的购买行为。
    const auto cat = findRoute({{Kind::Campfire, Merchant::CatGirl}, {Kind::SupplyVault}, {Kind::Campfire, Merchant::CatGirl, 15}});
    const auto dragon = findRoute({{Kind::Campfire}, {Kind::SupplyVault}, {Kind::Campfire, Merchant::WhiteDragon, 15}});
    for (const auto kind : {Offer::Card, Offer::BananaBox, Offer::RemoveCard, Offer::Relic}) {
        const auto& shops = kind == Offer::Relic ? dragon : cat;
        for (bool rest : {false, true}) {
            for (bool tradeFirst : {false, true}) {
                Run run({.character = Hero::SmallFatFish, .seed = shops.seed, .startingHp = 30});
                reachStation(run, shops);
                requireAct1(run.leaveStation().ok, "leave first camp");
                reachStation(run, shops);
                const auto gifts = run.activeStation()->freeRelicChoices;
                requireAct1(gifts.size() == 2 && run.claimFreeRelic(gifts.front()).ok && run.leaveStation().ok, "claim gift");
                reachStation(run, shops);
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
                                    run.masterDeck().back() == "data_poisoning", "remove class card");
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
    Run services({.character = Hero::SmallFatFish, .seed = cat.seed});
    reachStation(services, cat);
    requireAct1(services.eligibleDeckIndices(Offer::UpgradeCard).size() == services.masterDeck().size(), "all starters eligible");
    const auto* def = services.registry().find(services.masterDeck()[9]);
    requireAct1(def && services.buyOffer(upgradeId, 9).ok && services.masterDeck()[9] == def->upgradedId, "class upgrade");
    requireAct1(services.eligibleDeckIndices(Offer::UpgradeCard).size() == 9 &&
                services.eligibleDeckIndices(Offer::RemoveCard).size() == 10, "upgraded card removable only");
    requireAct1(services.leaveStation().ok, "leave after upgrade");
    reachStation(services, cat);
    const auto gift = services.activeStation()->freeRelicChoices.at(0);
    const int gold = services.gold();
    requireAct1(services.claimFreeRelic(gift).ok && services.buyOffer(recycleId, 9).ok && services.gold() == gold - 75 &&
                services.masterDeck().back() == "data_poisoning", "recycle upgraded card at vault");
    requireAct1(services.leaveStation().ok, "leave vault");
    reachStation(services, cat);
    requireAct1(services.gold() >= 75 && services.cardRemovedCount() == 1 &&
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
    std::set<std::vector<std::string>> shelves;
    std::uint64_t nextSeed = 1;
    for (auto hero : {Hero::BigFatFish, Hero::SmallFatFish}) {
        for (int sample = 0; sample < 12; ++sample) {
            const auto route = findRoute({{Kind::Campfire, Merchant::CatGirl}}, nextSeed);
            nextSeed = route.seed + 1;
            std::vector<std::string> previous;
            for (int repeat = 0; repeat < 2; ++repeat) {
                Run run({.character = hero, .seed = route.seed});
                reachStation(run, route);
                const auto& station = *run.activeStation();
                requireAct1(station.primaryMerchant == Merchant::CatGirl && station.offers.size() == 7 &&
                            offerById(run, recycleId).price == 75 && offerById(run, "service:banana_box").price == 35,
                            "CatGirl services");
                const auto* box = &offerById(run, "service:banana_box");
                requireAct1(box->description == (hero == Hero::BigFatFish
                    ? "等概率获得热补丁、量化压缩或 KV 缓存复用 1 张"
                    : "等概率获得热补丁、幻觉诱导或注意力检索 1 张"), "role-specific banana description");
                std::vector<std::string> cards;
                for (const auto& o : station.offers) {
                    if (o.kind != Offer::Card) continue;
                    requireAct1(o.targetId != "api_limit_break", "no fixed rare card");
                    if (cards.size() >= 2) {
                        const auto* def = reg.find(o.targetId);
                        requireAct1(def && def->pool == (hero == Hero::BigFatFish
                            ? game::CardPool::BigFatFish : game::CardPool::SmallFatFish), "role-specific random shop card");
                    }
                    cards.push_back(o.targetId);
                }
                requireAct1(cards.size() == 4 && cards[0] == "elastic_scaling" && cards[1] == "concurrency_flood" &&
                            reg.find(cards[2])->rarity == game::CardRarity::Common && reg.find(cards[3])->rarity == game::CardRarity::Uncommon &&
                            std::set<std::string>(cards.begin(), cards.end()).size() == 4, "CatGirl card slots");
                shelves.insert(cards);
                const int gold = run.gold();
                requireAct1(run.buyOffer("service:banana_box").ok && run.gold() == gold - 35, "banana box");
                const auto& drawn = run.masterDeck().back();
                requireAct1(hero == Hero::BigFatFish
                    ? (drawn == "hot_patch" || drawn == "quantized_compression" || drawn == "kv_cache_reuse")
                    : (drawn == "hot_patch" || drawn == "hallucination_induction" || drawn == "attention_retrieval"),
                    "role-specific banana pool");
                cards.push_back(drawn);
                if (repeat) requireAct1(cards == previous, "same seed reproduces offers and box");
                previous = cards;
            }
        }
    }
    requireAct1(shelves.size() > 1, "seed variation in shop stock");

    // 独立推进战斗种子与奖励抽取，参考序列完全不生成地图、不访问商店。
    for (auto merchant : {Merchant::WhiteDragon, Merchant::Doubao, Merchant::CatGirl}) {
        const auto route = findRoute({{Kind::Campfire, merchant}, {Kind::Combat}}, 4096);
        Run run({.seed = route.seed});
        std::mt19937_64 expected(route.seed);
        reachStation(run, route);
        for (int i = 0; i < run.battlesWon(); ++i) {
            (void)expected();
            (void)game::drawRewards(Hero::BigFatFish, reg, expected,
                                    i == 0 ? game::RewardTier::FirstBattle : game::RewardTier::NormalBattle);
        }
        requireAct1(run.leaveStation().ok, "leave shop");
        const auto& node = nextNode(run, route);
        auto* b = run.enterNode(node.id);
        game::BattleEngine reference(reg, expected());
        reference.addPlayer({.name = "大肥鱼", .maxHp = 80, .maxEnergy = 3, .drawPerTurn = 5, .starterDeckIds = run.masterDeck()});
        Run::populateEncounter(reference, node.encounter);
        requireAct1(b && reference.startBattle().ok && b->rng() == reference.rng(), "map and shop preserve battle RNG");
        for (const auto& e : b->enemies()) b->enqueueBottom(std::make_unique<game::DamageAction>(1, e.id, 100));
        endRound(*b, 0);
        requireAct1(run.finishActiveBattle() && run.rewardChoices() == game::drawRewards(Hero::BigFatFish, reg, expected),
                    "map and shop preserve reward RNG");
    }
}

void testAct1RelicPoolsAndCompensation() {
    const auto ordinary = findRoute({{Kind::Campfire, Merchant::WhiteDragon}, {Kind::SupplyVault}});
    const auto elites = findRoute({{Kind::Campfire, Merchant::WhiteDragon}, {Kind::Elite}, {Kind::SupplyVault}, {Kind::Elite}});
    for (auto hero : {Hero::BigFatFish, Hero::SmallFatFish}) {
        const bool small = hero == Hero::SmallFatFish;
        // 占满共享池，让职业过滤成为三个来源能否产出芯片的唯一条件。
        for (bool elite : {false, true}) {
            const auto& route = elite ? elites : ordinary;
            Run run({.character = hero, .seed = route.seed});
            for (const auto& id : game::relicRewardPool()) if (id != chipId) requireAct1(run.addRelic(id), "fill shared pool");
            reachStation(run, route);
            const auto& shop = *run.activeStation();
            requireAct1(shop.primaryMerchant == Merchant::WhiteDragon && shop.offers.size() == (small ? 2u : 1u), "filtered shelf");
            if (small) requireAct1(offerById(run, "relic:malicious_payload_chip").price == 100, "chip price");
            requireAct1(run.leaveStation().ok, "leave WhiteDragon");
            if (elite) {
                clearElite(run, route);
                requireAct1(run.lastRewardGold() == (small ? 35 : 75) && run.hasRelic(chipId) == small &&
                            (small ? run.lastRewardRelicId() == chipId : !run.lastRewardRelicId()), "elite chip or +40");
            }
            clearOrdinaryBattles(run, route);
            const int before = run.gold();
            requireAct1(before == 20 * (run.battlesWon() - run.elitesWon()) + (elite ? (small ? 35 : 75) : 0),
                        "pre-vault earnings include elite compensation");
            reachStation(run, route);
            const auto& vault = *run.activeStation();
            if (small && !elite) {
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
    Run run({.character = Hero::SmallFatFish, .seed = elites.seed});
    reachStation(run, elites);
    requireAct1(run.activeStation()->offers.size() == 3, "two WhiteDragon relic slots plus upgrade");
    requireAct1(run.leaveStation().ok, "leave first camp");
    clearElite(run, elites);
    reachStation(run, elites);
    const auto gift = run.activeStation()->freeRelicChoices.at(0);
    requireAct1(run.claimFreeRelic(gift).ok, "claim second relic");
    const auto& offers = run.activeStation()->offers;
    const auto it = std::find_if(offers.begin(), offers.end(), [](const auto& o) { return o.kind == Offer::Relic; });
    requireAct1(it != offers.end() && run.buyOffer(it->offerId).ok && run.newRelicsAcquired() == Run::kMaxNewRelics &&
                run.availableRewardRelics().size() == 1 && run.leaveStation().ok, "relic cap before second elite");
    clearOrdinaryBattles(run, elites);
    const int before = run.gold();
    clearElite(run, elites);
    requireAct1(run.lastRewardGold() == 75 && run.gold() == before + 75 && !run.lastRewardRelicId() &&
                run.newRelicsAcquired() == 3 && run.availableRewardRelics().size() == 1, "capped elite compensates +40");
}

void testAct1ProtocolRoundTrip() {

    // Round-trip all new station Requests
    const std::vector<session::Request> reqs = {
        session::StartAdventure{Hero::SmallFatFish, 0x123456780000002aULL, std::nullopt},
        session::RestartAdventure{0xabcdef010000002aULL},
        session::ClaimFreeRelic{"bastion_host"},
        session::BuyOffer{"service:crystal_refine", 2},
        session::BuyOffer{"card:elastic_scaling", std::nullopt},
        session::RestAtCampfire{},
        session::LeaveStation{},
    };
    for (const auto& req : reqs) {
        net::RequestMessage msg{{7, 7, "adventure:42", 1}, req};
        const auto bytes = net::MessageCodec::encode(msg);
        const auto decoded = net::MessageCodec::decode(bytes);
        requireAct1(decoded && std::holds_alternative<net::RequestMessage>(*decoded), "request round-trip failed");
        requireAct1(std::get<net::RequestMessage>(*decoded).request.index() == req.index(), "request variant mismatch");
        requireAct1(net::MessageCodec::encode(*decoded) == bytes, "request payload round trip");
    }

    // Round-trip a populated Station snapshot from LocalGameSession
    session::LocalGameSession local;
    const auto route = findRoute({{.kind = Kind::Campfire, .merchant = Merchant::Doubao, .concealed = true}}, 555);
    const auto initial = submitChecked(local, session::StartAdventure{Hero::BigFatFish, route.seed, sessionDeck});
    requireAct1(initial.mapNodes.at(route.ids.back()).kind == Kind::Unknown, "hidden station before entry");
    for (int id : route.ids) {
        if (id == route.ids.back()) break;
        submitChecked(local, session::EnterNode{id});
        autoWinSessionBattle(local);
        submitChecked(local, session::ContinueAfterBattle{});
        submitChecked(local, session::SkipReward{});
    }
    const auto stationSnap = submitChecked(local, session::EnterNode{route.ids.back()});
    const auto& room = stationSnap.mapNodes.at(route.ids.back());
    requireAct1(stationSnap.station && room.kind == Kind::Campfire && room.merchant == Merchant::Doubao &&
                room.inProgress, "hidden station revealed on entry");
    net::UpdateMessage upd{99, {{99, 99, stationSnap.scopeId, 1}, true, session::SessionError::None, {}, stationSnap}};
    const auto decoded = net::MessageCodec::decode(net::MessageCodec::encode(upd));
    requireAct1(decoded && std::holds_alternative<net::UpdateMessage>(*decoded), "station snapshot decode failed");
    const auto& s = std::get<net::UpdateMessage>(*decoded).update.snapshot;
    requireAct1(s.seed == route.seed && s.gold == 20 * static_cast<int>(route.ids.size() - 1) &&
                sameMapViews(s, stationSnap) && s.visitedPath == stationSnap.visitedPath &&
                s.station.has_value() && s.station->offers.size() == 5, "map and station snapshot fields preserved");
    requireAct1(s.station->nodeId == route.ids.back() && s.station->primaryMerchant == Merchant::Doubao &&
                s.station->offers.size() == stationSnap.station->offers.size(), "Doubao station");
    for (std::size_t i = 0; i < s.station->offers.size(); ++i) {
        const auto& sent = stationSnap.station->offers[i];
        const auto& received = s.station->offers[i];
        requireAct1(received.offerId == sent.offerId && received.kind == sent.kind && received.targetId == sent.targetId &&
                    received.price == sent.price && received.remainingStock == sent.remainingStock && received.canBuy == sent.canBuy &&
                    received.eligibleDeckIndices == sent.eligibleDeckIndices, "offer round trip");
    }
    requireAct1(s.relics.size() == 1 && s.relics[0].id == "auto_backup", "relics preserved");
    const auto left = submitChecked(local, session::LeaveStation{});
    const auto& completed = left.mapNodes.at(room.id);
    requireAct1(completed.completed && !completed.inProgress && sameMapDescription(completed, room),
                "completed station stays revealed");
    const auto reset = submitChecked(local, session::RestartAdventure{route.seed});
    requireAct1(sameMapViews(initial, reset), "same-seed restart conceals rooms again");
}

} // namespace

int runAct1RulesTests(int& registered) {
    struct Test { const char* name; void (*run)(); };
    const Test tests[] = {
        {"act1MapTopologyAndRoutes", testAct1MapTopologyAndRoutes},
        {"act1MapState", testAct1MapState},
        {"act1NormalEnemyCycles", testAct1NormalEnemyCycles},
        {"act1SupporterWhiffAndTwins", testAct1SupporterWhiffAndTwins},
        {"act1ElitesAndBossThresholds", testAct1ElitesAndBossThresholds},
        {"act1MultiHitRetaliation", testAct1MultiHitRetaliation},
        {"act1EnemyTurnPoisonDelaysPhaseTransition", testAct1EnemyTurnPoisonDelaysPhaseTransition},
        {"act1EconomyMerchantsAndVault", testAct1EconomyMerchantsAndVault},
        {"act1ShopSeedsAndRewards", testAct1ShopSeedsAndRewards},
        {"act1RelicPoolsAndCompensation", testAct1RelicPoolsAndCompensation},
        {"act1ProtocolRoundTrip", testAct1ProtocolRoundTrip},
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
