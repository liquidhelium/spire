#include "spire/game/battle/Action.hpp"
#include "spire/game/run/Adventure.hpp"
#include "scenes/DebugBattleConfig.hpp"
#include "spire/game/battle/BattleEngine.hpp"
#include "spire/game/battle/BattleEvent.hpp"
#include "spire/game/battle/Card.hpp"
#include "spire/game/battle/Combatant.hpp"
#include "spire/game/battle/Relic.hpp"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <set>
#include <array>
#include <iostream>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

using namespace spire::game;

void check(bool condition, const char* expr, int line) {
    if (!condition) {
        std::ostringstream oss;
        oss << "Assertion failed at line " << line << ": " << expr;
        throw std::runtime_error(oss.str());
    }
}

#define TEST_CHECK(cond) check((cond), #cond, __LINE__)

const CardInstance* findFirstCardInHand(const PlayerState& player, std::string_view defId) {
    for (const auto& card : player.deck.hand()) {
        if (card.def && card.def->id == defId) {
            return &card;
        }
    }
    return nullptr;
}

std::vector<std::string> starterTenCards() {
    return {"strike", "strike", "strike", "strike", "strike",
            "defend", "defend", "defend", "defend", "defend"};
}

int countEventType(const std::vector<BattleEvent>& events, BattleEventType type) {
    int count = 0;
    for (const auto& event : events) {
        if (event.type == type) {
            ++count;
        }
    }
    return count;
}

void testStarterStrikeAndDefendFlow() {
    const auto registry = CardRegistry::createCoreRegistry();
    BattleEngine engine(registry, 42ULL);

    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "Ironclad",
        .maxHp = 80,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = starterTenCards(),
        .passive = nullptr,
        .relics = {},
    });
    const ActorId e1 = engine.addEnemy(EnemySetup{
        .name = "Cultist",
        .maxHp = 30,
        .ai = std::make_unique<BasicAttackEnemyAI>(7),
    });

    const auto startRes = engine.startBattle();
    TEST_CHECK(startRes.ok);
    TEST_CHECK(engine.phase() == BattlePhase::PlayerTurn);
    TEST_CHECK(engine.round() == 1);

    const auto* player = engine.findPlayer(p1);
    const auto* enemy = engine.findEnemy(e1);
    TEST_CHECK(player != nullptr && enemy != nullptr);
    TEST_CHECK(player->energy == 3);
    TEST_CHECK(player->deck.hand().size() == 5);
    TEST_CHECK(player->deck.drawPile().size() == 5);
    TEST_CHECK(enemy->intent.label == "Attack");
    TEST_CHECK(enemy->intent.damage() == 7);

    const auto* strike = findFirstCardInHand(*player, "strike");
    const auto* defend = findFirstCardInHand(*player, "defend");
    TEST_CHECK(strike != nullptr && defend != nullptr);

    const CardInstanceId strikeUid = strike->uid;
    const CardInstanceId defendUid = defend->uid;

    const auto playStrike = engine.submitPlayCard({p1, strikeUid, e1});
    TEST_CHECK(playStrike.ok);
    TEST_CHECK(enemy->hp == 24);
    TEST_CHECK(player->energy == 2);
    TEST_CHECK(player->deck.hand().size() == 4);
    TEST_CHECK(player->deck.discardPile().size() == 1);

    const auto playDefend = engine.submitPlayCard({p1, defendUid, std::nullopt});
    TEST_CHECK(playDefend.ok);
    TEST_CHECK(player->block == 5);
    TEST_CHECK(player->energy == 1);
    TEST_CHECK(player->deck.discardPile().size() == 2);

    const auto endRes = engine.submitEndTurn({p1});
    TEST_CHECK(endRes.ok);
    TEST_CHECK(engine.phase() == BattlePhase::PlayerTurn);
    TEST_CHECK(engine.round() == 2);
    // Enemy hit for 7: 5 absorbed by Block, 2 HP lost. Next player turn resets Block to 0.
    TEST_CHECK(player->hp == 78);
    TEST_CHECK(player->block == 0);
    TEST_CHECK(player->energy == 3);
    TEST_CHECK(player->deck.hand().size() == 5);
    TEST_CHECK(player->deck.drawPile().empty());
    TEST_CHECK(player->deck.discardPile().size() == 5);
}

void testDrawDiscardReshuffleAndEmptyPiles() {
    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "draw_three",
        .name = "Skim",
        .description = "Draw 3 cards.",
        .type = CardType::Skill,
        .target = TargetType::None,
        .cost = 0,
        .exhausts = false,
        .effects = {std::make_shared<DrawCardEffect>(3)},
    });

    BattleEngine engine(registry, 100ULL);
    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "Tester",
        .maxHp = 50,
        .maxEnergy = 3,
        .drawPerTurn = 4,
        .starterDeckIds = {"draw_three", "strike", "defend", "strike", "defend"},
        .passive = nullptr,
        .relics = {},
    });
    engine.addEnemy(EnemySetup{
        .name = "Dummy",
        .maxHp = 100,
        .ai = std::make_unique<BasicAttackEnemyAI>(1),
    });

    TEST_CHECK(engine.startBattle().ok);
    auto* player = engine.findPlayer(p1);
    TEST_CHECK(player->deck.hand().size() == 4);
    TEST_CHECK(player->deck.drawPile().size() == 1);

    // End Turn 1 to discard 4 cards into discard pile.
    TEST_CHECK(engine.submitEndTurn({p1}).ok);
    // Round 2 draws 4: 1 from draw pile, then reshuffles 4 from discard pile and draws remaining 3.
    TEST_CHECK(player->deck.hand().size() == 4);
    TEST_CHECK(player->deck.drawPile().size() == 1);
    TEST_CHECK(player->deck.discardPile().empty());
    TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::DeckShuffled) == 1);

    // If draw_three is in hand, play it; drawing 3 when only 1 card remains stops cleanly at 5 hand cards.
    if (const auto* drawCard = findFirstCardInHand(*player, "draw_three")) {
        const auto res = engine.submitPlayCard({p1, drawCard->uid, std::nullopt});
        TEST_CHECK(res.ok);
        TEST_CHECK(player->deck.hand().size() == 4); // 4 - 1 played + 1 drawn = 4, then both piles empty!
        TEST_CHECK(player->deck.drawPile().empty());
        TEST_CHECK(player->deck.discardPile().size() == 1); // draw_three moves to discard after its effects resolve.
    }
    // Note: if draw_three was the 1 card remaining in drawPile, reshuffle happens when drawing it; either way verify no crash when both piles empty.
    Deck emptyDeck;
    std::mt19937_64 rng(7ULL);
    const DrawStepResult emptyStep = emptyDeck.drawOne(rng);
    TEST_CHECK(emptyStep.outcome == DrawOutcome::BothPilesEmpty);
    TEST_CHECK(!emptyStep.reshuffled);
    TEST_CHECK(!emptyStep.card.has_value());
}

void testHandSizeLimitTen() {
    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "draw_eight",
        .name = "Overdraw",
        .description = "Draw 8 cards.",
        .type = CardType::Skill,
        .target = TargetType::None,
        .cost = 0,
        .exhausts = false,
        .effects = {std::make_shared<DrawCardEffect>(8)},
    });

    std::vector<std::string> deckIds = {"draw_eight"};
    for (int i = 0; i < 14; ++i) {
        deckIds.push_back("strike");
    }

    BattleEngine engine(registry, 11ULL);
    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "Scholar",
        .maxHp = 60,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = deckIds,
        .passive = nullptr,
        .relics = {},
    });
    engine.addEnemy(EnemySetup{
        .name = "Dummy",
        .maxHp = 100,
        .ai = std::make_unique<BasicAttackEnemyAI>(0),
    });

    TEST_CHECK(engine.startBattle().ok);
    const auto* player = engine.findPlayer(p1);
    // Guarantee draw_eight is in hand by testing direct DrawCardAction if needed, or checking hand.
    if (const auto* card = findFirstCardInHand(*player, "draw_eight")) {
        const auto res = engine.submitPlayCard({p1, card->uid, std::nullopt});
        TEST_CHECK(res.ok);
    } else {
        engine.enqueueBottom(std::make_unique<DrawCardAction>(p1, 8));
        // Trigger queue drain via a card play.
        TEST_CHECK(engine.submitPlayCard({p1, player->deck.hand().front().uid, engine.enemies().front().id}).ok);
    }
    TEST_CHECK(player->deck.hand().size() == Deck::kMaxHandSize);
    TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::HandFull) >= 1);
    TEST_CHECK(!player->deck.drawPile().empty());
}

void testDeterministicSeedReplay() {
    const auto registry = CardRegistry::createCoreRegistry();
    auto runWithSeed = [&](std::uint64_t seed) {
        BattleEngine engine(registry, seed);
        const ActorId p1 = engine.addPlayer(PlayerSetup{
            .name = "Player",
            .maxHp = 70,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = starterTenCards(),
            .passive = nullptr,
            .relics = {},
        });
        const ActorId e1 = engine.addEnemy(EnemySetup{
            .name = "JawWorm",
            .maxHp = 40,
            .ai = std::make_unique<BasicAttackEnemyAI>(5),
        });
        TEST_CHECK(engine.startBattle().ok);
        std::vector<std::string> sequence;
        for (const auto& card : engine.findPlayer(p1)->deck.hand()) {
            sequence.push_back(card.def->id + "#" + std::to_string(card.uid));
        }
        const auto firstCard = engine.findPlayer(p1)->deck.hand().front();
        const auto target = firstCard.def->target == TargetType::SingleEnemy
                                ? std::optional<ActorId>(e1)
                                : std::nullopt;
        TEST_CHECK(engine.submitPlayCard({p1, firstCard.uid, target}).ok);
        TEST_CHECK(engine.submitEndTurn({p1}).ok);

        std::vector<std::string> logLines;
        for (const auto& ev : engine.eventLog()) {
            logLines.push_back(formatEvent(ev));
        }
        return std::pair{sequence, logLines};
    };

    const auto runA = runWithSeed(123456789ULL);
    const auto runB = runWithSeed(123456789ULL);
    const auto runC = runWithSeed(987654321ULL);

    TEST_CHECK(runA.first == runB.first);
    TEST_CHECK(runA.second == runB.second);
    TEST_CHECK(runA.first != runC.first);
}

void testCommandValidationDebugFeedback() {
    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "ally_shield",
        .name = "Cover",
        .description = "Give an ally 6 Block.",
        .type = CardType::Skill,
        .target = TargetType::SingleAlly,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<GainBlockEffect>(6, EffectTarget::CardTarget)},
    });

    BattleEngine engine(registry, 77ULL);
    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "P1",
        .maxHp = 50,
        .maxEnergy = 1,
        .drawPerTurn = 4,
        .starterDeckIds = {"strike", "defend", "ally_shield", "strike"},
        .passive = nullptr,
        .relics = {},
    });
    const ActorId p2 = engine.addPlayer(PlayerSetup{
        .name = "P2",
        .maxHp = 50,
        .maxEnergy = 3,
        .drawPerTurn = 2,
        .starterDeckIds = {"strike", "defend"},
        .passive = nullptr,
        .relics = {},
    });
    const ActorId e1 = engine.addEnemy(EnemySetup{
        .name = "Goblin1",
        .maxHp = 6,
        .ai = std::make_unique<BasicAttackEnemyAI>(4),
    });
    const ActorId e2 = engine.addEnemy(EnemySetup{
        .name = "Goblin2",
        .maxHp = 30,
        .ai = std::make_unique<BasicAttackEnemyAI>(4),
    });

    TEST_CHECK(engine.startBattle().ok);
    const auto* player1 = engine.findPlayer(p1);
    const auto* player2 = engine.findPlayer(p2);

    const auto* p1Strike = findFirstCardInHand(*player1, "strike");
    const auto* p1Defend = findFirstCardInHand(*player1, "defend");
    const auto* p1Cover = findFirstCardInHand(*player1, "ally_shield");
    const auto* p2Strike = findFirstCardInHand(*player2, "strike");
    TEST_CHECK(p1Strike && p1Defend && p1Cover && p2Strike);

    // 1. Missing target on SingleEnemy
    auto res = engine.submitPlayCard({p1, p1Strike->uid, std::nullopt});
    TEST_CHECK(!res.ok && res.error == CommandError::MissingTarget && !res.debugMessage.empty());
    TEST_CHECK(countEventType(res.events, BattleEventType::CommandRejected) == 1);

    // 2. Wrong team on SingleEnemy
    res = engine.submitPlayCard({p1, p1Strike->uid, p2});
    TEST_CHECK(!res.ok && res.error == CommandError::TargetWrongTeam);

    // 3. Wrong team on SingleAlly
    res = engine.submitPlayCard({p1, p1Cover->uid, e2});
    TEST_CHECK(!res.ok && res.error == CommandError::TargetWrongTeam);

    // 4. Unexpected target on Self card
    res = engine.submitPlayCard({p1, p1Defend->uid, e2});
    TEST_CHECK(!res.ok && res.error == CommandError::UnexpectedTarget);

    // 5. Card owned by P2 played by P1
    res = engine.submitPlayCard({p1, p2Strike->uid, e2});
    TEST_CHECK(!res.ok && res.error == CommandError::CardNotOwnedByPlayer);

    // 6. Unknown card uid
    res = engine.submitPlayCard({p1, 999999ULL, e2});
    TEST_CHECK(!res.ok && res.error == CommandError::CardNotInHand);

    // Ensure energy untouched after all invalid commands
    TEST_CHECK(player1->energy == 1);

    // Kill e1 with P1's Strike (consumes P1's 1 energy)
    const CardInstanceId p1StrikeUid = p1Strike->uid;
    res = engine.submitPlayCard({p1, p1StrikeUid, e1});
    TEST_CHECK(res.ok && !engine.findEnemy(e1)->isAlive());

    // 7. NotEnoughEnergy on P1 (energy == 0)
    res = engine.submitPlayCard({p1, p1Defend->uid, std::nullopt});
    TEST_CHECK(!res.ok && res.error == CommandError::NotEnoughEnergy);
    TEST_CHECK(player1->energy == 0 && player1->deck.findInHand(p1Defend->uid) != nullptr);

    // 8. TargetDead on P2 targeting dead e1
    res = engine.submitPlayCard({p2, p2Strike->uid, e1});
    TEST_CHECK(!res.ok && res.error == CommandError::TargetDead);

    // 9. PlayerAlreadyEndedTurn
    TEST_CHECK(engine.submitEndTurn({p1}).ok);
    res = engine.submitPlayCard({p1, p1Defend->uid, std::nullopt});
    TEST_CHECK(!res.ok && res.error == CommandError::PlayerAlreadyEndedTurn);
}

void testPoisonAndRetainBlockRules() {
    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "poison_dart",
        .name = "Poison Dart",
        .description = "Apply 4 Poison.",
        .type = CardType::Skill,
        .target = TargetType::SingleEnemy,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<ApplyStatusEffect>(StatusType::Poison, 4, EffectTarget::CardTarget)},
    });
    registry.registerCard(CardDef{
        .id = "barricade_stance",
        .name = "Barricade",
        .description = "Gain RetainBlock and 5 Block.",
        .type = CardType::Power,
        .target = TargetType::Self,
        .cost = 1,
        .exhausts = true,
        .effects = {
            std::make_shared<ApplyStatusEffect>(StatusType::RetainBlock, 1, EffectTarget::Self),
            std::make_shared<GainBlockEffect>(5, EffectTarget::Self),
        },
    });
    registry.registerCard(CardDef{
        .id = "pierce_strike",
        .name = "Pierce Strike",
        .description = "Deal 5 piercing damage.",
        .type = CardType::Attack,
        .target = TargetType::SingleEnemy,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<DamageEffect>(5, EffectTarget::CardTarget, true)},
    });

    class GuardAndAttackAI final : public IEnemyAI {
    public:
        EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState&) override {
            const ActorId target = engine.players().front().id;
            return {"GuardAndStrike", AttackIntent{target, 3}};
        }
        void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override {
            engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, self.id, 10));
            IEnemyAI::enqueueIntentActions(engine, self, intent);
        }
    };

    BattleEngine engine(registry, 5ULL);
    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "Silent",
        .maxHp = 70,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = {"poison_dart", "barricade_stance", "defend", "pierce_strike"},
        .passive = nullptr,
        .relics = {},
    });
    const ActorId e1 = engine.addEnemy(EnemySetup{
        .name = "ArmoredBug",
        .maxHp = 30,
        .ai = std::make_unique<GuardAndAttackAI>(),
    });

    TEST_CHECK(engine.startBattle().ok);
    const auto* player = engine.findPlayer(p1);
    const auto* enemy = engine.findEnemy(e1);

    const auto* poisonCard = findFirstCardInHand(*player, "poison_dart");
    const auto* barricadeCard = findFirstCardInHand(*player, "barricade_stance");
    TEST_CHECK(poisonCard && barricadeCard);
    const auto barricadeUid = barricadeCard->uid;

    TEST_CHECK(engine.submitPlayCard({p1, poisonCard->uid, e1}).ok);
    TEST_CHECK(enemy->statusStacks(StatusType::Poison) == 4);

    TEST_CHECK(engine.submitPlayCard({p1, barricadeUid, std::nullopt}).ok);
    TEST_CHECK(player->statusStacks(StatusType::RetainBlock) == 1);
    TEST_CHECK(player->block == 5);
    TEST_CHECK(player->deck.exhaustPile().empty());

    // Give enemy 10 Block right now to verify Poison pierces Block at EnemyTurn start.
    engine.enqueueBottom(std::make_unique<GainBlockAction>(e1, e1, 10));
    TEST_CHECK(engine.submitPlayCard({p1, findFirstCardInHand(*player, "defend")->uid, std::nullopt}).ok);
    TEST_CHECK(player->block == 10);
    TEST_CHECK(enemy->block == 10);

    // End Turn -> Enemy Turn:
    // 1. ClearBlock clears enemy's 10 block -> Poison deals 4 piercing damage (30->26), decays to 3.
    // 2. Enemy gains 10 block and deals 3 damage to player (player block 10 -> 7).
    // 3. Round 2 PlayerTurn: player has RetainBlock, so 7 block stays!
    TEST_CHECK(engine.submitEndTurn({p1}).ok);
    TEST_CHECK(enemy->hp == 26);
    TEST_CHECK(enemy->statusStacks(StatusType::Poison) == 3);
    TEST_CHECK(player->hp == 70);
    TEST_CHECK(player->block == 7);

    // Piercing card check through normal command path: deal 5 piercing damage while enemy has 10 block.
    const auto* pierceCard = findFirstCardInHand(*player, "pierce_strike");
    TEST_CHECK(pierceCard != nullptr);
    TEST_CHECK(engine.submitPlayCard({p1, pierceCard->uid, e1}).ok);
    TEST_CHECK(enemy->block == 10);
    TEST_CHECK(enemy->hp == 21);
}

void testActionQueueTopVsBottomAndTriggerOrder() {
    class TracePassive final : public ICharacterPassive {
    public:
        explicit TracePassive(std::vector<std::string>& trace) : trace_(trace) {}
        std::string id() const override { return "trace_passive"; }
        void onTrigger(TriggerTiming timing, const BattleEvent&, BattleEngine& engine, ActorId ownerId) override {
            trace_.push_back(std::string("Passive:") + toString(timing));
            if (timing == TriggerTiming::OnBattleStart) {
                engine.enqueueBottom(std::make_unique<GainBlockAction>(ownerId, ownerId, 2));
            } else if (timing == TriggerTiming::OnCardPlayed) {
                // enqueueTop must run BEFORE the card's own enqueueBottom DamageAction!
                engine.enqueueTop(std::make_unique<GainBlockAction>(ownerId, ownerId, 3));
            }
        }
    private:
        std::vector<std::string>& trace_;
    };

    class TraceRelic final : public IRelic {
    public:
        TraceRelic(std::string id, std::vector<std::string>& trace)
            : id_(std::move(id)), trace_(trace) {}
        std::string id() const override { return id_; }
        std::string name() const override { return id_; }
        void onTrigger(TriggerTiming timing, const BattleEvent&, BattleEngine&, ActorId) override {
            trace_.push_back(id_ + ":" + toString(timing));
        }
    private:
        std::string id_;
        std::vector<std::string>& trace_;
    };

    class RecordingDamageEffect final : public IEffect {
    public:
        RecordingDamageEffect(int dmg, std::vector<std::string>& trace) : dmg_(dmg), trace_(trace) {}
        void enqueue(EffectContext& ctx) const override {
            class RecordAction final : public IAction {
            public:
                RecordAction(ActorId src, ActorId dst, int dmg, std::vector<std::string>& trace)
                    : src_(src), dst_(dst), dmg_(dmg), trace_(trace) {}
                std::string debugName() const override { return "RecordAction"; }
            private:
                void execute(BattleEngine& engine) override {
                    trace_.push_back("BottomCardDamage:" + std::to_string(engine.findPlayer(src_)->block));
                    engine.enqueueTop(std::make_unique<DamageAction>(src_, dst_, dmg_, false));
                }
                ActorId src_;
                ActorId dst_;
                int dmg_;
                std::vector<std::string>& trace_;
            };
            ctx.engine.enqueueBottom(std::make_unique<RecordAction>(ctx.sourceId, *ctx.targetId, dmg_, trace_));
        }
        std::string describe() const override { return "Recording damage"; }
    private:
        int dmg_;
        std::vector<std::string>& trace_;
    };

    std::vector<std::string> trace;
    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "trace_strike",
        .name = "Trace Strike",
        .description = "Record block then deal 5 damage.",
        .type = CardType::Attack,
        .target = TargetType::SingleEnemy,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<RecordingDamageEffect>(5, trace)},
    });

    std::vector<std::unique_ptr<IRelic>> relics;
    relics.push_back(std::make_unique<TraceRelic>("RelicA", trace));
    relics.push_back(std::make_unique<TraceRelic>("RelicB", trace));

    BattleEngine engine(registry, 9ULL);
    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "Hero",
        .maxHp = 60,
        .maxEnergy = 3,
        .drawPerTurn = 1,
        .starterDeckIds = {"trace_strike"},
        .passive = std::make_unique<TracePassive>(trace),
        .relics = std::move(relics),
    });
    const ActorId e1 = engine.addEnemy(EnemySetup{
        .name = "Dummy",
        .maxHp = 30,
        .ai = std::make_unique<BasicAttackEnemyAI>(1),
    });

    TEST_CHECK(engine.startBattle().ok);
    // OnBattleStart should fire Passive -> RelicA -> RelicB and grant 2 block.
    TEST_CHECK(trace.size() >= 6);
    TEST_CHECK(trace[0] == "Passive:OnBattleStart");
    TEST_CHECK(trace[1] == "RelicA:OnBattleStart");
    TEST_CHECK(trace[2] == "RelicB:OnBattleStart");
    TEST_CHECK(engine.findPlayer(p1)->block == 2);

    trace.clear();
    const auto cardUid = engine.findPlayer(p1)->deck.hand().front().uid;
    TEST_CHECK(engine.submitPlayCard({p1, cardUid, e1}).ok);

    // OnCardPlayed triggers in order Passive -> RelicA -> RelicB, and Passive's enqueueTop GainBlock(3)
    // executes BEFORE BottomCardDamage (firing OnBlockGained, raising block to 5, then OnAfterDamageTaken).
    TEST_CHECK(trace.size() == 10);
    TEST_CHECK(trace[0] == "Passive:OnCardPlayed");
    TEST_CHECK(trace[1] == "RelicA:OnCardPlayed");
    TEST_CHECK(trace[2] == "RelicB:OnCardPlayed");
    TEST_CHECK(trace[3] == "Passive:OnBlockGained");
    TEST_CHECK(trace[4] == "RelicA:OnBlockGained");
    TEST_CHECK(trace[5] == "RelicB:OnBlockGained");
    TEST_CHECK(trace[6] == "BottomCardDamage:5");
    TEST_CHECK(trace[7] == "Passive:OnAfterDamageTaken");
    TEST_CHECK(trace[8] == "RelicA:OnAfterDamageTaken");
    TEST_CHECK(trace[9] == "RelicB:OnAfterDamageTaken");

    trace.clear();
    TEST_CHECK(engine.submitEndTurn({p1}).ok);
    TEST_CHECK(trace[0] == "Passive:OnTurnEnd");
    TEST_CHECK(trace[1] == "RelicA:OnTurnEnd");
    TEST_CHECK(trace[2] == "RelicB:OnTurnEnd");
}

void testReactiveEnemyIntentUpdate() {
    const auto registry = CardRegistry::createCoreRegistry();
    BattleEngine engine(registry, 3ULL);
    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "Hero",
        .maxHp = 80,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = {"strike", "strike", "strike", "strike", "strike"},
        .passive = nullptr,
        .relics = {},
    });
    const ActorId e1 = engine.addEnemy(EnemySetup{
        .name = "GremlinNob",
        .maxHp = 20,
        .ai = std::make_unique<ReactiveBruteAI>(4, 14, "LightPoke", "EnragedSmash"),
    });

    TEST_CHECK(engine.startBattle().ok);
    const auto* enemy = engine.findEnemy(e1);
    TEST_CHECK(enemy->intent.label == "LightPoke");
    TEST_CHECK(enemy->intent.damage() == 4);

    // First Strike: 20 -> 14 (> 50%), intent stays LightPoke.
    const auto* s1 = findFirstCardInHand(*engine.findPlayer(p1), "strike");
    auto res1 = engine.submitPlayCard({p1, s1->uid, e1});
    TEST_CHECK(res1.ok);
    TEST_CHECK(enemy->intent.label == "LightPoke");
    TEST_CHECK(countEventType(res1.events, BattleEventType::EnemyIntentUpdated) == 0);

    // Second Strike: 14 -> 8 (<= 50%), intent updates immediately in same turn!
    const auto* s2 = findFirstCardInHand(*engine.findPlayer(p1), "strike");
    auto res2 = engine.submitPlayCard({p1, s2->uid, e1});
    TEST_CHECK(res2.ok);
    TEST_CHECK(enemy->intent.label == "EnragedSmash");
    TEST_CHECK(enemy->intent.damage() == 14);
    TEST_CHECK(countEventType(res2.events, BattleEventType::EnemyIntentUpdated) == 1);

    // Ending turn executes the updated 14-damage EnragedSmash.
    TEST_CHECK(engine.submitEndTurn({p1}).ok);
    TEST_CHECK(engine.findPlayer(p1)->hp == 66);
}

void testTwoPlayerSyncCoopTurn() {
    const auto registry = CardRegistry::createCoreRegistry();
    BattleEngine engine(registry, 2026ULL);

    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "Player1",
        .maxHp = 70,
        .maxEnergy = 3,
        .drawPerTurn = 3,
        .starterDeckIds = {"strike", "strike", "defend", "defend"},
        .passive = nullptr,
        .relics = {},
    });
    const ActorId p2 = engine.addPlayer(PlayerSetup{
        .name = "Player2",
        .maxHp = 60,
        .maxEnergy = 3,
        .drawPerTurn = 3,
        .starterDeckIds = {"strike", "strike", "defend", "defend"},
        .passive = nullptr,
        .relics = {},
    });
    const ActorId boss = engine.addEnemy(EnemySetup{
        .name = "SlimeBoss",
        .maxHp = 30,
        .ai = std::make_unique<BasicAttackEnemyAI>(8),
    });

    TEST_CHECK(engine.startBattle().ok);
    const auto* player1 = engine.findPlayer(p1);
    const auto* player2 = engine.findPlayer(p2);
    const auto* enemy = engine.findEnemy(boss);
    TEST_CHECK(player1->deck.hand().size() == 3);
    TEST_CHECK(player2->deck.hand().size() == 3);

    // Interleaved plays: P1 plays Strike -> P2 plays Defend -> P1 ends turn -> P2 still plays Strike!
    const auto* p1Strike = findFirstCardInHand(*player1, "strike");
    const auto* p2Defend = findFirstCardInHand(*player2, "defend");
    const auto* p2Strike = findFirstCardInHand(*player2, "strike");
    TEST_CHECK(p1Strike && p2Defend && p2Strike);

    TEST_CHECK(engine.submitPlayCard({p1, p1Strike->uid, boss}).ok);
    TEST_CHECK(enemy->hp == 24);

    TEST_CHECK(engine.submitPlayCard({p2, p2Defend->uid, std::nullopt}).ok);
    TEST_CHECK(player2->block == 5);
    TEST_CHECK(player1->block == 0);

    // Only P1 ends turn: battle remains in Round 1 PlayerTurn!
    TEST_CHECK(engine.submitEndTurn({p1}).ok);
    TEST_CHECK(engine.phase() == BattlePhase::PlayerTurn);
    TEST_CHECK(engine.round() == 1);
    TEST_CHECK(player1->endedTurn);
    TEST_CHECK(!player2->endedTurn);
    TEST_CHECK(player1->deck.hand().empty());
    TEST_CHECK(player2->deck.hand().size() == 2);

    // P2 can still act before ending turn.
    TEST_CHECK(engine.submitPlayCard({p2, p2Strike->uid, boss}).ok);
    TEST_CHECK(enemy->hp == 18);

    // P2 ends turn -> Enemy acts against P1 (8 dmg) -> Round 2 starts for both players.
    TEST_CHECK(engine.submitEndTurn({p2}).ok);
    TEST_CHECK(engine.phase() == BattlePhase::PlayerTurn);
    TEST_CHECK(engine.round() == 2);
    TEST_CHECK(player1->hp == 62);
    TEST_CHECK(player2->hp == 60);
    TEST_CHECK(!player1->endedTurn && !player2->endedTurn);
    TEST_CHECK(player1->energy == 3 && player2->energy == 3);
    TEST_CHECK(player1->deck.hand().size() == 3);
    TEST_CHECK(player2->deck.hand().size() == 3);

    // Defeat the enemy across turns/cards to verify Victory state.
    for (int i = 0; i < 3; ++i) {
        if (const auto* s = findFirstCardInHand(*player1, "strike")) {
            TEST_CHECK(engine.submitPlayCard({p1, s->uid, boss}).ok);
        }
        if (engine.phase() == BattlePhase::Victory) {
            break;
        }
        if (const auto* s = findFirstCardInHand(*player2, "strike")) {
            TEST_CHECK(engine.submitPlayCard({p2, s->uid, boss}).ok);
        }
        if (engine.phase() == BattlePhase::Victory) {
            break;
        }
        if (engine.phase() == BattlePhase::PlayerTurn) {
            if (!player1->endedTurn) {
                TEST_CHECK(engine.submitEndTurn({p1}).ok);
            }
            if (engine.phase() == BattlePhase::PlayerTurn && !player2->endedTurn) {
                TEST_CHECK(engine.submitEndTurn({p2}).ok);
            }
        }
    }
    TEST_CHECK(engine.phase() == BattlePhase::Victory);
    TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::BattleEnded) == 1);
}

void testTwoPlayerTurnAdvancesWhenRemainingPlayerDiesMidPlay() {
    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "blood_pact",
        .name = "Blood Pact",
        .description = "Lose 2 HP.",
        .type = CardType::Skill,
        .target = TargetType::Self,
        .cost = 0,
        .exhausts = false,
        .effects = {std::make_shared<DamageEffect>(2, EffectTarget::Self, true)},
    });

    BattleEngine engine(registry, 314ULL);
    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "Survivor",
        .maxHp = 20,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = {"strike", "strike", "defend", "defend", "strike"},
        .passive = nullptr,
        .relics = {},
    });
    const ActorId p2 = engine.addPlayer(PlayerSetup{
        .name = "Martyr",
        .maxHp = 2,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = {"blood_pact", "defend"},
        .passive = nullptr,
        .relics = {},
    });
    const ActorId e1 = engine.addEnemy(EnemySetup{
        .name = "Cultist",
        .maxHp = 30,
        .ai = std::make_unique<BasicAttackEnemyAI>(5),
    });

    TEST_CHECK(engine.startBattle().ok);
    const auto* player1 = engine.findPlayer(p1);
    const auto* player2 = engine.findPlayer(p2);
    const auto* enemy = engine.findEnemy(e1);

    // P1 ends turn first; battle remains in Round 1 PlayerTurn while P2 is still alive and active.
    TEST_CHECK(engine.submitEndTurn({p1}).ok);
    TEST_CHECK(engine.phase() == BattlePhase::PlayerTurn);
    TEST_CHECK(engine.round() == 1);

    // P2 plays self-damage card and dies. Turn must advance automatically without deadlocking!
    const auto* bloodPact = findFirstCardInHand(*player2, "blood_pact");
    TEST_CHECK(bloodPact != nullptr);
    const auto res = engine.submitPlayCard({p2, bloodPact->uid, std::nullopt});
    TEST_CHECK(res.ok);
    TEST_CHECK(!player2->isAlive());
    TEST_CHECK(player1->isAlive());
    TEST_CHECK(countEventType(res.events, BattleEventType::EnemyActed) == 1);
    TEST_CHECK(player1->hp == 15);
    TEST_CHECK(engine.phase() == BattlePhase::PlayerTurn);
    TEST_CHECK(engine.round() == 2);
    TEST_CHECK(!player1->endedTurn);

    // P1 can play normally in Round 2.
    const auto* p1Strike = findFirstCardInHand(*player1, "strike");
    TEST_CHECK(p1Strike != nullptr);
    TEST_CHECK(engine.submitPlayCard({p1, p1Strike->uid, e1}).ok);
    TEST_CHECK(enemy->hp == 24);
}

void testBattleEndedEmittedAfterCardMovedOnLethalPlay() {
    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "iron_wave",
        .name = "Iron Wave",
        .description = "Deal 6 damage, then gain 4 Block.",
        .type = CardType::Attack,
        .target = TargetType::SingleEnemy,
        .cost = 1,
        .exhausts = false,
        .effects = {
            std::make_shared<DamageEffect>(6, EffectTarget::CardTarget, false),
            std::make_shared<GainBlockEffect>(4, EffectTarget::Self),
        },
    });
    registry.registerCard(CardDef{
        .id = "lethal_poison",
        .name = "Deadly Poison",
        .description = "Apply 5 Poison.",
        .type = CardType::Skill,
        .target = TargetType::SingleEnemy,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<ApplyStatusEffect>(StatusType::Poison, 5, EffectTarget::CardTarget)},
    });

    // Sub-case A: Lethal play card moves to discard BEFORE BattleEnded is emitted as final event.
    {
        BattleEngine engine(registry, 7ULL);
        const ActorId p1 = engine.addPlayer(PlayerSetup{
            .name = "Hero",
            .maxHp = 50,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"iron_wave"},
            .passive = nullptr,
            .relics = {},
        });
        const ActorId e1 = engine.addEnemy(EnemySetup{
            .name = "LastGoblin",
            .maxHp = 6,
            .ai = std::make_unique<BasicAttackEnemyAI>(4),
        });

        TEST_CHECK(engine.startBattle().ok);
        const auto* player = engine.findPlayer(p1);
        const auto* wave = findFirstCardInHand(*player, "iron_wave");
        TEST_CHECK(wave != nullptr);

        const auto res = engine.submitPlayCard({p1, wave->uid, e1});
        TEST_CHECK(res.ok);
        TEST_CHECK(engine.phase() == BattlePhase::Victory);
        TEST_CHECK(player->block == 0);
        TEST_CHECK(countEventType(res.events, BattleEventType::BlockGained) == 0);
        TEST_CHECK(player->deck.hand().empty());
        TEST_CHECK(player->deck.discardPile().size() == 1);
        TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::BattleEnded) == 1);
        TEST_CHECK(!res.events.empty());
        TEST_CHECK(res.events.back().type == BattleEventType::BattleEnded);

        int cardMovedIdx = -1;
        int battleEndedIdx = -1;
        for (std::size_t i = 0; i < res.events.size(); ++i) {
            if (res.events[i].type == BattleEventType::CardMoved) {
                cardMovedIdx = static_cast<int>(i);
            } else if (res.events[i].type == BattleEventType::BattleEnded) {
                battleEndedIdx = static_cast<int>(i);
            }
        }
        TEST_CHECK(cardMovedIdx >= 0 && battleEndedIdx > cardMovedIdx);
    }

    // Sub-case B: Poison kills last enemy during EnemyTurn; must end in Round 1 without advancing round.
    {
        BattleEngine engine(registry, 13ULL);
        const ActorId p1 = engine.addPlayer(PlayerSetup{
            .name = "小肥鱼",
            .maxHp = 50,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"lethal_poison"},
            .passive = nullptr,
            .relics = {},
        });
        const ActorId e1 = engine.addEnemy(EnemySetup{
            .name = "PoisonedSlime",
            .maxHp = 5,
            .ai = std::make_unique<BasicAttackEnemyAI>(9),
        });

        TEST_CHECK(engine.startBattle().ok);
        const auto* poison = findFirstCardInHand(*engine.findPlayer(p1), "lethal_poison");
        TEST_CHECK(poison != nullptr);
        TEST_CHECK(engine.submitPlayCard({p1, poison->uid, e1}).ok);

        const auto endRes = engine.submitEndTurn({p1});
        TEST_CHECK(endRes.ok);
        TEST_CHECK(engine.phase() == BattlePhase::Victory);
        TEST_CHECK(engine.round() == 1);
        TEST_CHECK(engine.findPlayer(p1)->hp == 50);
        TEST_CHECK(countEventType(endRes.events, BattleEventType::EnemyActed) == 0);
        TEST_CHECK(countEventType(endRes.events, BattleEventType::TurnStarted) == 1);
        TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::BattleEnded) == 1);
        TEST_CHECK(!endRes.events.empty() && endRes.events.back().type == BattleEventType::BattleEnded);
    }
}

void testAllyBlockPreservesSourceAndTarget() {
    struct BlockObservation {
        ActorId listenerOwner;
        ActorId sourceId;
        ActorId targetId;
        int value;
    };

    class BlockObserverRelic final : public IRelic {
    public:
        BlockObserverRelic(std::string id, std::vector<BlockObservation>& out)
            : id_(std::move(id)), out_(out) {}
        std::string id() const override { return id_; }
        std::string name() const override { return id_; }
        void onTrigger(TriggerTiming timing,
                       const BattleEvent& event,
                       BattleEngine&,
                       ActorId ownerId) override {
            if (timing == TriggerTiming::OnBlockGained) {
                out_.push_back(BlockObservation{ownerId, event.sourceId, event.targetId, event.value});
            }
        }
    private:
        std::string id_;
        std::vector<BlockObservation>& out_;
    };

    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "ally_shield",
        .name = "Cover",
        .description = "Give an ally 6 Block.",
        .type = CardType::Skill,
        .target = TargetType::SingleAlly,
        .cost = 1,
        .exhausts = false,
        .effects = {std::make_shared<GainBlockEffect>(6, EffectTarget::CardTarget)},
    });

    std::vector<BlockObservation> p1Observations;
    std::vector<BlockObservation> p2Observations;

    std::vector<std::unique_ptr<IRelic>> p1Relics;
    p1Relics.push_back(std::make_unique<BlockObserverRelic>("p1_obs", p1Observations));
    std::vector<std::unique_ptr<IRelic>> p2Relics;
    p2Relics.push_back(std::make_unique<BlockObserverRelic>("p2_obs", p2Observations));

    BattleEngine engine(registry, 99ULL);
    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "大肥鱼",
        .maxHp = 80,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = {"ally_shield"},
        .passive = nullptr,
        .relics = std::move(p1Relics),
    });
    const ActorId p2 = engine.addPlayer(PlayerSetup{
        .name = "小肥鱼",
        .maxHp = 70,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = {"strike"},
        .passive = nullptr,
        .relics = std::move(p2Relics),
    });
    engine.addEnemy(EnemySetup{
        .name = "Dummy",
        .maxHp = 30,
        .ai = std::make_unique<BasicAttackEnemyAI>(4),
    });

    TEST_CHECK(engine.startBattle().ok);
    const auto* cover = findFirstCardInHand(*engine.findPlayer(p1), "ally_shield");
    TEST_CHECK(cover != nullptr);

    const auto res = engine.submitPlayCard({p1, cover->uid, p2});
    TEST_CHECK(res.ok);
    TEST_CHECK(engine.findPlayer(p1)->block == 0);
    TEST_CHECK(engine.findPlayer(p2)->block == 6);

    int blockEvents = 0;
    for (const auto& ev : res.events) {
        if (ev.type == BattleEventType::BlockGained) {
            ++blockEvents;
            TEST_CHECK(ev.sourceId == p1);
            TEST_CHECK(ev.targetId == p2);
            TEST_CHECK(ev.value == 6);
        }
    }
    TEST_CHECK(blockEvents == 1);

    TEST_CHECK(p1Observations.size() == 1);
    TEST_CHECK(p1Observations[0].listenerOwner == p1);
    TEST_CHECK(p1Observations[0].sourceId == p1 && p1Observations[0].targetId == p2);

    TEST_CHECK(p2Observations.size() == 1);
    TEST_CHECK(p2Observations[0].listenerOwner == p2);
    TEST_CHECK(p2Observations[0].sourceId == p1 && p2Observations[0].targetId == p2);
}

void testDefeatOnLastPlayerSelfDamageAndTurnStartPoison() {
    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "blood_pact",
        .name = "Blood Pact",
        .description = "Lose 2 HP.",
        .type = CardType::Skill,
        .target = TargetType::Self,
        .cost = 0,
        .exhausts = false,
        .effects = {std::make_shared<DamageEffect>(2, EffectTarget::Self, true)},
    });

    // Sub-case A: Solo player dies to self-damage card; must end Defeat after CardMoved without EnemyTurn.
    {
        BattleEngine engine(registry, 21ULL);
        const ActorId p1 = engine.addPlayer(PlayerSetup{
            .name = "SoloHero",
            .maxHp = 2,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"blood_pact"},
            .passive = nullptr,
            .relics = {},
        });
        engine.addEnemy(EnemySetup{
            .name = "Cultist",
            .maxHp = 30,
            .ai = std::make_unique<BasicAttackEnemyAI>(5),
        });

        TEST_CHECK(engine.startBattle().ok);
        const auto* player = engine.findPlayer(p1);
        const auto* pact = findFirstCardInHand(*player, "blood_pact");
        TEST_CHECK(pact != nullptr);

        const auto res = engine.submitPlayCard({p1, pact->uid, std::nullopt});
        TEST_CHECK(res.ok);
        TEST_CHECK(engine.phase() == BattlePhase::Defeat);
        TEST_CHECK(player->deck.hand().empty());
        TEST_CHECK(player->deck.discardPile().size() == 1);
        TEST_CHECK(countEventType(res.events, BattleEventType::TurnStarted) == 0);
        TEST_CHECK(countEventType(res.events, BattleEventType::EnemyActed) == 0);
        TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::BattleEnded) == 1);
        TEST_CHECK(!res.events.empty() && res.events.back().type == BattleEventType::BattleEnded);
        TEST_CHECK(!res.events.back().flag);

        int cardMovedIdx = -1;
        int battleEndedIdx = -1;
        for (std::size_t i = 0; i < res.events.size(); ++i) {
            if (res.events[i].type == BattleEventType::CardMoved) {
                cardMovedIdx = static_cast<int>(i);
            } else if (res.events[i].type == BattleEventType::BattleEnded) {
                battleEndedIdx = static_cast<int>(i);
            }
        }
        TEST_CHECK(cardMovedIdx >= 0 && battleEndedIdx > cardMovedIdx);
    }

    // Sub-case B: Solo player dies to Poison at start of Round 2 PlayerTurn; Defeat unique at tail, no cards drawn.
    {
        class VenomSpitterAI final : public IEnemyAI {
        public:
            EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState&) override {
                return {"SpitVenom", DebuffIntent{engine.players().front().id, StatusType::Poison, 3}};
            }
        };

        BattleEngine engine(registry, 22ULL);
        const ActorId p1 = engine.addPlayer(PlayerSetup{
            .name = "PoisonedHero",
            .maxHp = 3,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"strike", "defend"},
            .passive = nullptr,
            .relics = {},
        });
        engine.addEnemy(EnemySetup{
            .name = "VenomSpitter",
            .maxHp = 30,
            .ai = std::make_unique<VenomSpitterAI>(),
        });

        TEST_CHECK(engine.startBattle().ok);
        const auto endRes = engine.submitEndTurn({p1});
        TEST_CHECK(endRes.ok);
        TEST_CHECK(engine.phase() == BattlePhase::Defeat);
        TEST_CHECK(!engine.findPlayer(p1)->isAlive());
        TEST_CHECK(engine.findPlayer(p1)->deck.hand().empty());
        TEST_CHECK(countEventType(endRes.events, BattleEventType::CardDrawn) == 0);
        TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::BattleEnded) == 1);
        TEST_CHECK(!endRes.events.empty() && endRes.events.back().type == BattleEventType::BattleEnded);
        TEST_CHECK(!endRes.events.back().flag);
    }
}

void testEndTurnHookLethalAndThornsEnemyTurnLethal() {
    const auto registry = CardRegistry::createCoreRegistry();

    // Sub-case A: OnTurnEnd relic kills last enemy; BattleEnded is final event & unique, no EnemyTurn starts.
    {
        class EndTurnBombRelic final : public IRelic {
        public:
            explicit EndTurnBombRelic(ActorId enemyId) : enemyId_(enemyId) {}
            std::string id() const override { return "end_turn_bomb"; }
            std::string name() const override { return "End Turn Bomb"; }
            void onTrigger(TriggerTiming timing, const BattleEvent&, BattleEngine& engine, ActorId ownerId) override {
                if (timing == TriggerTiming::OnTurnEnd) {
                    engine.enqueueBottom(std::make_unique<DamageAction>(ownerId, enemyId_, 6, false));
                }
            }
        private:
            ActorId enemyId_;
        };

        BattleEngine engine(registry, 31ULL);
        const ActorId e1 = engine.addEnemy(EnemySetup{
            .name = "FragileImp",
            .maxHp = 6,
            .ai = std::make_unique<BasicAttackEnemyAI>(9),
        });
        std::vector<std::unique_ptr<IRelic>> relics;
        relics.push_back(std::make_unique<EndTurnBombRelic>(e1));
        const ActorId p1 = engine.addPlayer(PlayerSetup{
            .name = "Bomber",
            .maxHp = 50,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"strike"},
            .passive = nullptr,
            .relics = std::move(relics),
        });

        TEST_CHECK(engine.startBattle().ok);
        const auto endRes = engine.submitEndTurn({p1});
        TEST_CHECK(endRes.ok);
        TEST_CHECK(engine.phase() == BattlePhase::Victory);
        TEST_CHECK(engine.round() == 1);
        TEST_CHECK(engine.findPlayer(p1)->deck.hand().size() == 1);
        TEST_CHECK(countEventType(endRes.events, BattleEventType::TurnStarted) == 0);
        TEST_CHECK(countEventType(endRes.events, BattleEventType::CardMoved) == 0);
        TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::BattleEnded) == 1);
        TEST_CHECK(!endRes.events.empty() && endRes.events.back().type == BattleEventType::BattleEnded);
        TEST_CHECK(endRes.events.back().flag);
    }

    // Sub-case B: Enemy attacks player with Thorns relic and dies during EnemyTurn; no extra TurnStarted.
    {
        class ThornsRelic final : public IRelic {
        public:
            std::string id() const override { return "thorns"; }
            std::string name() const override { return "Thorns"; }
            void onTrigger(TriggerTiming timing,
                           const BattleEvent& event,
                           BattleEngine& engine,
                           ActorId ownerId) override {
                if (timing == TriggerTiming::OnAfterDamageTaken &&
                    event.targetId == ownerId &&
                    event.sourceId != kInvalidActorId &&
                    event.sourceId != ownerId) {
                    engine.enqueueBottom(std::make_unique<DamageAction>(ownerId, event.sourceId, 10, false));
                }
            }
        };

        std::vector<std::unique_ptr<IRelic>> relics;
        relics.push_back(std::make_unique<ThornsRelic>());

        BattleEngine engine(registry, 32ULL);
        const ActorId p1 = engine.addPlayer(PlayerSetup{
            .name = "SpikyHero",
            .maxHp = 50,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"defend"},
            .passive = nullptr,
            .relics = std::move(relics),
        });
        engine.addEnemy(EnemySetup{
            .name = "GlassAttacker",
            .maxHp = 8,
            .ai = std::make_unique<BasicAttackEnemyAI>(4),
        });

        TEST_CHECK(engine.startBattle().ok);
        const auto endRes = engine.submitEndTurn({p1});
        TEST_CHECK(endRes.ok);
        TEST_CHECK(engine.phase() == BattlePhase::Victory);
        TEST_CHECK(engine.round() == 1);
        TEST_CHECK(engine.findPlayer(p1)->hp == 46);
        TEST_CHECK(countEventType(endRes.events, BattleEventType::EnemyActed) == 1);
        TEST_CHECK(countEventType(endRes.events, BattleEventType::TurnStarted) == 1);
        TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::BattleEnded) == 1);
        TEST_CHECK(!endRes.events.empty() && endRes.events.back().type == BattleEventType::BattleEnded);
        TEST_CHECK(endRes.events.back().flag);
    }
}

void testReentrancyRejectedDuringHook() {
    class ReentrantHookRelic final : public IRelic {
    public:
        ReentrantHookRelic(ActorId enemyId,
                           std::vector<CommandResult>& results)
            : enemyId_(enemyId), results_(results) {}
        std::string id() const override { return "reentrant_hook"; }
        std::string name() const override { return "Reentrant Hook"; }
        void onTrigger(TriggerTiming timing,
                       const BattleEvent& event,
                       BattleEngine& engine,
                       ActorId ownerId) override {
            if (timing == TriggerTiming::OnCardPlayed) {
                results_.push_back(engine.submitEndTurn({ownerId}));
                results_.push_back(engine.submitPlayCard({ownerId, event.cardUid, enemyId_}));
            }
        }
    private:
        ActorId enemyId_;
        std::vector<CommandResult>& results_;
    };

    const auto registry = CardRegistry::createCoreRegistry();
    std::vector<CommandResult> innerResults;

    BattleEngine engine(registry, 41ULL);
    const ActorId e1 = engine.addEnemy(EnemySetup{
        .name = "TargetDummy",
        .maxHp = 6,
        .ai = std::make_unique<BasicAttackEnemyAI>(5),
    });
    std::vector<std::unique_ptr<IRelic>> relics;
    relics.push_back(std::make_unique<ReentrantHookRelic>(e1, innerResults));
    const ActorId p1 = engine.addPlayer(PlayerSetup{
        .name = "Hero",
        .maxHp = 50,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = {"strike", "defend"},
        .passive = nullptr,
        .relics = std::move(relics),
    });

    TEST_CHECK(engine.startBattle().ok);
    const auto* strike = findFirstCardInHand(*engine.findPlayer(p1), "strike");
    TEST_CHECK(strike != nullptr);

    const auto res = engine.submitPlayCard({p1, strike->uid, e1});
    TEST_CHECK(res.ok);
    TEST_CHECK(innerResults.size() == 2);
    TEST_CHECK(!innerResults[0].ok && innerResults[0].error == CommandError::ReentrancyNotAllowed);
    TEST_CHECK(!innerResults[1].ok && innerResults[1].error == CommandError::ReentrancyNotAllowed);
    TEST_CHECK(engine.phase() == BattlePhase::Victory);
    TEST_CHECK(countEventType(engine.eventLog(), BattleEventType::BattleEnded) == 1);
    TEST_CHECK(!res.events.empty() && res.events.back().type == BattleEventType::BattleEnded);

    int cardMovedIdx = -1;
    int battleEndedIdx = -1;
    for (std::size_t i = 0; i < res.events.size(); ++i) {
        if (res.events[i].type == BattleEventType::CardMoved) {
            cardMovedIdx = static_cast<int>(i);
        } else if (res.events[i].type == BattleEventType::BattleEnded) {
            battleEndedIdx = static_cast<int>(i);
        }
    }
    TEST_CHECK(cardMovedIdx >= 0 && battleEndedIdx > cardMovedIdx);
}

// Small deterministic battles: all supplied cards start in hand. Store UIDs,
// never pointers into a hand across a mutating command.
std::size_t eventIndex(const std::vector<BattleEvent>& events, BattleEventType type, std::size_t start = 0) {
    for (std::size_t i = start; i < events.size(); ++i) {
        if (events[i].type == type) return i;
    }
    throw std::runtime_error(std::string("Missing event: ") + toString(type));
}

void equip(PlayerSetup& setup, const std::vector<std::string>& ids) {
    static const auto registry = RelicRegistry::createOfficialRegistry();
    for (const auto& id : ids) {
        auto relic = registry.create(id);
        TEST_CHECK(relic != nullptr);
        setup.relics.push_back(std::move(relic));
    }
}

struct Fight {
    CardRegistry registry = CardRegistry::createOfficialRegistry();
    BattleEngine engine{registry, 2718};
    ActorId owner;
    Fight(std::vector<std::string> deck, std::vector<int> enemyHp = {100}, int attack = 0,
          const std::vector<std::string>& relics = {}, int draw = 10) {
        PlayerSetup setup;
        setup.name = "大肥鱼";
        setup.drawPerTurn = draw;
        setup.starterDeckIds = std::move(deck);
        equip(setup, relics);
        owner = engine.addPlayer(std::move(setup));
        for (int hp : enemyHp) engine.addEnemy({"敌人", hp, std::make_unique<BasicAttackEnemyAI>(attack)});
        TEST_CHECK(engine.startBattle().ok);
    }
    PlayerState& hero() { return *engine.findPlayer(owner); }
    EnemyState& foe(std::size_t index = 0) { return *engine.findEnemy(engine.enemies().at(index).id); }
    CardInstanceId uid(std::string_view id) {
        const auto* card = findFirstCardInHand(hero(), id);
        TEST_CHECK(card != nullptr);
        return card->uid;
    }
    CommandResult play(const std::string& id, std::size_t index = 0) {
        const auto* def = registry.find(id);
        TEST_CHECK(def);
        const auto result = engine.submitPlayCard({owner, uid(id), def->target == TargetType::SingleEnemy
            ? std::optional<ActorId>(foe(index).id) : std::nullopt});
        TEST_CHECK(result.ok);
        return result;
    }
    std::string preview(const std::string& id) {
        return formatCardDescription(*registry.find(id), engine, owner, foe().id);
    }
    CommandResult end() {
        auto result = engine.submitEndTurn({owner});
        TEST_CHECK(result.ok);
        return result;
    }
    CommandResult select(CardInstanceId id) {
        auto result = engine.submitCardSelection({owner, id});
        TEST_CHECK(result.ok && !engine.pendingSelection());
        return result;
    }
};

int sentinelEntrance(const AdventureRun& run) {
    const auto& nodes = run.nodes();
    const auto sentinel = std::ranges::find_if(nodes, [](const MapNode& node) {
        return node.layer == 1 && node.encounter == EncounterKind::ComplianceSentinelSolo;
    });
    TEST_CHECK(sentinel != nodes.end());
    return sentinel->id;
}

void testAdventureRunBranchingRewardAndVictory() {
    // Cycle free block/draw cards before attacking so any generated route is playable.
    // Even with the reward there are only four non-cycling cards in a five-card hand.
    auto autoWinBattle = [](BattleEngine& engine) {
        const auto& player = engine.players().front();
        for (int turn = 0; turn < 30 && engine.phase() == BattlePhase::PlayerTurn; ++turn) {
            for (int i = 0; i < 7; ++i) {
                const auto* block = findFirstCardInHand(player, "shallow_thinking+");
                TEST_CHECK(block && engine.submitPlayCard({player.id, block->uid, std::nullopt}).ok);
            }
            while (engine.phase() == BattlePhase::PlayerTurn && player.energy > 0) {
                const auto* attack = findFirstCardInHand(player, "moe_sparse_activation+");
                if (!attack) break;
                const auto target = std::ranges::find_if(engine.enemies(), [](const auto& e) { return e.isAlive(); });
                TEST_CHECK(target != engine.enemies().end());
                TEST_CHECK(engine.submitPlayCard({player.id, attack->uid, target->id}).ok);
            }
            if (engine.phase() == BattlePhase::PlayerTurn) {
                TEST_CHECK(engine.submitEndTurn({player.id}).ok);
            }
        }
        TEST_CHECK(engine.phase() == BattlePhase::Victory);
    };

    AdventureConfig cfg;
    cfg.seed = 2026ULL;
    cfg.customStarterDeckIds.emplace(7, "shallow_thinking+");
    cfg.customStarterDeckIds->insert(cfg.customStarterDeckIds->end(), 3, "moe_sparse_activation+");
    AdventureRun run(cfg);
    TEST_CHECK(run.phase() == RunPhase::ChoosingNode);
    TEST_CHECK(run.hp() == 80 && run.masterDeck().size() == 10);
    const auto startNodes = run.availableNextNodes();
    TEST_CHECK(startNodes.size() >= 3 && startNodes.size() <= 5);
    for (const auto& node : run.nodes()) {
        TEST_CHECK(run.canEnterNode(node.id) == (node.layer == 1));
        TEST_CHECK((std::ranges::find(startNodes, node.id) != startNodes.end()) == (node.layer == 1));
    }
    const auto& sentinel = run.nodes().at(sentinelEntrance(run));
    TEST_CHECK(run.enterNode(sentinel.nextNodes.at(0)) == nullptr);
    BattleEngine* b0 = run.enterNode(sentinel.id);
    TEST_CHECK(b0 != nullptr && run.activeBattle() == b0);
    TEST_CHECK(run.phase() == RunPhase::InBattle);
    // Reject settling with a foreign/unrelated BattleEngine without mutating state.
    {
        const auto foreignRegistry = CardRegistry::createCoreRegistry();
        BattleEngine foreign(foreignRegistry, 1ULL);
        const ActorId fp = foreign.addPlayer(PlayerSetup{
            .name = "Foreign",
            .maxHp = 50,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"strike"},
            .passive = nullptr,
            .relics = {},
        });
        const ActorId fe = foreign.addEnemy(EnemySetup{
            .name = "ForeignDummy",
            .maxHp = 6,
            .ai = std::make_unique<BasicAttackEnemyAI>(1),
        });
        TEST_CHECK(foreign.startBattle().ok);
        TEST_CHECK(foreign.submitPlayCard({fp, foreign.findPlayer(fp)->deck.hand().front().uid, fe}).ok);
        TEST_CHECK(foreign.phase() == BattlePhase::Victory);
        TEST_CHECK(!run.finishBattle(foreign));
        TEST_CHECK(run.phase() == RunPhase::InBattle && run.activeBattle() == b0);
    }

    // Two unblocked hits leave room for the full heal even if the rest is flawless.
    TEST_CHECK(b0->enemies().front().intent.damage() == 10);
    TEST_CHECK(b0->submitEndTurn({b0->players().front().id}).ok);
    TEST_CHECK(b0->enemies().front().intent.damage() == 9);
    TEST_CHECK(b0->submitEndTurn({b0->players().front().id}).ok);
    TEST_CHECK(b0->players().front().hp == 61);
    TEST_CHECK(b0->enemies().front().maxHp == 42 && b0->enemies().front().intent.damage() == 12);
    autoWinBattle(*b0);
    const int hpAfterSentinel = b0->players().front().hp;
    int damageTaken = 0;
    for (const auto& e : b0->eventLog()) {
        if (e.type == BattleEventType::DamageDealt && e.targetId == b0->players().front().id)
            damageTaken += e.tertiaryValue;
    }
    TEST_CHECK(hpAfterSentinel == 80 - damageTaken + 4);
    TEST_CHECK(countEventType(b0->eventLog(), BattleEventType::RelicTriggered) == 1);
    const auto& heal = b0->eventLog()[eventIndex(b0->eventLog(), BattleEventType::RelicTriggered)];
    TEST_CHECK(heal.detail == "自动备份" && heal.value == 4 && heal.secondaryValue == hpAfterSentinel);
    TEST_CHECK(hpAfterSentinel < 80 && hpAfterSentinel > 0);

    TEST_CHECK(run.finishActiveBattle());
    TEST_CHECK(run.activeBattle() == nullptr);
    TEST_CHECK(run.phase() == RunPhase::ChoosingReward);
    TEST_CHECK(run.hp() == hpAfterSentinel);
    TEST_CHECK(run.rewardChoices().size() == 3);
    TEST_CHECK(run.rewardChoices()[0] != run.rewardChoices()[1]);
    TEST_CHECK(run.rewardChoices()[1] != run.rewardChoices()[2]);
    TEST_CHECK(run.rewardChoices()[0] != run.rewardChoices()[2]);

    // Out-of-range reward index must fail cleanly and still allow picking a valid choice afterwards.
    TEST_CHECK(!run.selectRewardCard(99));
    TEST_CHECK(run.phase() == RunPhase::ChoosingReward);

    // Picking a reward opens exactly the outgoing edges of the chosen entrance.
    const std::string pickedCard = run.rewardChoices()[0];
    TEST_CHECK(run.selectRewardCard(0));
    TEST_CHECK(run.phase() == RunPhase::ChoosingNode);
    TEST_CHECK(run.masterDeck().size() == 11);
    TEST_CHECK(run.masterDeck().back() == pickedCard);
    const auto branchNodes = run.availableNextNodes();
    TEST_CHECK(!branchNodes.empty() && branchNodes == sentinel.nextNodes);
    TEST_CHECK(!run.canEnterNode(sentinel.id));
    const auto& second = run.nodes().at(branchNodes.front());
    TEST_CHECK(second.layer == 2 && run.enterNode(second.nextNodes.at(0)) == nullptr);
    BattleEngine* b1 = run.enterNode(second.id);
    TEST_CHECK(b1 && b1->enemies().size() == 1);
    const auto checkOpeningEnemy = [](const MapNode& node, const EnemyState& enemy) {
        switch (node.encounter) {
        case EncounterKind::ComplianceSentinelSolo:
            TEST_CHECK(enemy.archetypeId == "compliance_sentinel" && enemy.maxHp == 42);
            break;
        case EncounterKind::CacheHermitCrabSolo:
            TEST_CHECK(enemy.archetypeId == "cache_hermit_crab" && enemy.maxHp == 44);
            break;
        case EncounterKind::RetryJellyfishSolo:
            TEST_CHECK(enemy.archetypeId == "retry_jellyfish" && enemy.maxHp == 41);
            break;
        default:
            TEST_CHECK(false);
        }
    };
    checkOpeningEnemy(second, b1->enemies().front());
    TEST_CHECK(b1->players().front().hp == hpAfterSentinel);
    // Verify the 11-card deck (including pickedCard) was loaded into Battle 2!
    const auto& d1 = b1->players().front().deck;
    TEST_CHECK(d1.hand().size() + d1.drawPile().size() == 11);
    bool foundPicked = false;
    for (const auto& c : d1.hand()) {
        if (c.def && c.def->id == pickedCard) {
            foundPicked = true;
        }
    }
    for (const auto& c : d1.drawPile()) {
        if (c.def && c.def->id == pickedCard) {
            foundPicked = true;
        }
    }
    TEST_CHECK(foundPicked);

    autoWinBattle(*b1);
    TEST_CHECK(run.finishActiveBattle());
    TEST_CHECK(run.phase() == RunPhase::ChoosingReward);
    TEST_CHECK(run.gold() == 40);
    TEST_CHECK(run.skipReward());
    TEST_CHECK(run.masterDeck().size() == 11);
    int battles = 2;
    std::vector<int> path{sentinel.id, second.id};
    for (int layer = 3; layer <= 16; ++layer) {
        const auto exits = run.availableNextNodes();
        TEST_CHECK(!exits.empty() && exits == run.nodes().at(path.back()).nextNodes);
        const auto& node = run.nodes().at(exits.front());
        TEST_CHECK(node.layer == layer && run.enterNodeStationOrBattle(node.id));
        path.push_back(node.id);
        TEST_CHECK((node.kind == MapNodeKind::SupplyVault) == (layer == 9));
        TEST_CHECK((node.kind == MapNodeKind::Boss) == (layer == 16));
        if (node.kind == MapNodeKind::SupplyVault || node.kind == MapNodeKind::Campfire) {
            TEST_CHECK(run.activeStation() && run.activeStation()->nodeId == node.id);
            if (node.kind == MapNodeKind::SupplyVault) {
                const auto& gifts = run.activeStation()->freeRelicChoices;
                TEST_CHECK(gifts.size() == std::min<std::size_t>(2, run.availableRewardRelics().size()));
                const auto gift = gifts.at(0);
                TEST_CHECK(run.claimFreeRelic(gift).ok && run.hasRelic(gift));
            } else if (run.canRestAtCampfire()) {
                TEST_CHECK(run.restAtCampfire().ok);
            }
            TEST_CHECK(run.leaveStation().ok);
        } else {
            TEST_CHECK(run.activeBattle() && run.isActiveNodeBoss() == (layer == 16));
            if (layer == 16) TEST_CHECK(node.encounter == EncounterKind::BossDario);
            autoWinBattle(*run.activeBattle());
            TEST_CHECK(run.finishActiveBattle());
            ++battles;
            if (layer != 16) TEST_CHECK(run.skipReward());
        }
        TEST_CHECK(run.visitedPath() == path && run.completedNodeCount() == layer && run.battlesWon() == battles);
    }
    TEST_CHECK(run.phase() == RunPhase::Victory && run.availableNextNodes().empty());

    // Exercise every alternative entrance and its actual onward route, including both other solo enemies.
    cfg.seed = 2027ULL;
    for (int entry : AdventureRun(cfg).availableNextNodes()) {
        AdventureRun alternate(cfg);
        const auto& start = alternate.nodes().at(entry);
        auto* first = alternate.enterNode(entry);
        TEST_CHECK(first && first->enemies().size() == 1);
        checkOpeningEnemy(start, first->enemies().front());
        autoWinBattle(*first);
        TEST_CHECK(alternate.finishActiveBattle() && alternate.skipReward());
        const auto next = alternate.availableNextNodes();
        TEST_CHECK(!next.empty() && next == start.nextNodes);
        const auto& other = alternate.nodes().at(next.back());
        auto* battle = alternate.enterNode(other.id);
        TEST_CHECK(other.layer == 2 && battle && battle->enemies().size() == 1);
        checkOpeningEnemy(other, battle->enemies().front());
        autoWinBattle(*battle);
        TEST_CHECK(alternate.finishActiveBattle() && alternate.skipReward());
        TEST_CHECK(alternate.availableNextNodes() == other.nextNodes && alternate.completedNodeCount() == 2);
    }
}

void testAdventureRunDefeatAndInvalidTransitions() {
    AdventureConfig cfg;
    cfg.startingHp = 5;
    cfg.seed = 999ULL;
    AdventureRun run(cfg);

    TEST_CHECK(!run.skipReward());
    TEST_CHECK(!run.selectRewardCard(0));

    const int entry = sentinelEntrance(run);
    BattleEngine* b0 = run.enterNode(entry);
    TEST_CHECK(b0 != nullptr);
    TEST_CHECK(b0->players().front().hp == 5 && b0->enemies().front().intent.damage() == 10);
    // Cannot finish battle while still in progress
    TEST_CHECK(!run.finishActiveBattle());
    // End turn without blocking -> sentinel deals 10 dmg -> Defeat!
    TEST_CHECK(b0->submitEndTurn({b0->players().front().id}).ok);
    TEST_CHECK(b0->phase() == BattlePhase::Defeat);

    TEST_CHECK(run.finishActiveBattle());
    TEST_CHECK(run.phase() == RunPhase::Defeat);
    TEST_CHECK(run.hp() == 0);
    TEST_CHECK(run.activeBattle() == nullptr);
    TEST_CHECK(run.availableNextNodes().empty());
    TEST_CHECK(run.enterNode(entry) == nullptr);
    TEST_CHECK(!run.selectRewardCard(0));
}

void testDamageModifierEdgeCasesAndOverflow() {
    Fight f({"compute_recoil+", "reasoning_burst+", "firewall"}, {100, 500});
    constexpr int limit = std::numeric_limits<int>::max();
    PlayerSetup clamped;
    clamped.maxHp = 0;
    clamped.startingHp = 5;
    BattleEngine empty(f.registry, 1);
    const auto* p = empty.findPlayer(empty.addPlayer(std::move(clamped)));
    TEST_CHECK(p->hp == 1 && p->maxHp == 1);
    f.hero().addStatus(StatusType::Strength, 2);
    f.play("compute_recoil+"); // zero base still benefits from Strength
    TEST_CHECK(f.foe().hp == 98);
    f.hero().addStatus(StatusType::Strength, limit);
    f.hero().addStatus(StatusType::Weak, 1);
    f.foe().addStatus(StatusType::Vulnerable, 1);
    TEST_CHECK(f.engine.previewDamage(f.owner, f.foe().id, 12, false, limit) == limit);
    TEST_CHECK(f.engine.previewDamage(f.owner, f.foe().id, 12, true, limit) == 12);
    f.foe().block = 10;
    f.engine.enqueueBottom(std::make_unique<DamageAction>(f.owner, f.foe().id, 5, DamageKind::Piercing));
    f.play("firewall");
    TEST_CHECK(f.foe().hp == 93 && f.foe().block == 10);
    const auto result = f.play("reasoning_burst+");
    TEST_CHECK(std::any_of(result.events.begin(), result.events.end(), [](const auto& e) {
        return e.type == BattleEventType::DamageDealt && e.value == std::numeric_limits<int>::max();
    }));
}

void testEndTurnChainedWeakAndTwoPlayerIndependentDecay() {
    auto registry = CardRegistry::createCoreRegistry();
    registry.registerCard(CardDef{
        .id = "self_weak",
        .name = "Self Weak",
        .description = "Apply 1 Weak to self.",
        .type = CardType::Skill,
        .target = TargetType::Self,
        .cost = 0,
        .exhausts = false,
        .effects = {std::make_shared<ApplyStatusEffect>(StatusType::Weak, 1, EffectTarget::Self)},
    });

    // Sub-case A: OnTurnEnd gains Block -> OnBlockGained enqueues 8-dmg attack.
    // Weak(1) must STILL apply to that chained attack (8 * 3/4 = 6 dmg), and decay to 0 AFTER!
    {
        class EndTurnBlockChainRelic final : public IRelic {
        public:
            explicit EndTurnBlockChainRelic(ActorId enemyId) : enemyId_(enemyId) {}
            std::string id() const override { return "end_turn_chain"; }
            std::string name() const override { return "End Turn Chain"; }
            void onTrigger(TriggerTiming timing,
                           const BattleEvent& event,
                           BattleEngine& engine,
                           ActorId ownerId) override {
                if (timing == TriggerTiming::OnTurnEnd) {
                    armed_ = true;
                    engine.enqueueBottom(std::make_unique<GainBlockAction>(ownerId, ownerId, 4));
                } else if (timing == TriggerTiming::OnBlockGained && armed_ && event.targetId == ownerId) {
                    armed_ = false;
                    engine.enqueueBottom(std::make_unique<DamageAction>(ownerId, enemyId_, 8, false));
                }
            }
        private:
            ActorId enemyId_;
            bool armed_ = false;
        };

        BattleEngine engine(registry, 71ULL);
        const ActorId e1 = engine.addEnemy(EnemySetup{
            .name = "Dummy",
            .maxHp = 30,
            .ai = std::make_unique<BasicAttackEnemyAI>(0),
        });
        std::vector<std::unique_ptr<IRelic>> relics;
        relics.push_back(std::make_unique<EndTurnBlockChainRelic>(e1));
        const ActorId p1 = engine.addPlayer(PlayerSetup{
            .name = "Hero",
            .maxHp = 50,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"self_weak"},
            .passive = nullptr,
            .relics = std::move(relics),
        });

        TEST_CHECK(engine.startBattle().ok);
        const auto* player = engine.findPlayer(p1);
        TEST_CHECK(engine.submitPlayCard({p1, findFirstCardInHand(*player, "self_weak")->uid, std::nullopt}).ok);
        TEST_CHECK(player->statusStacks(StatusType::Weak) == 1);

        TEST_CHECK(engine.submitEndTurn({p1}).ok);
        // Chained 8-dmg attack ran while Weak(1) was still active -> 6 dmg (30 -> 24), then Weak decayed to 0.
        TEST_CHECK(engine.findEnemy(e1)->hp == 24);
        TEST_CHECK(player->statusStacks(StatusType::Weak) == 0);
    }

    // Sub-case B: Two-player separate EndTurn decays only the player who ended turn.
    {
        BattleEngine engine(registry, 72ULL);
        const ActorId p1 = engine.addPlayer(PlayerSetup{
            .name = "P1",
            .maxHp = 50,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"self_weak", "strike"},
            .passive = nullptr,
            .relics = {},
        });
        const ActorId p2 = engine.addPlayer(PlayerSetup{
            .name = "P2",
            .maxHp = 50,
            .maxEnergy = 3,
            .drawPerTurn = 5,
            .starterDeckIds = {"self_weak", "strike"},
            .passive = nullptr,
            .relics = {},
        });
        engine.addEnemy(EnemySetup{
            .name = "Dummy",
            .maxHp = 50,
            .ai = std::make_unique<BasicAttackEnemyAI>(0),
        });

        TEST_CHECK(engine.startBattle().ok);
        const auto* player1 = engine.findPlayer(p1);
        const auto* player2 = engine.findPlayer(p2);
        TEST_CHECK(engine.submitPlayCard({p1, findFirstCardInHand(*player1, "self_weak")->uid, std::nullopt}).ok);
        TEST_CHECK(engine.submitPlayCard({p2, findFirstCardInHand(*player2, "self_weak")->uid, std::nullopt}).ok);
        TEST_CHECK(player1->statusStacks(StatusType::Weak) == 1);
        TEST_CHECK(player2->statusStacks(StatusType::Weak) == 1);

        // P1 ends turn -> only P1 decays Weak to 0; P2 still has Weak(1)!
        TEST_CHECK(engine.submitEndTurn({p1}).ok);
        TEST_CHECK(player1->statusStacks(StatusType::Weak) == 0);
        TEST_CHECK(player2->statusStacks(StatusType::Weak) == 1);

        // P2 ends turn -> P2 decays Weak to 0 and Round 2 begins.
        TEST_CHECK(engine.submitEndTurn({p2}).ok);
        TEST_CHECK(player2->statusStacks(StatusType::Weak) == 0);
        TEST_CHECK(engine.round() == 2);
    }
}

void testDynamicDamagePreviewMatchesActualDamage() {
    Fight f({"deep_thinking+", "hallucination_induction", "prompt_jailbreak", "token_strike", "concurrency_flood"}, {100, 100}, 8);
    f.hero().energy = 6;
    TEST_CHECK(f.preview("token_strike").find("造成 6 点伤害") != std::string::npos);
    f.play("deep_thinking+");
    f.play("prompt_jailbreak");
    f.play("hallucination_induction");
    TEST_CHECK(f.engine.previewDamage(f.owner, f.foe().id, 6) == 10);
    TEST_CHECK(f.engine.previewDamage(f.owner, f.foe(1).id, 6) == 7);
    TEST_CHECK(f.preview("concurrency_flood").find("6~9") != std::string::npos);
    const int hp = f.foe().hp;
    f.play("token_strike");
    TEST_CHECK(f.foe().hp == hp - 10);
    TEST_CHECK(f.engine.previewDamage(f.foe().id, f.owner, 8) == 6);
    f.end();
    TEST_CHECK(f.hero().hp == 66 && f.foe().statusStacks(StatusType::Weak) == 0);
    TEST_CHECK(f.foe().statusStacks(StatusType::Vulnerable) == 1);
    TEST_CHECK(f.hero().statusStacks(StatusType::Strength) == 2);
}

void testChineseCommandErrors() {
    for (int n = 0; n <= static_cast<int>(CommandError::InvalidSelection); ++n) {
        const std::string text = toDisplayName(static_cast<CommandError>(n));
        TEST_CHECK(!text.empty() && text != "未知错误");
        // All current labels consist entirely of UTF-8 Chinese glyphs/punctuation.
        TEST_CHECK(std::all_of(text.begin(), text.end(), [](unsigned char c) { return c >= 0x80; }));
    }
    TEST_CHECK(std::string(toString(CommandError::TargetDead)) == "TargetDead");
}

void testLocalizedBattleEvents() {
    auto registry = CardRegistry::createOfficialRegistry();
    const BattleEngine empty(registry, 7);
    BattleEngine battle(registry, 7);
    PlayerSetup hero;
    hero.name = "先锋";
    const auto player = battle.addPlayer(std::move(hero));
    EnemySetup foe;
    foe.name = "狂暴怪";
    const auto enemy = battle.addEnemy(std::move(foe));
    BattleEvent event;
    event.sourceId = player;
    event.targetId = enemy;
    event.type = BattleEventType::CardPlayed;
    event.cardDefId = "hallucination_induction";
    event.cardUid = 42;
    const auto played = formatEventDisplay(event, battle);
    for (const char* word : {"先锋", "狂暴怪", "幻觉诱导"}) TEST_CHECK(played.find(word) != std::string::npos);
    event.type = BattleEventType::StatusApplied;
    event.status = StatusType::Weak;
    event.value = 1;
    TEST_CHECK(formatEventDisplay(event, battle).find("1 层虚弱") != std::string::npos);
    event.type = BattleEventType::CardMoved;
    event.targetId = player;
    event.fromPile = PileType::Hand;
    event.toPile = PileType::Discard;
    TEST_CHECK(formatEventDisplay(event, battle).find("从手牌移至弃牌堆") != std::string::npos);
    TEST_CHECK(formatEvent(event).find("Hand->Discard") != std::string::npos);
    event.cardDefId = "missing_definition";
    const auto missing = formatEventDisplay(event, empty);
    TEST_CHECK(missing.find("未知角色#") != std::string::npos && missing.find("未知卡牌#42") != std::string::npos);
    event.type = BattleEventType::CommandRejected;
    event.error = CommandError::TargetDead;
    event.detail = "Target is already dead";
    TEST_CHECK(formatEventDisplay(event, battle) == "操作被拒绝：目标已阵亡");
    event.type = BattleEventType::EnemyActed;
    event.detail = "CustomHeavyAttack";
    event.flag = true;
    TEST_CHECK(formatEventDisplay(event, battle).find(event.detail) == std::string::npos);
    event.detail = "重击";
    const auto debug = formatEvent(event);
    TEST_CHECK(std::all_of(debug.begin(), debug.end(), [](unsigned char c) { return c < 0x80; }));
    TEST_CHECK(formatEventDisplay(event, battle).find("重击") != std::string::npos);
    for (auto type : {BattleEventType::PowerRemoved, BattleEventType::CardUpgraded, BattleEventType::CardCopied}) {
        event.type = type;
        TEST_CHECK(formatEventDisplay(event, empty).find("未知卡牌#42") != std::string::npos);
    }
}

void testLargeBruteHalfHpBoundary() {
    const auto registry = CardRegistry::createCoreRegistry();
    const BattleEngine battle(registry, 1);
    // Identical localized labels must not suppress the half-HP transition.
    ReactiveBruteAI ai(5, 12, "Smash", "Smash");
    EnemyState foe;
    for (int maxHp : {std::numeric_limits<int>::max(), std::numeric_limits<int>::max() - 1}) {
        foe.maxHp = maxHp;
        foe.hp = maxHp;
        foe.intent = ai.decideIntent(battle, foe);
        TEST_CHECK(foe.intent.damage() == 5 && !ai.refreshIntentOnStateChange(battle, foe));
        foe.hp = maxHp / 2 + 1;
        TEST_CHECK(ai.decideIntent(battle, foe).damage() == 5);
        TEST_CHECK(!ai.refreshIntentOnStateChange(battle, foe));
        foe.hp = maxHp / 2;
        TEST_CHECK(ai.decideIntent(battle, foe).damage() == 12);
        auto updated = ai.refreshIntentOnStateChange(battle, foe);
        TEST_CHECK(updated && updated->damage() == 12);
        foe.intent = std::move(*updated);
        TEST_CHECK(!ai.refreshIntentOnStateChange(battle, foe));
    }
}

void testOfficialCatalogAndCharacters() {
    const auto registry = CardRegistry::createOfficialRegistry();
    TEST_CHECK(registry.size() == 56 && !registry.find("strike") && !registry.find("defend"));
    TEST_CHECK(CardRegistry::createCoreRegistry().size() == 2);
    struct Expected { const char* id; const char* name; CardRarity rarity; CardPool pool; CardType type; int cost, plusCost; };
    using enum CardRarity;
    using enum CardPool;
    using enum CardType;
    const Expected expected[] = {
        {"prompt_jailbreak", "提示词越狱", Starter, BigFatFish, Attack, 2, 2},
        {"moe_sparse_activation", "MoE 稀疏激活", Common, BigFatFish, Attack, 1, 1},
        {"zero_cost_distillation", "零元蒸馏", Common, BigFatFish, Attack, 0, 0},
        {"compute_recoil", "算力反冲", Common, BigFatFish, Attack, 1, 0},
        {"deep_thinking", "深度思考", Rare, BigFatFish, Power, 2, 2},
        {"reasoning_burst", "思维链爆发", Uncommon, BigFatFish, Attack, 2, 2},
        {"reverse_proxy", "反向代理", Uncommon, BigFatFish, Skill, 2, 2},
        {"machine_redundancy", "多机冗余", Uncommon, BigFatFish, Skill, 2, 1},
        {"physical_disconnect", "物理拔线", Rare, BigFatFish, Attack, 3, 3},
        {"on_premise", "本地私有化", Rare, BigFatFish, Power, 3, 2},
        {"attention_retrieval", "注意力检索", Common, SmallFatFish, Attack, 1, 1},
        {"context_rollback", "上下文回溯", Common, SmallFatFish, Attack, 1, 1},
        {"data_poisoning", "数据投毒", Common, SmallFatFish, Attack, 1, 1},
        {"closed_source_collapse", "闭源崩塌", Uncommon, SmallFatFish, Attack, 1, 1},
        {"open_source_prosperity", "开源盛世", Common, SmallFatFish, Skill, 1, 1},
        {"open_source_fission", "开源裂变", Rare, SmallFatFish, Skill, 1, 1},
        {"continuous_finetuning", "持续微调", Uncommon, SmallFatFish, Power, 2, 1},
        {"weight_leak", "权重泄露", Rare, SmallFatFish, Skill, 2, 2},
        {"token_strike", "Token 冲击", Starter, Shared, Attack, 1, 1},
        {"firewall", "防火墙", Starter, Shared, Skill, 1, 1},
        {"shallow_thinking", "浅层思考", Starter, Shared, Skill, 0, 0},
        {"hallucination_induction", "幻觉诱导", Uncommon, SmallFatFish, Attack, 0, 0},
        {"elastic_scaling", "弹性扩容", Common, Shared, Skill, 1, 1},
        {"quantized_compression", "量化压缩", Common, BigFatFish, Skill, 1, 1},
        {"hot_patch", "热补丁", Common, Shared, Skill, 1, 1},
        {"concurrency_flood", "并发洪流", Uncommon, Shared, Attack, -1, -1},
        {"kv_cache_reuse", "KV 缓存复用", Uncommon, BigFatFish, Power, 0, 0},
        {"api_limit_break", "API 破限", Rare, Shared, Skill, 0, 0},
    };
    Fight sample({"firewall"});
    for (const auto& e : expected) {
        const auto* base = registry.find(e.id);
        TEST_CHECK(base && !base->upgraded && base->upgradedId == std::string(e.id) + "+");
        const auto* plus = registry.findUpgraded(*base);
        TEST_CHECK(plus && plus == registry.find(base->upgradedId) && plus->upgraded && !registry.findUpgraded(*plus));
        for (const auto* def : {base, plus}) {
            TEST_CHECK(def->name == std::string(e.name) + (def->upgraded ? "+" : ""));
            TEST_CHECK(def->artPath == std::string("cards/") + e.id + (def->upgraded ? "+" : "") + ".png");
            TEST_CHECK(def->pool == e.pool && def->rarity == e.rarity && def->type == e.type);
            TEST_CHECK((def->isXCost ? -1 : def->cost) == (def->upgraded ? e.plusCost : e.cost));
            TEST_CHECK(!def->effects.empty() && !def->description.empty());
            const auto preview = sample.preview(def->id);
            TEST_CHECK(!preview.empty());
            if (def->exhausts) {
                TEST_CHECK(def->description.find("量化（消耗）") != std::string::npos);
                TEST_CHECK(preview.find("量化（消耗）") != std::string::npos);
            }
        }
    }
    for (auto id : {CharacterId::BigFatFish, CharacterId::SmallFatFish}) {
        const bool big = id == CharacterId::BigFatFish;
        AdventureRun run({.character = id});
        const std::vector<std::string> deck = big
            ? std::vector<std::string>{"token_strike", "token_strike", "token_strike",
                "firewall", "firewall", "firewall", "firewall",
                "prompt_jailbreak", "compute_recoil", "moe_sparse_activation"}
            : std::vector<std::string>{"token_strike", "token_strike", "token_strike", "token_strike",
                "firewall", "firewall", "firewall", "shallow_thinking",
                "data_poisoning", "closed_source_collapse"};
        TEST_CHECK(run.masterDeck() == deck && run.maxHp() == (big ? 80 : 70));
        auto* battle = run.enterNode(run.availableNextNodes().at(0));
        TEST_CHECK(battle && battle->players().front().energy == 3 && battle->players().front().name == (big ? "大肥鱼" : "小肥鱼"));
        const auto pool = rewardPool(id, registry);
        std::set<std::string> unique;
        std::array<int, 3> counts{};
        for (const auto* card : pool) {
            TEST_CHECK(!card->upgraded && card->rarity != Starter);
            TEST_CHECK(unique.insert(card->id).second);
            ++counts[static_cast<std::size_t>(card->rarity) - 1];
        }
        for (const auto& e : expected) {
            const bool eligible = e.rarity != Starter && (e.pool == Shared || e.pool == (big ? BigFatFish : SmallFatFish));
            TEST_CHECK(unique.contains(e.id) == eligible);
        }
        TEST_CHECK(counts == (big ? std::array{6, 5, 4} : std::array{6, 4, 3}));
        std::mt19937_64 rng(2718);
        std::array<int, 3> first{};
        std::set<std::string> seen;
        for (int i = 0; i < 3000; ++i) {
            auto reward = drawRewards(id, registry, rng, RewardTier::EliteBattle);
            std::set<std::string> choices(reward.begin(), reward.end());
            TEST_CHECK(choices.size() == 3 && reward.size() == 3);
            for (const auto& key : choices) { TEST_CHECK(unique.contains(key)); seen.insert(key); }
            ++first[static_cast<std::size_t>(registry.find(reward.front())->rarity) - 1];
        }
        TEST_CHECK(seen == unique);
        TEST_CHECK(first[0] > 1500 && first[0] < 1800 && first[1] > 900 && first[1] < 1200 && first[2] > 220 && first[2] < 380);
    }
}

void testDirectOfficialEffects() {
    for (bool up : {false, true}) {
        const auto id = [up](std::string base) { return base + (up ? "+" : ""); };
        Fight attack({id("token_strike"), id("prompt_jailbreak"), id("data_poisoning"), id("hallucination_induction"), id("moe_sparse_activation"), id("physical_disconnect")});
        attack.hero().energy = 10;
        auto checkHit = [&](const char* key, int damage) {
            const int before = attack.foe().hp;
            attack.play(id(key));
            TEST_CHECK(before - attack.foe().hp == damage);
        };
        attack.foe().hp = attack.foe().maxHp = 300;
        checkHit("token_strike", up ? 9 : 6);
        checkHit("data_poisoning", up ? 6 : 5);
        TEST_CHECK(attack.foe().statusStacks(StatusType::Poison) == (up ? 4 : 3));
        checkHit("hallucination_induction", up ? 4 : 3);
        TEST_CHECK(attack.foe().statusStacks(StatusType::Weak) == (up ? 2 : 1));
        checkHit("physical_disconnect", up ? 39 : 30);
        TEST_CHECK(attack.foe().statusStacks(StatusType::Weak) == (up ? 4 : 2));
        TEST_CHECK(attack.hero().deck.exhaustPile().size() == 1);
        checkHit("prompt_jailbreak", up ? 10 : 8);
        TEST_CHECK(attack.foe().statusStacks(StatusType::Vulnerable) == (up ? 3 : 2));
        TEST_CHECK(attack.preview(id("moe_sparse_activation")).find(up ? "每次造成 6(基础4)" : "每次造成 7(基础5)") != std::string::npos);
        checkHit("moe_sparse_activation", up ? 18 : 14);

        Fight skills({id("firewall"), id("on_premise"), id("shallow_thinking"), id("elastic_scaling"),
                      id("api_limit_break"), id("open_source_prosperity"), id("attention_retrieval")}, {100, 100});
        skills.hero().energy = 10;
        for (int i = 0; i < 5; ++i) skills.hero().deck.addToDrawPile({static_cast<CardInstanceId>(50 + i), skills.owner, skills.registry.find("firewall"), {}});
        skills.play(id("firewall"));
        TEST_CHECK(skills.hero().block == (up ? 8 : 5));
        auto testDraw = [&](const char* key, int n) {
            const auto result = skills.play(id(key));
            TEST_CHECK(countEventType(result.events, BattleEventType::CardDrawn) == n);
        };
        testDraw("attention_retrieval", 1);
        TEST_CHECK(skills.foe().hp == (up ? 91 : 93));
        testDraw("shallow_thinking", 1);
        TEST_CHECK(skills.hero().block == (up ? 12 : 7));
        testDraw("elastic_scaling", 1);
        TEST_CHECK(skills.hero().block == (up ? 20 : 12));
        const int before = skills.hero().energy;
        testDraw("api_limit_break", up ? 2 : 1);
        TEST_CHECK(skills.hero().energy == before + 1);
        TEST_CHECK(skills.hero().deck.exhaustPile().size() == 1);
        skills.play(id("open_source_prosperity"));
        for (const auto& foe : skills.engine.enemies()) TEST_CHECK(foe.statusStacks(StatusType::Poison) == (up ? 5 : 3));
        skills.play(id("on_premise"));
        TEST_CHECK(skills.hero().deck.exhaustPile().size() == 1);
        skills.end();
        TEST_CHECK(skills.hero().block == (up ? 20 : 12));
    }
}

void testShieldDamageAndStrengthMultipliers() {
    Fight shield({"firewall", "firewall", "compute_recoil"}, {100});
    shield.play("firewall");
    shield.play("firewall");
    shield.play("compute_recoil");
    TEST_CHECK(shield.hero().energy == 0 && shield.hero().block == 10 && shield.foe().hp == 90);

    for (bool up : {false, true}) {
        const std::string suffix = up ? "+" : "";
        const auto recoil = "compute_recoil" + suffix, redundancy = "machine_redundancy" + suffix, burst = "reasoning_burst" + suffix;
        Fight f({recoil, redundancy, burst}, {200});
        f.hero().block = 5;
        f.hero().addStatus(StatusType::Strength, 3);
        f.hero().addStatus(StatusType::Weak, 1);
        f.foe().addStatus(StatusType::Vulnerable, 1);
        TEST_CHECK(f.preview(recoil).find("9(基础5)") != std::string::npos);
        f.play(redundancy);
        TEST_CHECK(f.hero().block == 10 && f.hero().energy == (up ? 2 : 1));
        TEST_CHECK(f.preview(recoil).find("13(基础10)") != std::string::npos);
        // Read block during resolution, not when the card is enqueued.
        f.engine.enqueueBottom(std::make_unique<GainBlockAction>(f.owner, f.owner, 3));
        f.play(recoil);
        TEST_CHECK(f.foe().hp == 182 && f.hero().energy == (up ? 2 : 0));
        f.hero().energy = 2;
        const int weakened = ((up ? 14 : 12) + 3 * (up ? 4 : 3)) * 3 / 4;
        const int dmg = weakened * 3 / 2;
        TEST_CHECK(f.preview(burst).find(std::to_string(dmg) + "(基础") != std::string::npos);
        f.play(burst);
        TEST_CHECK(f.foe().hp == 182 - dmg);
        Fight overflow({redundancy});
        overflow.hero().block = std::numeric_limits<int>::max() - 1;
        overflow.play(redundancy);
        TEST_CHECK(overflow.hero().block == std::numeric_limits<int>::max());
        Fight zero({redundancy});
        TEST_CHECK(countEventType(zero.play(redundancy).events, BattleEventType::BlockGained) == 0);
    }
}

void testPoisonConditionAndMultiplication() {
    Fight combo({"data_poisoning", "closed_source_collapse", "firewall"}, {100});
    combo.play("data_poisoning");
    combo.play("closed_source_collapse");
    combo.play("firewall");
    TEST_CHECK(combo.hero().energy == 0 && combo.hero().block == 5 && combo.foe().hp == 83);
    TEST_CHECK(combo.foe().statusStacks(StatusType::Poison) == 3);

    for (bool up : {false, true}) {
        const std::string collapse = up ? "closed_source_collapse+" : "closed_source_collapse";
        const std::string fission = up ? "open_source_fission+" : "open_source_fission";
        const int base = up ? 8 : 6;
        Fight f({collapse, collapse, fission});
        TEST_CHECK(f.preview(collapse).find("当前 1 段") != std::string::npos);
        f.play(collapse);
        TEST_CHECK(f.foe().hp == 100 - base);
        f.foe().addStatus(StatusType::Poison, 5);
        TEST_CHECK(f.preview(collapse).find("当前 2 段") != std::string::npos);
        f.play(collapse);
        TEST_CHECK(f.foe().hp == 100 - 3 * base);
        f.play(fission);
        TEST_CHECK(f.foe().statusStacks(StatusType::Poison) == (up ? 15 : 10));
        TEST_CHECK(f.hero().deck.exhaustPile().front().def->id == fission);
        Fight edge({fission, collapse}, {base, 20});
        edge.foe().addStatus(StatusType::Poison, std::numeric_limits<int>::max() - 1);
        edge.play(fission);
        TEST_CHECK(edge.foe().statusStacks(StatusType::Poison) == std::numeric_limits<int>::max());
        TEST_CHECK(countEventType(edge.play(collapse).events, BattleEventType::DamageDealt) == 1);
    }
}

void testEnergyRoundsAndCopies() {
    for (bool up : {false, true}) {
        const std::string flood = up ? "concurrency_flood+" : "concurrency_flood";
        const std::string copy = up ? "zero_cost_distillation+" : "zero_cost_distillation";
        for (int x : {0, 3}) {
            Fight f({flood, copy}, {100, 100});
            f.hero().energy = x;
            f.hero().addStatus(StatusType::Strength, 2);
            f.hero().addStatus(StatusType::Weak, 1);
            f.foe(1).addStatus(StatusType::Vulnerable, 1);
            const int hit = ((up ? 7 : 5) + 2) * 3 / 4;
            const int vuln = hit * 3 / 2;
            const auto preview = f.preview(flood);
            TEST_CHECK(preview.find(std::to_string(hit) + "~" + std::to_string(vuln)) != std::string::npos);
            TEST_CHECK(preview.find("×" + std::to_string(x)) != std::string::npos);
            const auto result = f.play(flood);
            TEST_CHECK(countEventType(result.events, BattleEventType::DamageDealt) == 2 * x);
            int segment = 0;
            for (const auto& ev : result.events) if (ev.type == BattleEventType::DamageDealt) TEST_CHECK(ev.targetId == f.foe(static_cast<std::size_t>(segment++ % 2)).id);
            TEST_CHECK(f.hero().energy == 0 && f.foe().hp == 100 - x * hit && f.foe(1).hp == 100 - x * vuln);
            const auto original = f.uid(copy);
            f.play(copy);
            const auto& discard = f.hero().deck.discardPile();
            TEST_CHECK(discard.size() == 3 && discard.back().uid == original);
            TEST_CHECK(discard[1].uid != original && discard[1].ownerId == f.owner && discard[1].def == discard.back().def);
            TEST_CHECK(discard[1].def->upgraded == up && discard[1].def->id == copy);
            TEST_CHECK(f.foe().hp == 100 - x * hit - ((up ? 6 : 4) + 2) * 3 / 4);
        }
    }
    Fight lethalCopy({"zero_cost_distillation+"}, {1});
    const auto copyKill = lethalCopy.play("zero_cost_distillation+");
    TEST_CHECK(lethalCopy.hero().deck.discardPile().size() == 2);
    TEST_CHECK(countEventType(copyKill.events, BattleEventType::CardCopied) == 1 && copyKill.events.back().type == BattleEventType::BattleEnded);
    Fight many({"concurrency_flood"}, {10000});
    many.hero().energy = 1050;
    many.play("concurrency_flood");
    TEST_CHECK(many.foe().hp == 4750); // a finite X series is not cut short by the runaway-hook guard
}

void testTurnPowersAndProxy() {
    for (bool up : {false, true}) {
        const std::string suffix = up ? "+" : "";
        Fight f({"deep_thinking" + suffix, "continuous_finetuning" + suffix}, {50, 50});
        f.hero().energy = 4;
        const auto deep = f.play("deep_thinking" + suffix);
        TEST_CHECK(countEventType(deep.events, BattleEventType::PowerRemoved) == 1);
        TEST_CHECK(f.hero().statusStacks(StatusType::Strength) == (up ? 1 : 0));
        TEST_CHECK(f.hero().statusStacks(StatusType::StrengthPerTurn) == 1);
        f.play("continuous_finetuning" + suffix);
        TEST_CHECK(f.hero().energy == (up ? 1 : 0));
        const int poison = 2;
        TEST_CHECK(f.hero().statusStacks(StatusType::PoisonAllEnemiesPerTurn) == poison);
        TEST_CHECK(f.foe().statusStacks(StatusType::Poison) == 0);
        TEST_CHECK(f.hero().deck.discardPile().empty() && f.hero().deck.exhaustPile().empty());
        f.end();
        TEST_CHECK(f.hero().statusStacks(StatusType::Strength) == (up ? 2 : 1));
        for (const auto& e : f.engine.enemies()) TEST_CHECK(e.statusStacks(StatusType::Poison) == poison && e.hp == 50);
        f.end();
        for (const auto& e : f.engine.enemies()) TEST_CHECK(e.statusStacks(StatusType::Poison) == poison * 2 - 1 && e.hp == 50 - poison);

        Fight proxy({"reverse_proxy" + suffix}, {50}, 3);
        proxy.hero().addStatus(StatusType::Strength, 9);
        proxy.foe().addStatus(StatusType::Vulnerable, 2);
        proxy.foe().addStatus(StatusType::ThornsThisTurn, 10);
        proxy.foe().addStatus(StatusType::RetainBlock, 1);
        proxy.foe().block = 2;
        proxy.play("reverse_proxy" + suffix);
        TEST_CHECK(proxy.hero().block == (up ? 15 : 12));
        const auto ended = proxy.end();
        TEST_CHECK(countEventType(ended.events, BattleEventType::DamageDealt) == 2);
        TEST_CHECK(proxy.hero().hp == 80 && proxy.foe().block == 0 && proxy.foe().hp == 52 - (up ? 5 : 3));
        TEST_CHECK(proxy.hero().statusStacks(StatusType::ThornsThisTurn) == 0);
        TEST_CHECK(countEventType(proxy.end().events, BattleEventType::DamageDealt) == 1);
        TEST_CHECK(proxy.hero().hp == 77);
    }
}

void testWeightLeakDeathChains() {
    for (bool poisonKill : {false, true}) {
        Fight f({poisonKill ? "weight_leak+" : "weight_leak", "token_strike"}, {6, 6, 11});
        f.foe(1).addStatus(StatusType::WeightLeak, 1);
        f.foe(1).addStatus(StatusType::ThornsThisTurn, 50);
        f.foe(1).addStatus(StatusType::Vulnerable, 2);
        f.foe().addStatus(StatusType::Strength, 100);
        f.foe(2).block = 1;
        f.play(poisonKill ? "weight_leak+" : "weight_leak");
        TEST_CHECK(f.foe().statusStacks(StatusType::Poison) == (poisonKill ? 8 : 5));
        TEST_CHECK(f.foe().statusStacks(StatusType::WeightLeak) == 1);
        const auto result = poisonKill ? f.end() : f.play("token_strike");
        TEST_CHECK(result.events.back().type == BattleEventType::BattleEnded && f.engine.phase() == BattlePhase::Victory);
        TEST_CHECK(countEventType(result.events, BattleEventType::ActorDied) == 3 && f.hero().hp == 80);
        bool firstDead = false, secondDead = false, sawBlocked = false;
        for (const auto& e : result.events) {
            if (e.type == BattleEventType::ActorDied && e.targetId == f.foe().id) firstDead = true;
            if (e.type == BattleEventType::ActorDied && e.targetId == f.foe(1).id) secondDead = true;
            if (e.type != BattleEventType::DamageDealt || e.sourceId == e.targetId || e.sourceId == f.owner) continue;
            TEST_CHECK(firstDead && e.value == 6 && !e.flag);
            if (e.sourceId == f.foe(1).id) TEST_CHECK(secondDead);
            if (e.secondaryValue == 1) sawBlocked = true;
        }
        TEST_CHECK(sawBlocked);
        if (!poisonKill) TEST_CHECK(result.events[result.events.size() - 2].type == BattleEventType::CardMoved);
    }
    Fight saturation({"token_strike"}, {1, 10});
    saturation.foe().maxHp = std::numeric_limits<int>::max();
    saturation.foe().addStatus(StatusType::WeightLeak, 2);
    const auto result = saturation.play("token_strike");
    TEST_CHECK(std::any_of(result.events.begin(), result.events.end(), [](const auto& e) {
        return e.type == BattleEventType::DamageDealt && e.value == std::numeric_limits<int>::max();
    }));
}

void testExhaustVersusPowerRemoval() {
    for (bool up : {false, true}) {
        Fight f({up ? "kv_cache_reuse+" : "kv_cache_reuse", "on_premise+", "api_limit_break", "physical_disconnect"}, {1});
        f.hero().energy = 10;
        f.play(up ? "kv_cache_reuse+" : "kv_cache_reuse");
        const int shield = up ? 5 : 3;
        TEST_CHECK(f.hero().statusStacks(StatusType::BlockOnExhaust) == shield);
        auto power = f.play("on_premise+");
        TEST_CHECK(f.hero().block == 0 && f.hero().deck.exhaustPile().empty() && f.hero().deck.discardPile().empty());
        TEST_CHECK(countEventType(power.events, BattleEventType::CardMoved) == 0);
        TEST_CHECK(formatEventDisplay(power.events.back(), f.engine).find("移出本场战斗") != std::string::npos);
        f.play("api_limit_break");
        TEST_CHECK(f.hero().deck.exhaustPile().size() == 1 && f.hero().block == shield);
        const auto lethal = f.play("physical_disconnect");
        TEST_CHECK(f.hero().block == shield * 2 && f.hero().deck.exhaustPile().size() == 2);
        TEST_CHECK(lethal.events.back().type == BattleEventType::BattleEnded);
        auto move = std::find_if(lethal.events.begin(), lethal.events.end(), [](const auto& e) { return e.type == BattleEventType::CardMoved; });
        TEST_CHECK(move != lethal.events.end() && move->toPile == PileType::Exhaust);
        TEST_CHECK(formatEventDisplay(*move, f.engine).find("量化堆") != std::string::npos);
        TEST_CHECK(std::any_of(move + 1, lethal.events.end() - 1, [](const auto& e) { return e.type == BattleEventType::BlockGained; }));
    }
}

void testCompressionAndPendingValidation() {
    for (const auto type : {CardType::Attack, CardType::Status, CardType::Skill, CardType::Power}) {
        Fight f({"kv_cache_reuse", "quantized_compression+"});
        CardDef status{.id = "status_fixture", .type = CardType::Status};
        const auto* def = type == CardType::Status ? &status : f.registry.find(type == CardType::Attack ? "token_strike" : type == CardType::Skill ? "firewall" : "on_premise");
        auto& deck = f.hero().deck;
        deck.addToDrawPileTop({81, f.owner, def, {}});
        TEST_CHECK(deck.drawOne(f.engine.rng()).outcome == DrawOutcome::Drawn);
        deck.addToDrawPileTop({82, f.owner, f.registry.find("firewall"), {}});
        f.play("kv_cache_reuse");
        const auto played = f.uid("quantized_compression+");
        TEST_CHECK(f.engine.submitCardSelection({f.owner, 81}).error == CommandError::NoPendingSelection);
        const auto before = f.play("quantized_compression+");
        const auto& pending = f.engine.pendingSelection();
        TEST_CHECK(pending && pending->kind == SelectionKind::ExhaustHand);
        TEST_CHECK(pending->candidates == std::vector<CardInstanceId>{81});
        TEST_CHECK(f.hero().block == 7 && deck.discardPile().empty() && countEventType(before.events, BattleEventType::CardMoved) == 0);
        const auto logSize = f.engine.eventLog().size();
        const auto energy = f.hero().energy;
        TEST_CHECK(f.engine.submitPlayCard({f.owner, 81, {}}).error == CommandError::PendingSelectionRequired);
        TEST_CHECK(f.engine.submitEndTurn({f.owner}).error == CommandError::PendingSelectionRequired);
        TEST_CHECK(f.engine.submitCardSelection({999, 81}).error == CommandError::InvalidSelection);
        TEST_CHECK(f.engine.submitCardSelection({f.owner, played}).error == CommandError::InvalidSelection);
        TEST_CHECK(f.engine.eventLog().size() == logSize && f.hero().energy == energy && f.engine.round() == 1);
        TEST_CHECK(pending && pending->candidates == std::vector<CardInstanceId>{81});
        const auto selected = f.select(81);
        const bool draws = type == CardType::Attack || type == CardType::Status;
        TEST_CHECK(deck.hand().size() == (draws ? 1u : 0u));
        if (draws) TEST_CHECK(deck.hand().front().uid == 82);
        TEST_CHECK(countEventType(selected.events, BattleEventType::CardMoved) == 2);
        TEST_CHECK(deck.exhaustPile().size() == 1 && deck.exhaustPile().front().uid == 81 && f.hero().block == 10);
        TEST_CHECK(deck.discardPile().size() == 1 && deck.discardPile().front().uid == played);
        TEST_CHECK(f.engine.submitCardSelection({f.owner, 81}).error == CommandError::NoPendingSelection);
    }
    Fight empty({"quantized_compression"});
    empty.play("quantized_compression");
    TEST_CHECK(!empty.engine.pendingSelection() && empty.hero().block == 5 && empty.hero().deck.discardPile().size() == 1);
}

void testHotPatchTemporaryUpgrades() {
    for (bool all : {false, true}) {
        Fight f({all ? "hot_patch+" : "hot_patch", "firewall", "compute_recoil", "firewall+"});
        const auto recoil = f.uid("compute_recoil"), wall = f.uid("firewall");
        f.play(all ? "hot_patch+" : "hot_patch");
        TEST_CHECK(f.hero().block == 4);
        if (all) TEST_CHECK(!f.engine.pendingSelection());
        else {
            const auto& pending = f.engine.pendingSelection();
            TEST_CHECK(pending && pending->kind == SelectionKind::UpgradeHand && pending->candidates.size() == 2);
            TEST_CHECK(f.engine.submitCardSelection({f.owner, f.uid("firewall+")}).error == CommandError::InvalidSelection);
            f.select(recoil);
        }
        TEST_CHECK(f.hero().deck.findInHand(wall)->def->upgraded == all);
        TEST_CHECK(f.hero().deck.findInHand(recoil)->def->upgraded && f.hero().deck.findInHand(recoil)->effectiveCost() == 0);
        f.play("compute_recoil+");
        TEST_CHECK(f.hero().energy == 2 && f.foe().hp == 96);
        f.end();
        TEST_CHECK(f.hero().deck.findInHand(recoil)->def == f.registry.find("compute_recoil+"));
        TEST_CHECK(f.registry.find("compute_recoil")->cost == 1 && !f.registry.find("compute_recoil")->upgraded);
    }
    Fight none({"hot_patch", "firewall+"});
    none.play("hot_patch");
    TEST_CHECK(!none.engine.pendingSelection() && none.hero().deck.discardPile().size() == 1);
}

void testRollbackDrawTopAndLethal() {
    for (bool up : {false, true}) {
        std::string rollback = up ? "context_rollback+" : "context_rollback";
        Fight f({rollback, "firewall", "shallow_thinking"});
        const auto wall = f.uid("firewall"), played = f.uid(rollback);
        f.play("firewall");
        f.hero().deck.addToDrawPileTop({99, f.owner, f.registry.find("token_strike"), {}});
        f.play(rollback);
        const auto& selection = f.engine.pendingSelection();
        TEST_CHECK(selection && selection->kind == SelectionKind::RecoverDiscard && selection->candidates == std::vector<CardInstanceId>{wall});
        TEST_CHECK(f.foe().hp == 100 - (up ? 10 : 7));
        const auto result = f.select(wall);
        TEST_CHECK(result.events.front().type == BattleEventType::CardMoved && result.events.front().fromPile == PileType::Discard && result.events.front().toPile == PileType::Draw);
        TEST_CHECK(f.hero().deck.drawPile().back().uid == wall && f.hero().deck.discardPile().back().uid == played);
        f.play("shallow_thinking");
        TEST_CHECK(f.uid("firewall") == wall && f.hero().deck.drawPile().back().uid == 99);
    }
    Fight empty({"context_rollback"});
    empty.play("context_rollback");
    TEST_CHECK(!empty.engine.pendingSelection() && empty.hero().deck.discardPile().size() == 1);
    Fight lethal({"context_rollback", "firewall"}, {7});
    lethal.play("firewall");
    const auto result = lethal.play("context_rollback");
    TEST_CHECK(!lethal.engine.pendingSelection() && lethal.hero().deck.discardPile().size() == 2);
    TEST_CHECK(result.events.back().type == BattleEventType::BattleEnded && lethal.engine.phase() == BattlePhase::Victory);
}


void testCoopSelectionResumesQueueAndTurn() {
    struct Observer final : ICharacterPassive {
        explicit Observer(bool killsOwner) : selfDamage(killsOwner) {}
        std::string id() const override { return "selection_observer"; }
        void onTrigger(TriggerTiming timing, const BattleEvent& e, BattleEngine& engine, ActorId owner) override {
            if (timing == TriggerTiming::OnCardPlayed && e.cardDefId == "quantized_compression") {
                // This action is behind the choice. It must neither run early nor be lost.
                engine.enqueueBottom(std::make_unique<DamageAction>(owner, selfDamage ? owner : engine.enemies()[0].id, 1, true));
            } else if (timing == TriggerTiming::OnCardExhausted) {
                TEST_CHECK(e.type == BattleEventType::CardMoved && e.toPile == PileType::Exhaust && e.sourceId == owner);
                TEST_CHECK(e.cardDefId == "firewall" && engine.findPlayer(owner)->deck.discardPile().empty());
                ++exhausts;
            }
        }
        bool selfDamage;
        int exhausts = 0;
    };
    const auto registry = CardRegistry::createOfficialRegistry();
    for (bool killsOwner : {false, true}) {
        BattleEngine engine(registry, 1337);
        PlayerSetup a;
        a.starterDeckIds = {"quantized_compression", "firewall"};
        a.maxHp = 1;
        auto observer = std::make_unique<Observer>(killsOwner);
        auto* trace = observer.get();
        a.passive = std::move(observer);
        const auto owner = engine.addPlayer(std::move(a));
        PlayerSetup b;
        b.starterDeckIds = {"firewall"};
        const auto other = engine.addPlayer(std::move(b));
        engine.addEnemy({"敌人", 1, std::make_unique<BasicAttackEnemyAI>(0)});
        TEST_CHECK(engine.startBattle().ok);
        auto& hero = *engine.findPlayer(owner);
        engine.findPlayer(other)->addStatus(StatusType::BlockOnExhaust, 99);
        hero.addStatus(StatusType::BlockOnExhaust, 4);
        const auto choice = findFirstCardInHand(hero, "firewall")->uid;
        const auto played = findFirstCardInHand(hero, "quantized_compression")->uid;
        const auto otherCard = engine.findPlayer(other)->deck.hand().front().uid;
        if (killsOwner) TEST_CHECK(engine.submitEndTurn({other}).ok);
        TEST_CHECK(engine.submitPlayCard({owner, played, {}}).ok && engine.pendingSelection());
        TEST_CHECK(hero.hp == 1 && hero.block == 5 && engine.enemies()[0].hp == 1 && trace->exhausts == 0);
        TEST_CHECK(engine.submitPlayCard({other, otherCard, {}}).error == CommandError::PendingSelectionRequired);
        TEST_CHECK(engine.submitEndTurn({other}).error == CommandError::PendingSelectionRequired);
        TEST_CHECK(engine.submitCardSelection({other, choice}).error == CommandError::InvalidSelection);
        const auto result = engine.submitCardSelection({owner, choice});
        TEST_CHECK(result.ok && !engine.pendingSelection() && trace->exhausts == 1);
        TEST_CHECK(hero.block == 9 && engine.findPlayer(other)->block == 0);
        TEST_CHECK(hero.deck.discardPile().back().uid == played);
        if (killsOwner) {
            TEST_CHECK(!hero.isAlive() && engine.phase() == BattlePhase::PlayerTurn && engine.round() == 2);
            TEST_CHECK(!engine.findPlayer(other)->endedTurn);
        } else {
            TEST_CHECK(engine.phase() == BattlePhase::Victory && result.events.back().type == BattleEventType::BattleEnded);
            TEST_CHECK(result.events[result.events.size() - 2].cardUid == played);
        }
    }
}

void testUpgradeDoesNotEscapeAdventureBattle() {
    AdventureRun run({.character = CharacterId::SmallFatFish});
    const auto original = run.masterDeck();
    auto* first = run.enterNode(run.availableNextNodes().at(0));
    TEST_CHECK(first);
    const auto owner = first->players().front().id;
    auto& deck = first->findPlayer(owner)->deck;
    const auto starter = deck.hand().front().uid;
    deck.addToDrawPileTop({100, owner, run.registry().find("hot_patch"), {}});
    TEST_CHECK(deck.drawOne(first->rng()).outcome == DrawOutcome::Drawn);
    TEST_CHECK(first->submitPlayCard({owner, 100, {}}).ok);
    TEST_CHECK(first->submitCardSelection({owner, starter}).ok && deck.findInHand(starter)->def->upgraded);
    first->enqueueBottom(std::make_unique<DamageAction>(owner, first->enemies()[0].id, 99));
    TEST_CHECK(first->submitEndTurn({owner}).ok && run.finishActiveBattle() && run.skipReward());
    TEST_CHECK(run.masterDeck() == original);
    const auto* next = run.enterNode(run.availableNextNodes().at(0));
    TEST_CHECK(next);
    const auto& fresh = next->players().front().deck;
    TEST_CHECK(fresh.hand().size() + fresh.drawPile().size() == original.size());
    for (const auto* pile : {&fresh.hand(), &fresh.drawPile()}) {
        for (const auto& card : *pile) TEST_CHECK(!card.def->upgraded);
    }
}

void testStableOfficialCardLists() {
    const auto registry = CardRegistry::createOfficialRegistry();
    const auto bases = registry.listCards(false);
    const auto upgrades = registry.listCards(true);
    TEST_CHECK(bases.size() == 28 && upgrades.size() == 28);
    CardRegistry reversed;
    for (auto it = upgrades.rbegin(); it != upgrades.rend(); ++it) TEST_CHECK(reversed.registerCard(**it));
    for (auto it = bases.rbegin(); it != bases.rend(); ++it) TEST_CHECK(reversed.registerCard(**it));
    for (auto hero : {CharacterId::BigFatFish, CharacterId::SmallFatFish}) {
        std::mt19937_64 a(123), b(123);
        for (auto tier : {RewardTier::FirstBattle, RewardTier::NormalBattle, RewardTier::EliteBattle}) {
            TEST_CHECK(drawRewards(hero, registry, a, tier) == drawRewards(hero, reversed, b, tier));
        }
    }
    for (bool plus : {false, true}) {
        const auto& cards = plus ? upgrades : bases;
        TEST_CHECK(registry.listCards(plus) == cards);
        const auto other = reversed.listCards(plus);
        TEST_CHECK(other.size() == cards.size());
        for (std::size_t i = 0; i < cards.size(); ++i) {
            TEST_CHECK(cards[i]->upgraded == plus && registry.find(cards[i]->id) == cards[i]);
            TEST_CHECK(cards[i]->id == other[i]->id && (!i || cards[i - 1]->id < cards[i]->id));
            TEST_CHECK(registry.findUpgraded(*bases[i]) == upgrades[i]);
        }
    }
}

void testRewardsFromCustomRegistry() {
    CardRegistry registry;
    using enum CardRarity;
    using enum CardPool;
    TEST_CHECK(registry.registerCard({.id = "common", .rarity = Common}));
    TEST_CHECK(registry.registerCard({.id = "common+", .rarity = Common, .upgraded = true}));
    TEST_CHECK(registry.registerCard({.id = "starter", .rarity = Starter}));
    TEST_CHECK(registry.registerCard({.id = "big", .rarity = Uncommon, .pool = BigFatFish}));
    TEST_CHECK(registry.registerCard({.id = "small", .rarity = Uncommon, .pool = SmallFatFish}));
    TEST_CHECK(registry.registerCard({.id = "rare", .rarity = Rare}));
    std::mt19937_64 rng(42);
    for (auto hero : {CharacterId::BigFatFish, CharacterId::SmallFatFish}) {
        std::set<std::string> expected{"common", hero == CharacterId::BigFatFish ? "big" : "small"};
        for (auto tier : {RewardTier::FirstBattle, RewardTier::NormalBattle, RewardTier::EliteBattle}) {
            if (tier == RewardTier::EliteBattle) expected.insert("rare");
            auto cards = drawRewards(hero, registry, rng, tier);
            TEST_CHECK(cards.size() == expected.size() && std::set<std::string>(cards.begin(), cards.end()) == expected);
        }
    }
}

void testOfficialRelicCatalog() {
    struct Expected {
        const char* id;
        const char* name;
        CardPool pool;
        RelicRarity rarity;
        TriggerTiming timing;
        const char* label;
        bool counter;
    };
    const Expected expected[] = {
        {"auto_backup", "自动备份", CardPool::BigFatFish, RelicRarity::Starter, TriggerTiming::OnBattleEnd, "战斗结束", false},
        {"bastion_host", "前置堡垒机", CardPool::Shared, RelicRarity::Common, TriggerTiming::OnBattleStart, "战斗开始", false},
        {"malicious_payload_chip", "恶意载荷芯片", CardPool::SmallFatFish, RelicRarity::Uncommon, TriggerTiming::OnStatusApplied, "施加【幻觉】时", false},
        {"preload_cache", "预加载缓存", CardPool::SmallFatFish, RelicRarity::Starter, TriggerTiming::OnBattleStart, "战斗开始", false},
        {"turbo_fan", "涡轮散热扇", CardPool::Shared, RelicRarity::Uncommon, TriggerTiming::OnCardPlayed, "出牌时", true},
        {"ups_backup_power", "UPS备用电源", CardPool::Shared, RelicRarity::Common, TriggerTiming::OnTurnEnd, "回合结束", false},
    };
    const auto registry = RelicRegistry::createOfficialRegistry();
    const auto list = registry.listRelics();
    TEST_CHECK(list.size() == std::size(expected) && list == registry.listRelics());
    for (std::size_t i = 0; i < list.size(); ++i) {
        const auto& want = expected[i];
        const auto* def = list[i];
        TEST_CHECK(def && def == registry.find(want.id) && def->id == want.id && def->name == want.name);
        TEST_CHECK(def->pool == want.pool && def->rarity == want.rarity && def->trigger == want.timing);
        TEST_CHECK(def->triggerLabel == want.label && def->hasCounter == want.counter);
        TEST_CHECK(def->iconPath == "relics/" + def->name + ".png" && !def->description.empty());
        const auto relic = registry.create(want.id);
        TEST_CHECK(relic && relic->id() == def->id && relic->name() == def->name);
        TEST_CHECK(relic->description() == def->description && relic->iconPath() == def->iconPath);
        TEST_CHECK(relic->counter() == (want.counter ? std::optional<int>{0} : std::nullopt));
    }
    TEST_CHECK(!registry.find("missing") && !registry.create("missing"));
    TEST_CHECK(std::string_view(characterProfile(CharacterId::BigFatFish).starterRelic) == "auto_backup");
    TEST_CHECK(std::string_view(characterProfile(CharacterId::SmallFatFish).starterRelic) == "preload_cache");
    const std::vector<std::string> pool{"bastion_host", "turbo_fan", "malicious_payload_chip", "ups_backup_power"};
    TEST_CHECK(relicRewardPool() == pool);
    const std::vector<std::string> filtered{"turbo_fan", "auto_backup"};
    TEST_CHECK(registry.filterRelicIds({"", "turbo_fan", "bad", "auto_backup", "turbo_fan"}) == filtered);
}

void testOpeningRelicOrderAndDrawLimit() {
    for (bool cacheFirst : {false, true}) {
        std::vector<std::string> ids{"bastion_host", "preload_cache"};
        if (cacheFirst) std::reverse(ids.begin(), ids.end());
        Fight f(std::vector<std::string>(12, "token_strike"), {100}, 0, ids, 5);
        const auto& events = f.engine.eventLog();
        TEST_CHECK(countEventType(events, BattleEventType::RelicTriggered) == 2);
        const auto first = eventIndex(events, BattleEventType::RelicTriggered);
        const auto second = eventIndex(events, BattleEventType::RelicTriggered, first + 1);
        const auto gain = eventIndex(events, BattleEventType::BlockGained);
        TEST_CHECK(eventIndex(events, BattleEventType::BattleStarted) < first);
        TEST_CHECK(first < gain && (cacheFirst ? second < gain : gain < second));
        TEST_CHECK(std::max(second, gain) < eventIndex(events, BattleEventType::CardDrawn));
        const auto& cache = events[cacheFirst ? first : second];
        const auto& host = events[cacheFirst ? second : first];
        TEST_CHECK(cache.detail == "预加载缓存" && cache.value == 2 && cache.sourceId == f.owner);
        TEST_CHECK(host.detail == "前置堡垒机" && host.value == 5 && host.targetId == f.owner);
        TEST_CHECK(f.hero().block == 5 && f.hero().deck.hand().size() == 7 && f.hero().bonusDrawNextTurn == 0);
        const auto next = f.end();
        TEST_CHECK(f.hero().block == 0 && f.hero().deck.hand().size() == 5);
        TEST_CHECK(countEventType(next.events, BattleEventType::CardDrawn) == 5);
        TEST_CHECK(countEventType(next.events, BattleEventType::RelicTriggered) == 0);
    }
    for (int draw : {9, std::numeric_limits<int>::max()}) {
        Fight capped(std::vector<std::string>(12, "firewall"), {100}, 0, {"preload_cache"}, draw);
        TEST_CHECK(capped.hero().deck.hand().size() == 10 && capped.hero().deck.drawPile().size() == 2);
        TEST_CHECK(countEventType(capped.engine.eventLog(), BattleEventType::HandFull) == 1);
        TEST_CHECK(capped.hero().bonusDrawNextTurn == 0);
    }
}

void testBastionHostSynergies() {
    Fight f({"compute_recoil", "machine_redundancy"}, {100}, 0, {"bastion_host"});
    f.play("compute_recoil");
    TEST_CHECK(f.foe().hp == 95 && f.hero().block == 5);
    f.play("machine_redundancy");
    TEST_CHECK(f.hero().block == 10);
    Fight retained({"on_premise"}, {100}, 0, {"bastion_host"});
    retained.play("on_premise");
    retained.end();
    TEST_CHECK(retained.hero().block == 5 && retained.engine.round() == 2);
}

void testTurboFanAttackCounting() {
    Fight f({"moe_sparse_activation+", "deep_thinking", "firewall", "hallucination_induction",
             "zero_cost_distillation", "zero_cost_distillation", "zero_cost_distillation",
             "zero_cost_distillation", "zero_cost_distillation"}, {100}, 0, {"turbo_fan"});
    const auto& fan = *f.hero().relics.front();
    f.hero().energy = 4;
    TEST_CHECK(fan.counter() == 0);
    f.play("moe_sparse_activation+"); // Three hits, one card.
    TEST_CHECK(fan.counter() == 1);
    f.play("deep_thinking");
    f.play("firewall");
    TEST_CHECK(fan.counter() == 1 && f.hero().block == 5);
    f.play("hallucination_induction");
    TEST_CHECK(fan.counter() == 2);
    for (int proc = 1; proc <= 2; ++proc) {
        if (proc == 2) {
            f.play("zero_cost_distillation");
            f.play("zero_cost_distillation");
            TEST_CHECK(fan.counter() == 2);
        }
        const auto third = f.play("zero_cost_distillation");
        TEST_CHECK(fan.counter() == 0 && f.hero().block == 5 + 4 * proc);
        const auto index = eventIndex(third.events, BattleEventType::RelicTriggered);
        TEST_CHECK(third.events[index].detail == "涡轮散热扇" && third.events[index].value == 4);
        TEST_CHECK(eventIndex(third.events, BattleEventType::CardCopied) < index);
    }
    f.play("zero_cost_distillation");
    TEST_CHECK(fan.counter() == 1 && countEventType(f.engine.eventLog(), BattleEventType::RelicTriggered) == 2);
    f.end();
    TEST_CHECK(fan.counter() == 0 && f.hero().block == 0);
}

void testTurboFanDeferredAndLethalAttacks() {
    for (const std::string third : {"compute_recoil", "context_rollback", "token_strike"}) {
        const bool lethal = third == "token_strike";
        Fight f({"token_strike", "token_strike", third}, {lethal ? 18 : 100}, 0, {"turbo_fan", "bastion_host"});
        const auto& fan = *f.hero().relics.front();
        const auto first = f.uid("token_strike");
        f.play("token_strike");
        f.play("token_strike");
        TEST_CHECK(fan.counter() == 2);
        const auto result = f.play(third);
        if (lethal) {
            TEST_CHECK(f.engine.phase() == BattlePhase::Victory && f.hero().block == 5);
            TEST_CHECK(countEventType(result.events, BattleEventType::RelicTriggered) == 0);
            TEST_CHECK(countEventType(result.events, BattleEventType::BlockGained) == 0);
            continue;
        }
        if (third == "compute_recoil") {
            TEST_CHECK(f.foe().hp == 100 - 12 - 5);
            TEST_CHECK(eventIndex(result.events, BattleEventType::DamageDealt) < eventIndex(result.events, BattleEventType::RelicTriggered));
        } else {
            TEST_CHECK(f.engine.pendingSelection() && fan.counter() == 2 && f.hero().block == 5);
            TEST_CHECK(countEventType(result.events, BattleEventType::RelicTriggered) == 0);
            TEST_CHECK(f.foe().hp == 100 - 12 - 7);
            const auto chosen = f.select(first);
            TEST_CHECK(chosen.events.front().toPile == PileType::Draw);
            TEST_CHECK(eventIndex(chosen.events, BattleEventType::CardMoved) < eventIndex(chosen.events, BattleEventType::RelicTriggered));
        }
        TEST_CHECK(fan.counter() == 0 && f.hero().block == 9);
    }
}

// 只有第一个目标在基础施毒后立即获得芯片加成。
void checkChipApplications(const std::vector<BattleEvent>& events, ActorId owner,
                           const std::vector<ActorId>& targets, int base) {
    TEST_CHECK(countEventType(events, BattleEventType::RelicTriggered) == 1);
    std::size_t applied = 0;
    for (std::size_t i = 0; i < events.size(); ++i) {
        const auto& original = events[i];
        if (original.type != BattleEventType::StatusApplied || original.status != StatusType::Poison) continue;
        TEST_CHECK(applied < targets.size());
        const auto target = targets[applied++];
        TEST_CHECK(original.sourceId == owner && original.targetId == target && original.value == base && original.flag);
        if (applied > 1) continue;
        TEST_CHECK(i + 2 < events.size());
        const auto& chip = events[++i];
        TEST_CHECK(chip.type == BattleEventType::RelicTriggered && chip.detail == "恶意载荷芯片");
        TEST_CHECK(chip.sourceId == owner && chip.targetId == target && chip.value == 1);
        const auto& bonus = events[++i];
        TEST_CHECK(bonus.type == BattleEventType::StatusApplied && bonus.status == StatusType::Poison);
        TEST_CHECK(bonus.sourceId == owner && bonus.targetId == target && bonus.value == 1 && !bonus.flag);
        TEST_CHECK(bonus.secondaryValue == original.secondaryValue + 1);
    }
    TEST_CHECK(applied == targets.size());
}

void testPayloadChipDirectAndMultiply() {
    Fight f({"data_poisoning", "open_source_fission", "open_source_fission+"}, {100}, 0, {"malicious_payload_chip"});
    checkChipApplications(f.play("data_poisoning").events, f.owner, {f.foe().id}, 3);
    TEST_CHECK(f.foe().statusStacks(StatusType::Poison) == 4);
    for (const std::string card : {"open_source_fission", "open_source_fission+"}) {
        const auto result = f.play(card);
        TEST_CHECK(f.foe().statusStacks(StatusType::Poison) == (card == "open_source_fission" ? 8 : 24));
        TEST_CHECK(countEventType(result.events, BattleEventType::RelicTriggered) == 0);
        TEST_CHECK(countEventType(result.events, BattleEventType::StatusApplied) == 1);
        TEST_CHECK(!result.events[eventIndex(result.events, BattleEventType::StatusApplied)].flag);
    }
    Fight lethal({"data_poisoning"}, {5, 10}, 0, {"malicious_payload_chip"});
    const auto hit = lethal.play("data_poisoning");
    TEST_CHECK(!lethal.foe().isAlive() && countEventType(hit.events, BattleEventType::RelicTriggered) == 0);
    TEST_CHECK(countEventType(hit.events, BattleEventType::StatusApplied) == 0);

    Fight saturated({"data_poisoning", "open_source_fission+"}, {100}, 0, {"malicious_payload_chip"});
    constexpr int limit = std::numeric_limits<int>::max();
    saturated.foe().addStatus(StatusType::Poison, limit - 4);
    saturated.play("data_poisoning");
    TEST_CHECK(saturated.foe().statusStacks(StatusType::Poison) == limit);
    saturated.play("open_source_fission+");
    TEST_CHECK(saturated.foe().statusStacks(StatusType::Poison) == limit);
    TEST_CHECK(countEventType(saturated.engine.eventLog(), BattleEventType::RelicTriggered) == 1);
}

void testPayloadChipGroupAndTurnPowers() {
    Fight f({"continuous_finetuning+", "open_source_prosperity", "data_poisoning"},
            {100, 100}, 0, {"malicious_payload_chip"});
    f.play("continuous_finetuning+");
    const auto group = f.play("open_source_prosperity");
    checkChipApplications(group.events, f.owner, {f.foe().id, f.foe(1).id}, 3);
    TEST_CHECK(f.foe().statusStacks(StatusType::Poison) == 4 && f.foe(1).statusStacks(StatusType::Poison) == 3);
    const auto second = f.play("data_poisoning", 1);
    TEST_CHECK(countEventType(second.events, BattleEventType::RelicTriggered) == 0);
    TEST_CHECK(f.foe(1).statusStacks(StatusType::Poison) == 6);

    const auto turn = f.end();
    TEST_CHECK(countEventType(turn.events, BattleEventType::RelicTriggered) == 0);
    TEST_CHECK(std::count_if(turn.events.begin(), turn.events.end(), [](const auto& e) {
        return e.type == BattleEventType::StatusApplied && e.status == StatusType::Poison && !e.flag && e.value == 2;
    }) == 2);
    TEST_CHECK(f.foe().statusStacks(StatusType::Poison) == 5 && f.foe(1).statusStacks(StatusType::Poison) == 7);
    checkChipApplications(f.play("data_poisoning", 1).events, f.owner, {f.foe(1).id}, 3);
    TEST_CHECK(f.foe(1).statusStacks(StatusType::Poison) == 11);
    TEST_CHECK(countEventType(f.play("open_source_prosperity").events, BattleEventType::RelicTriggered) == 0);
    TEST_CHECK(f.foe().statusStacks(StatusType::Poison) == 8 && f.foe(1).statusStacks(StatusType::Poison) == 14);
}

void testPayloadChipWeightLeakVictory() {
    Fight f({"weight_leak"}, {6, 6}, 20, {"malicious_payload_chip", "auto_backup"});
    f.hero().hp = 50;
    const auto cast = f.play("weight_leak");
    checkChipApplications(cast.events, f.owner, {f.foe().id}, 5);
    TEST_CHECK(f.foe().statusStacks(StatusType::Poison) == 6 && f.foe().statusStacks(StatusType::WeightLeak) == 1);
    const auto turn = f.end();
    TEST_CHECK(f.engine.phase() == BattlePhase::Victory && f.hero().hp == 54);
    TEST_CHECK(countEventType(turn.events, BattleEventType::EnemyActed) == 0);
    TEST_CHECK(countEventType(turn.events, BattleEventType::ActorDied) == 2);
    const auto death = eventIndex(turn.events, BattleEventType::ActorDied);
    const auto blastDeath = eventIndex(turn.events, BattleEventType::ActorDied, death + 1);
    TEST_CHECK(blastDeath < eventIndex(turn.events, BattleEventType::RelicTriggered));
    TEST_CHECK(turn.events.back().type == BattleEventType::BattleEnded && turn.events.back().flag);
}

void testCoopRelicSourceIsolation() {
    const auto registry = CardRegistry::createOfficialRegistry();
    BattleEngine engine(registry, 42);
    PlayerSetup a, b;
    a.starterDeckIds = b.starterDeckIds = {"data_poisoning"};
    equip(a, {"malicious_payload_chip", "turbo_fan"});
    const auto p1 = engine.addPlayer(std::move(a));
    const auto p2 = engine.addPlayer(std::move(b));
    const auto enemy = engine.addEnemy({"敌人", 100, std::make_unique<BasicAttackEnemyAI>(0)});
    TEST_CHECK(engine.startBattle().ok);
    const auto& hero = *engine.findPlayer(p1);
    const auto other = engine.submitPlayCard({p2, engine.findPlayer(p2)->deck.hand().front().uid, enemy});
    TEST_CHECK(other.ok && countEventType(other.events, BattleEventType::RelicTriggered) == 0);
    TEST_CHECK(engine.findEnemy(enemy)->statusStacks(StatusType::Poison) == 3 && hero.relics[1]->counter() == 0);
    const auto own = engine.submitPlayCard({p1, hero.deck.hand().front().uid, enemy});
    TEST_CHECK(own.ok && hero.relics[1]->counter() == 1);
    checkChipApplications(own.events, p1, {enemy}, 3);
    TEST_CHECK(engine.findEnemy(enemy)->statusStacks(StatusType::Poison) == 7);
    engine.enqueueBottom(std::make_unique<ApplyStatusAction>(enemy, p1, StatusType::Poison, 2));
    const auto end = engine.submitEndTurn({p1}); // P2 is still playing, so no poison decay yet.
    TEST_CHECK(end.ok && hero.statusStacks(StatusType::Poison) == 2);
    TEST_CHECK(countEventType(end.events, BattleEventType::RelicTriggered) == 0);
}

void testUpsBackupPowerZeroBlockAndEquipOrder() {
    class TurnEndBlockRelic final : public IRelic {
    public:
        explicit TurnEndBlockRelic(int amount) : amount_(amount) {}
        std::string id() const override { return "turn_end_block"; }
        std::string name() const override { return "回合末测试盾"; }
        void onTrigger(TriggerTiming timing, const BattleEvent& event, BattleEngine& engine, ActorId ownerId) override {
            if (timing == TriggerTiming::OnTurnEnd && event.sourceId == ownerId) {
                engine.enqueueBottom(std::make_unique<GainBlockAction>(ownerId, ownerId, amount_));
            }
        }
    private:
        int amount_;
    };

    // 1) Zero block at OnTurnEnd -> gains 3 block before discarding hand.
    {
        Fight f({"token_strike", "firewall"}, {100}, 6, {"ups_backup_power"});
        const int hpBefore = f.hero().hp;
        const auto end = f.end();
        const auto relicIdx = eventIndex(end.events, BattleEventType::RelicTriggered);
        const auto gainIdx = eventIndex(end.events, BattleEventType::BlockGained);
        const auto discardIdx = eventIndex(end.events, BattleEventType::CardMoved);
        TEST_CHECK(end.events[relicIdx].detail == "UPS备用电源" && end.events[relicIdx].value == 3);
        TEST_CHECK(relicIdx < gainIdx && gainIdx < discardIdx);
        TEST_CHECK(f.hero().hp == hpBefore - 3);
    }

    // 2) Existing block from Firewall or TurboFan -> UPS must NOT trigger.
    {
        Fight shielded({"firewall"}, {100}, 0, {"ups_backup_power"});
        shielded.play("firewall");
        const auto end = shielded.end();
        TEST_CHECK(countEventType(end.events, BattleEventType::RelicTriggered) == 0);

        Fight fanned({"zero_cost_distillation", "zero_cost_distillation", "zero_cost_distillation"}, {100}, 0,
                     {"turbo_fan", "ups_backup_power"});
        fanned.play("zero_cost_distillation");
        fanned.play("zero_cost_distillation");
        fanned.play("zero_cost_distillation");
        TEST_CHECK(fanned.hero().block == 4);
        const auto endFan = fanned.end();
        TEST_CHECK(countEventType(endFan.events, BattleEventType::RelicTriggered) == 0);
    }

    // 3) Strict left-to-right equip order among OnTurnEnd relics.
    const auto cards = CardRegistry::createOfficialRegistry();
    const auto relics = RelicRegistry::createOfficialRegistry();
    for (bool upsFirst : {false, true}) {
        BattleEngine engine(cards, 77);
        PlayerSetup setup;
        setup.name = "大肥鱼";
        setup.maxHp = 80;
        setup.starterDeckIds = {"token_strike"};
        if (upsFirst) {
            setup.relics.push_back(relics.create("ups_backup_power"));
            setup.relics.push_back(std::make_unique<TurnEndBlockRelic>(3));
        } else {
            setup.relics.push_back(std::make_unique<TurnEndBlockRelic>(3));
            setup.relics.push_back(relics.create("ups_backup_power"));
        }
        const auto p1 = engine.addPlayer(std::move(setup));
        engine.addEnemy({"靶子", 100, std::make_unique<BasicAttackEnemyAI>(9)});
        TEST_CHECK(engine.startBattle().ok);
        const auto end = engine.submitEndTurn({p1});
        TEST_CHECK(end.ok);
        if (upsFirst) {
            // UPS sees 0 -> +3, then TurnEndBlockRelic adds +3, leaving 3 damage.
            TEST_CHECK(countEventType(end.events, BattleEventType::RelicTriggered) == 1);
            TEST_CHECK(engine.findPlayer(p1)->hp == 77);
        } else {
            // TurnEndBlockRelic runs first (+3) -> UPS sees block=3 != 0 -> skips -> 9 dmg takes 6 HP.
            TEST_CHECK(countEventType(end.events, BattleEventType::RelicTriggered) == 0);
            TEST_CHECK(engine.findPlayer(p1)->hp == 74);
        }
    }
}

void testAutoBackupAndAdventureRelicPersistence() {
    // 1) Victory heal capped at maxHp, and full-HP victory does not exceed maxHp.
    for (const auto& [startHp, expectedHp, expectedHeal] : std::array<std::tuple<int, int, int>, 3>{{
             {70, 74, 4}, {77, 80, 3}, {80, 80, 0}}}) {
        Fight f({"token_strike"}, {6}, 0, {"auto_backup"});
        f.hero().hp = startHp;
        const auto win = f.play("token_strike");
        TEST_CHECK(f.engine.phase() == BattlePhase::Victory && f.hero().hp == expectedHp);
        const auto idx = eventIndex(win.events, BattleEventType::RelicTriggered);
        TEST_CHECK(win.events[idx].detail == "自动备份" && win.events[idx].value == expectedHeal);
        TEST_CHECK(win.events[idx].secondaryValue == expectedHp);
        TEST_CHECK(win.events.back().type == BattleEventType::BattleEnded && win.events.back().flag);
        // ASCII wire log stays strictly ASCII; Chinese display log embeds relic name.
        const std::string wire = formatEvent(win.events[idx]);
        for (unsigned char c : wire) TEST_CHECK(c < 0x80);
        const std::string display = formatEventDisplay(win.events[idx], f.engine);
        TEST_CHECK(display.find("自动备份") != std::string::npos);
    }

    // 2) Defeat must NOT trigger AutoBackup or heal the dead player.
    {
        Fight lose({"token_strike"}, {100}, 10, {"auto_backup"});
        lose.hero().hp = 5;
        const auto end = lose.end();
        TEST_CHECK(lose.engine.phase() == BattlePhase::Defeat && lose.hero().hp == 0);
        TEST_CHECK(countEventType(end.events, BattleEventType::RelicTriggered) == 0);
    }

    // 3) 2P Co-op: dead P1 holding AutoBackup must NOT revive when P2 wins.
    {
        const auto cards = CardRegistry::createOfficialRegistry();
        BattleEngine engine(cards, 99);
        PlayerSetup a, b;
        a.name = "大肥鱼"; a.maxHp = 80; a.startingHp = 4; a.starterDeckIds = {"token_strike"};
        equip(a, {"auto_backup"});
        b.name = "小肥鱼"; b.maxHp = 70; b.startingHp = 50; b.starterDeckIds = {"token_strike"};
        equip(b, {"auto_backup"});
        const auto p1 = engine.addPlayer(std::move(a));
        const auto p2 = engine.addPlayer(std::move(b));
        const auto foe = engine.addEnemy({"测试敌", 6, std::make_unique<BasicAttackEnemyAI>(10)});
        TEST_CHECK(engine.startBattle().ok);
        TEST_CHECK(engine.submitEndTurn({p1}).ok && engine.submitEndTurn({p2}).ok);
        TEST_CHECK(!engine.findPlayer(p1)->isAlive() && engine.findPlayer(p2)->isAlive());
        const auto win = engine.submitPlayCard({p2, engine.findPlayer(p2)->deck.hand().front().uid, foe});
        TEST_CHECK(win.ok && engine.phase() == BattlePhase::Victory);
        TEST_CHECK(engine.findPlayer(p1)->hp == 0 && engine.findPlayer(p2)->hp == 54);
        TEST_CHECK(countEventType(win.events, BattleEventType::RelicTriggered) == 1);
    }

    // 4) AdventureRun starter relics, addRelic, reward rolling, and cross-battle persistence.
    {
        AdventureConfig cfg;
        cfg.character = CharacterId::BigFatFish;
        cfg.seed = 314159ULL;
        cfg.startingHp = 60;
        AdventureRun run(cfg);
        TEST_CHECK(run.relicIds() == std::vector<std::string>{"auto_backup"});
        TEST_CHECK(run.hasRelic("auto_backup") && !run.hasRelic("bastion_host"));
        TEST_CHECK(!run.addRelic("auto_backup") && !run.addRelic("nonexistent"));
        TEST_CHECK(run.availableRewardRelics() == (std::vector<std::string>{"bastion_host", "turbo_fan", "ups_backup_power"}));

        AdventureRun mirror(cfg);
        const auto rolled = run.rollRelicRewards(2);
        const auto rolledMirror = mirror.rollRelicRewards(2);
        TEST_CHECK(rolled.size() == 2 && rolled[0] != rolled[1] && rolled == rolledMirror);
        TEST_CHECK(run.addRelic("bastion_host") && run.addRelic("preload_cache"));
        TEST_CHECK(run.relicIds() == (std::vector<std::string>{"auto_backup", "bastion_host", "preload_cache"}));
        TEST_CHECK(run.availableRewardRelics().size() == 2);

        BattleEngine* b0 = run.enterNode(run.availableNextNodes().at(0));
        TEST_CHECK(b0 != nullptr);
        const auto& hero0 = b0->players().front();
        TEST_CHECK(hero0.relics.size() == 3 && hero0.relics[0]->id() == "auto_backup"
                   && hero0.relics[1]->id() == "bastion_host" && hero0.relics[2]->id() == "preload_cache");
        TEST_CHECK(hero0.block == 5 && hero0.deck.hand().size() == 7);
        b0->enqueueBottom(std::make_unique<DamageAction>(hero0.id, b0->enemies().front().id, 100));
        TEST_CHECK(b0->submitEndTurn({hero0.id}).ok && b0->phase() == BattlePhase::Victory);
        TEST_CHECK(b0->players().front().hp == 64);
        TEST_CHECK(run.finishActiveBattle() && run.hp() == 64 && run.skipReward());

        BattleEngine* b1 = run.enterNode(run.availableNextNodes().at(0));
        TEST_CHECK(b1 && b1->players().front().hp == 64 && b1->players().front().block == 5
                   && b1->players().front().deck.hand().size() == 7);
    }

    // 5) AdventureConfig::customStarterRelicIds dedup & filtering.
    {
        AdventureConfig custom;
        custom.character = CharacterId::SmallFatFish;
        custom.customStarterRelicIds = std::vector<std::string>{"bad", "turbo_fan", "bastion_host", "turbo_fan"};
        AdventureRun run(custom);
        TEST_CHECK(run.relicIds() == (std::vector<std::string>{"turbo_fan", "bastion_host"}));
    }
}

void testCustomAdventureStartingDeck() {
    AdventureConfig cfg;
    cfg.character = CharacterId::SmallFatFish;
    cfg.customStarterDeckIds = std::vector<std::string>{"bad_id", "firewall", "hot_patch+", "deep_thinking+",
        "hot_patch+", "strike", "concurrency_flood+", "", "weight_leak+", "compute_recoil+"};
    const std::vector<std::string> expected{"firewall", "hot_patch+", "deep_thinking+", "hot_patch+",
                                            "concurrency_flood+", "weight_leak+", "compute_recoil+"};
    AdventureRun run(cfg);
    TEST_CHECK(run.masterDeck() == expected); // keep duplicates, original order and cross-pool upgrades
    const auto* battle = run.enterNode(run.availableNextNodes().at(0));
    TEST_CHECK(battle && battle->players().size() == 1);
    const auto& player = battle->players().front();
    TEST_CHECK(player.maxHp == 70 && player.deck.hand().size() == 7 && player.deck.drawPile().empty());
    TEST_CHECK(player.relics.size() == 1 && player.relics.front()->id() == "preload_cache");
    std::multiset<std::string> dealt;
    std::set<CardInstanceId> uids;
    for (const auto& card : player.deck.hand()) {
        TEST_CHECK(card.def && card.def == run.registry().find(card.def->id));
        TEST_CHECK(uids.insert(card.uid).second && card.ownerId == player.id);
        dealt.insert(card.def->id);
    }
    TEST_CHECK(dealt == std::multiset<std::string>(expected.begin(), expected.end()));

    cfg.customStarterRelicIds = std::vector<std::string>{};
    AdventureRun bare(cfg);
    const auto* plain = bare.enterNode(bare.availableNextNodes().at(0));
    TEST_CHECK(plain && bare.relicIds().empty() && plain->players().front().relics.empty());
    const auto& deck = plain->players().front().deck;
    TEST_CHECK(deck.hand().size() == 5 && deck.drawPile().size() == 2);
    for (const auto* pile : {&deck.hand(), &deck.drawPile()}) {
        TEST_CHECK(std::any_of(pile->begin(), pile->end(), [](const auto& c) { return c.def && c.def->upgraded; }));
    }
    cfg.customStarterRelicIds.reset();
    cfg.customStarterDeckIds = std::vector<std::string>{"deep_thinking+"};
    AdventureRun single(cfg);
    auto* first = single.enterNode(single.availableNextNodes().at(0));
    TEST_CHECK(first && first->players().front().deck.hand().size() == 1);
    const auto& hero = first->players().front();
    TEST_CHECK(first->submitPlayCard({hero.id, hero.deck.hand().front().uid, {}}).ok);
    TEST_CHECK(hero.statusStacks(StatusType::Strength) == 1);
}

void testCustomDeckFallbacksAndCoopSlots() {
    for (auto character : {CharacterId::BigFatFish, CharacterId::SmallFatFish}) {
        AdventureConfig cfg;
        cfg.character = character;
        const auto expected = starterDeck(character);
        TEST_CHECK(!cfg.customStarterDeckIds && AdventureRun(cfg).masterDeck() == expected);
        cfg.customStarterDeckIds.emplace();
        TEST_CHECK(AdventureRun(cfg).masterDeck() == expected);
        cfg.customStarterDeckIds = std::vector<std::string>{"", "hot_patch++", "defend"};
        TEST_CHECK(AdventureRun(cfg).masterDeck() == expected);
    }
    const auto registry = CardRegistry::createOfficialRegistry();
    spire::DebugBattleConfig coop;
    coop.mode = spire::BattleMode::Coop;
    coop.normalizePlayerSlots();
    TEST_CHECK(coop.startingDeck(0, registry) == starterDeck(CharacterId::BigFatFish));
    TEST_CHECK(coop.startingDeck(1, registry) == starterDeck(CharacterId::SmallFatFish));
    coop.useTrialDeck = true;
    const auto p2Trial = coop.startingDeck(1, registry);
    TEST_CHECK(p2Trial.size() == 16);
    const auto pool = rewardPool(CharacterId::SmallFatFish, registry);
    for (std::size_t i = 10; i < p2Trial.size(); ++i)
        TEST_CHECK(std::ranges::find(pool, p2Trial[i], &CardDef::id) != pool.end());
    coop.customDecks = {{"weight_leak+", "missing", "weight_leak+"}};
    const std::vector<std::string> p1{"weight_leak+", "weight_leak+"};
    TEST_CHECK(coop.startingDeck(0, registry) == p1 && coop.startingDeck(1, registry) == p2Trial);
    coop.customDecks.push_back({"hot_patch+"});
    TEST_CHECK(coop.startingDeck(1, registry) == std::vector<std::string>{"hot_patch+"});
    coop.customDecks[1] = {"missing"};
    TEST_CHECK(coop.startingDeck(1, registry) == p2Trial);
    coop.useTrialDeck = false;
    TEST_CHECK(coop.startingDeck(0, registry) == p1 && coop.startingDeck(1, registry) == starterDeck(CharacterId::SmallFatFish));
}

} // namespace

void runSessionTests();

int main() {
    struct TestCase {
        const char* name;
        void (*fn)();
    };

    const TestCase cases[] = {
        {"testStableOfficialCardLists", testStableOfficialCardLists},
        {"testRewardsFromCustomRegistry", testRewardsFromCustomRegistry},
        {"testOfficialRelicCatalog", testOfficialRelicCatalog},
        {"testOpeningRelicOrderAndDrawLimit", testOpeningRelicOrderAndDrawLimit},
        {"testBastionHostSynergies", testBastionHostSynergies},
        {"testTurboFanAttackCounting", testTurboFanAttackCounting},
        {"testTurboFanDeferredAndLethalAttacks", testTurboFanDeferredAndLethalAttacks},
        {"testPayloadChipDirectAndMultiply", testPayloadChipDirectAndMultiply},
        {"testPayloadChipGroupAndTurnPowers", testPayloadChipGroupAndTurnPowers},
        {"testPayloadChipWeightLeakVictory", testPayloadChipWeightLeakVictory},
        {"testCoopRelicSourceIsolation", testCoopRelicSourceIsolation},
        {"testUpsBackupPowerZeroBlockAndEquipOrder", testUpsBackupPowerZeroBlockAndEquipOrder},
        {"testAutoBackupAndAdventureRelicPersistence", testAutoBackupAndAdventureRelicPersistence},
        {"testCustomAdventureStartingDeck", testCustomAdventureStartingDeck},
        {"testCustomDeckFallbacksAndCoopSlots", testCustomDeckFallbacksAndCoopSlots},
        {"testChineseCommandErrors", testChineseCommandErrors},
        {"testLocalizedBattleEvents", testLocalizedBattleEvents},
        {"testLargeBruteHalfHpBoundary", testLargeBruteHalfHpBoundary},
        {"testOfficialCatalogAndCharacters", testOfficialCatalogAndCharacters},
        {"testDirectOfficialEffects", testDirectOfficialEffects},
        {"testShieldDamageAndStrengthMultipliers", testShieldDamageAndStrengthMultipliers},
        {"testPoisonConditionAndMultiplication", testPoisonConditionAndMultiplication},
        {"testEnergyRoundsAndCopies", testEnergyRoundsAndCopies},
        {"testTurnPowersAndProxy", testTurnPowersAndProxy},
        {"testWeightLeakDeathChains", testWeightLeakDeathChains},
        {"testExhaustVersusPowerRemoval", testExhaustVersusPowerRemoval},
        {"testCompressionAndPendingValidation", testCompressionAndPendingValidation},
        {"testCoopSelectionResumesQueueAndTurn", testCoopSelectionResumesQueueAndTurn},
        {"testUpgradeDoesNotEscapeAdventureBattle", testUpgradeDoesNotEscapeAdventureBattle},
        {"testHotPatchTemporaryUpgrades", testHotPatchTemporaryUpgrades},
        {"testRollbackDrawTopAndLethal", testRollbackDrawTopAndLethal},
        {"testStarterStrikeAndDefendFlow", testStarterStrikeAndDefendFlow},
        {"testDrawDiscardReshuffleAndEmptyPiles", testDrawDiscardReshuffleAndEmptyPiles},
        {"testHandSizeLimitTen", testHandSizeLimitTen},
        {"testDeterministicSeedReplay", testDeterministicSeedReplay},
        {"testCommandValidationDebugFeedback", testCommandValidationDebugFeedback},
        {"testPoisonAndRetainBlockRules", testPoisonAndRetainBlockRules},
        {"testActionQueueTopVsBottomAndTriggerOrder", testActionQueueTopVsBottomAndTriggerOrder},
        {"testReactiveEnemyIntentUpdate", testReactiveEnemyIntentUpdate},
        {"testTwoPlayerSyncCoopTurn", testTwoPlayerSyncCoopTurn},
        {"testTwoPlayerTurnAdvancesWhenRemainingPlayerDiesMidPlay", testTwoPlayerTurnAdvancesWhenRemainingPlayerDiesMidPlay},
        {"testBattleEndedEmittedAfterCardMovedOnLethalPlay", testBattleEndedEmittedAfterCardMovedOnLethalPlay},
        {"testAllyBlockPreservesSourceAndTarget", testAllyBlockPreservesSourceAndTarget},
        {"testDefeatOnLastPlayerSelfDamageAndTurnStartPoison", testDefeatOnLastPlayerSelfDamageAndTurnStartPoison},
        {"testEndTurnHookLethalAndThornsEnemyTurnLethal", testEndTurnHookLethalAndThornsEnemyTurnLethal},
        {"testReentrancyRejectedDuringHook", testReentrancyRejectedDuringHook},
        {"testAdventureRunBranchingRewardAndVictory", testAdventureRunBranchingRewardAndVictory},
        {"testAdventureRunDefeatAndInvalidTransitions", testAdventureRunDefeatAndInvalidTransitions},
        {"testDamageModifierEdgeCasesAndOverflow", testDamageModifierEdgeCasesAndOverflow},
        {"testEndTurnChainedWeakAndTwoPlayerIndependentDecay", testEndTurnChainedWeakAndTwoPlayerIndependentDecay},
        {"testDynamicDamagePreviewMatchesActualDamage", testDynamicDamagePreviewMatchesActualDamage},
    };

    int passed = 0;
    int total = static_cast<int>(sizeof(cases) / sizeof(cases[0]));
    for (const auto& test : cases) {
        try {
            test.fn();
            std::cout << "[PASS] " << test.name << std::endl;
            ++passed;
        } catch (const std::exception& ex) {
            std::cerr << "[FAIL] " << test.name << ": " << ex.what() << std::endl;
        }
    }

    int runSessionTests(int& registered);
    int runTransportTests(int& registered);
    int runAct1RulesTests(int& registered);
    int runLanCoopTests(int& registered);
    passed += runSessionTests(total);
    passed += runTransportTests(total);
    passed += runAct1RulesTests(total);
    passed += runLanCoopTests(total);

    std::cout << "Summary: " << passed << "/" << total << " tests passed.\n";
    return passed == total ? 0 : 1;
}
