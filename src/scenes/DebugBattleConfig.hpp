#pragma once

#include "spire/game/run/Adventure.hpp"

#include <algorithm>

#include <cstdint>
#include <string>
#include <vector>

namespace spire {

enum class BattleMode {
    Solo,
    Coop,
     DebugSolo,
};

using game::CharacterId;

struct DebugBattleConfig {
    BattleMode mode = BattleMode::Solo;
    std::vector<CharacterId> characters = {CharacterId::BigFatFish};
    bool useTrialDeck = false;
    std::uint64_t seed = 2026ULL;
    std::vector<std::vector<std::string>> customDecks;
 
     [[nodiscard]] bool isDebug() const { return mode != BattleMode::Solo; }

    // Canonical slot layout shared by the picker and editor; custom decks belong
    // to a player slot, not to a character's reward pool.
    void normalizePlayerSlots() {
        if (characters.empty()) characters.push_back(CharacterId::BigFatFish);
         characters.resize(mode == BattleMode::Coop ? 2u : 1u, CharacterId::SmallFatFish);
        customDecks.resize(characters.size());
    }

    [[nodiscard]] bool hasCustomDeck(std::size_t player) const {
         return isDebug() && player < customDecks.size() && !customDecks[player].empty();
    }

    [[nodiscard]] std::vector<std::string> startingDeck(std::size_t player, const game::CardRegistry& registry) const {
        if (hasCustomDeck(player)) {
            auto custom = registry.filterDeckIds(customDecks[player]);
            if (!custom.empty()) return custom;
        }
        const auto id = characters.at(player);
        auto deck = game::starterDeck(id);
        if (mode == BattleMode::Coop && useTrialDeck) {
            // An untouched player's preview and actual deal must agree, even if
            // the other slot changes between trial and custom.
            std::mt19937_64 rng(seed + player);
            auto pool = game::rewardPool(id, registry);
            std::shuffle(pool.begin(), pool.end(), rng);
            const auto count = std::min<std::size_t>(6, pool.size());
            deck.reserve(deck.size() + count);
            for (std::size_t i = 0; i < count; ++i) deck.push_back(pool[i]->id);
        }
        return deck;
    }
};

} // namespace spire
