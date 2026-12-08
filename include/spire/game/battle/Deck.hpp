#pragma once

#include "spire/game/battle/Card.hpp"

#include <cstddef>
#include <optional>
#include <random>
#include <vector>

namespace spire::game {

enum class DrawOutcome {
    Drawn,
    HandFull,
    BothPilesEmpty,
};

struct DrawStepResult {
    DrawOutcome outcome = DrawOutcome::BothPilesEmpty;
    bool reshuffled = false;
    std::optional<CardInstance> card;
};

class Deck {
public:
    static constexpr std::size_t kMaxHandSize = 10;

    void addToDrawPile(CardInstance card);
    void addToDiscardPile(CardInstance card);
    void addToExhaustPile(CardInstance card);

    void shuffleDrawPile(std::mt19937_64& rng);
    DrawStepResult drawOne(std::mt19937_64& rng);

    [[nodiscard]] const CardInstance* findInHand(CardInstanceId uid) const;
    std::optional<CardInstance> removeFromHand(CardInstanceId uid);
    std::optional<CardInstance> removeFromDiscard(CardInstanceId uid);
    void addToDrawPileTop(CardInstance card) { addToDrawPile(card); }
    bool upgradeInHand(CardInstanceId uid, const CardDef* upgradedDef);
    std::vector<CardInstance> discardHand();

    [[nodiscard]] const std::vector<CardInstance>& drawPile() const { return drawPile_; }
    [[nodiscard]] const std::vector<CardInstance>& hand() const { return hand_; }
    [[nodiscard]] const std::vector<CardInstance>& discardPile() const { return discardPile_; }
    [[nodiscard]] const std::vector<CardInstance>& exhaustPile() const { return exhaustPile_; }

private:
    static void deterministicShuffle(std::vector<CardInstance>& cards, std::mt19937_64& rng);

    std::vector<CardInstance> drawPile_;
    std::vector<CardInstance> hand_;
    std::vector<CardInstance> discardPile_;
    std::vector<CardInstance> exhaustPile_;
};

} // namespace spire::game
