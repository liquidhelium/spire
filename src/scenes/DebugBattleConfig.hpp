#pragma once

#include <cstdint>
#include <vector>

namespace spire {

enum class BattleMode {
    Solo,
    Coop,
};

enum class CharacterPreset {
    Vanguard,
    Alchemist,
};

struct DebugBattleConfig {
    BattleMode mode = BattleMode::Solo;
    std::vector<CharacterPreset> characters = {CharacterPreset::Vanguard};
    bool useExtendedDeck = false;
    std::uint64_t seed = 2026ULL;
};

[[nodiscard]] inline const char* characterName(CharacterPreset preset) {
    switch (preset) {
    case CharacterPreset::Vanguard:
        return "Vanguard";
    case CharacterPreset::Alchemist:
        return "Alchemist";
    }
    return "Hero";
}

[[nodiscard]] inline int characterMaxHp(CharacterPreset preset) {
    switch (preset) {
    case CharacterPreset::Vanguard:
        return 80;
    case CharacterPreset::Alchemist:
        return 70;
    }
    return 75;
}

[[nodiscard]] inline const char* characterSummary(CharacterPreset preset) {
    switch (preset) {
    case CharacterPreset::Vanguard:
        return "HP 80 | Energy 3\nPlaceholder Role A\nExt: Barricade + Cover";
    case CharacterPreset::Alchemist:
        return "HP 70 | Energy 3\nPlaceholder Role B\nExt: Poison Dart + Skim";
    }
    return "";
}

} // namespace spire
