#include "game/Deck.hpp"

#include <cstdint>
#include <utility>

namespace spire::game {

void Deck::deterministicShuffle(std::vector<CardInstance>& cards, std::mt19937_64& rng) {
    if (cards.size() < 2) {
        return;
    }
    for (std::size_t i = cards.size() - 1; i > 0; --i) {
        const std::size_t j = static_cast<std::size_t>(rng() % static_cast<std::uint64_t>(i + 1));
        std::swap(cards[i], cards[j]);
    }
}

void Deck::addToDrawPile(CardInstance card) {
    drawPile_.push_back(std::move(card));
}

void Deck::addToDiscardPile(CardInstance card) {
    discardPile_.push_back(std::move(card));
}

void Deck::addToExhaustPile(CardInstance card) {
    exhaustPile_.push_back(std::move(card));
}

void Deck::shuffleDrawPile(std::mt19937_64& rng) {
    deterministicShuffle(drawPile_, rng);
}

DrawStepResult Deck::drawOne(std::mt19937_64& rng) {
    if (hand_.size() >= kMaxHandSize) {
        return {DrawOutcome::HandFull, false, std::nullopt};
    }

    bool reshuffled = false;
    if (drawPile_.empty()) {
        if (discardPile_.empty()) {
            return {DrawOutcome::BothPilesEmpty, false, std::nullopt};
        }
        drawPile_.insert(drawPile_.end(),
                         std::make_move_iterator(discardPile_.begin()),
                         std::make_move_iterator(discardPile_.end()));
        discardPile_.clear();
        deterministicShuffle(drawPile_, rng);
        reshuffled = true;
    }

    CardInstance drawn = std::move(drawPile_.back());
    drawPile_.pop_back();
    hand_.push_back(drawn);
    return {DrawOutcome::Drawn, reshuffled, drawn};
}

const CardInstance* Deck::findInHand(CardInstanceId uid) const {
    for (const auto& card : hand_) {
        if (card.uid == uid) {
            return &card;
        }
    }
    return nullptr;
}

std::optional<CardInstance> Deck::removeFromHand(CardInstanceId uid) {
    for (auto it = hand_.begin(); it != hand_.end(); ++it) {
        if (it->uid == uid) {
            CardInstance removed = std::move(*it);
            hand_.erase(it);
            return removed;
        }
    }
    return std::nullopt;
}

std::vector<CardInstance> Deck::discardHand() {
    std::vector<CardInstance> discarded;
    discarded.reserve(hand_.size());
    for (auto& card : hand_) {
        discardPile_.push_back(card);
        discarded.push_back(std::move(card));
    }
    hand_.clear();
    return discarded;
}

} // namespace spire::game
