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
};

using game::CharacterId;

struct DebugBattleConfig {
    BattleMode mode = BattleMode::Solo;
    std::vector<CharacterId> characters = {CharacterId::BigFatFish};
    bool useTrialDeck = false;
    std::uint64_t seed = 2026ULL;
    game::MerchantPreset merchantPreset = game::MerchantPreset::DefaultDoubaoCenter;
    std::vector<std::vector<std::string>> customDecks;

    // Canonical slot layout shared by the picker and editor; custom decks belong
    // to a player slot, not to a character's reward pool.
    void normalizePlayerSlots() {
        if (characters.empty()) characters.push_back(CharacterId::BigFatFish);
        characters.resize(mode == BattleMode::Solo ? 1u : 2u, CharacterId::SmallFatFish);
        customDecks.resize(characters.size());
    }

    [[nodiscard]] bool hasCustomDeck(std::size_t player) const {
        return player < customDecks.size() && !customDecks[player].empty();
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
            auto pool = game::rewardPool(id);
            std::shuffle(pool.begin(), pool.end(), rng);
            const auto count = std::min<std::size_t>(6, pool.size());
            deck.insert(deck.end(), pool.begin(), pool.begin() + static_cast<std::ptrdiff_t>(count));
        }
        return deck;
    }
};

} // namespace spire
