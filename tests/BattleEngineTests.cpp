#include "game/Action.hpp"
#include "game/BattleEngine.hpp"
#include "game/BattleEvent.hpp"
#include "game/Card.hpp"
#include "game/Combatant.hpp"

#include <cstdint>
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
    TEST_CHECK(enemy->intent.primaryValue == 7);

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
            return {"GuardAndStrike", 3, true, target};
        }
        void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override {
            engine.enqueueBottom(std::make_unique<GainBlockAction>(self.id, self.id, 10));
            engine.enqueueBottom(std::make_unique<DamageAction>(self.id, intent.preferredTargetId, intent.primaryValue, false));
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

    TEST_CHECK(engine.submitPlayCard({p1, poisonCard->uid, e1}).ok);
    TEST_CHECK(enemy->statusStacks(StatusType::Poison) == 4);

    TEST_CHECK(engine.submitPlayCard({p1, barricadeCard->uid, std::nullopt}).ok);
    TEST_CHECK(player->statusStacks(StatusType::RetainBlock) == 1);
    TEST_CHECK(player->block == 5);
    TEST_CHECK(player->deck.exhaustPile().size() == 1);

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
    class EnrageOnHalfHpAI final : public IEnemyAI {
    public:
        EnemyIntent decideIntent(const BattleEngine& engine, const EnemyState& self) override {
            const ActorId target = engine.players().front().id;
            if (self.hp * 2 <= self.maxHp) {
                return {"EnragedSmash", 14, true, target};
            }
            return {"LightPoke", 4, true, target};
        }
        void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override {
            engine.enqueueBottom(std::make_unique<DamageAction>(self.id, intent.preferredTargetId, intent.primaryValue, false));
        }
        bool refreshIntentOnStateChange(const BattleEngine&,
                                        const EnemyState& self,
                                        EnemyIntent& intent) override {
            if (self.hp * 2 <= self.maxHp && intent.label != "EnragedSmash") {
                intent.label = "EnragedSmash";
                intent.primaryValue = 14;
                return true;
            }
            return false;
        }
    };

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
        .ai = std::make_unique<EnrageOnHalfHpAI>(),
    });

    TEST_CHECK(engine.startBattle().ok);
    const auto* enemy = engine.findEnemy(e1);
    TEST_CHECK(enemy->intent.label == "LightPoke");
    TEST_CHECK(enemy->intent.primaryValue == 4);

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
    TEST_CHECK(enemy->intent.primaryValue == 14);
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
            .name = "Alchemist",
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
        .name = "Vanguard",
        .maxHp = 80,
        .maxEnergy = 3,
        .drawPerTurn = 5,
        .starterDeckIds = {"ally_shield"},
        .passive = nullptr,
        .relics = std::move(p1Relics),
    });
    const ActorId p2 = engine.addPlayer(PlayerSetup{
        .name = "Alchemist",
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
                return {"SpitVenom", 3, false, engine.players().front().id};
            }
            void enqueueIntentActions(BattleEngine& engine, EnemyState& self, const EnemyIntent& intent) override {
                engine.enqueueBottom(std::make_unique<ApplyStatusAction>(
                    self.id, intent.preferredTargetId, StatusType::Poison, intent.primaryValue));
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

} // namespace

int main() {
    struct TestCase {
        const char* name;
        void (*fn)();
    };

    const TestCase cases[] = {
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
    };

    int passed = 0;
    const int total = static_cast<int>(sizeof(cases) / sizeof(cases[0]));
    for (const auto& test : cases) {
        try {
            test.fn();
            std::cout << "[PASS] " << test.name << '\n';
            ++passed;
        } catch (const std::exception& ex) {
            std::cerr << "[FAIL] " << test.name << ": " << ex.what() << '\n';
        }
    }

    std::cout << "Summary: " << passed << "/" << total << " tests passed.\n";
    return passed == total ? 0 : 1;
}
