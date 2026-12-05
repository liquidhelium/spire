#pragma once

#include <cstdint>
#include <string>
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
        return "测试角色·护盾";
    case CharacterPreset::Alchemist:
        return "测试角色·状态";
    }
    return "测试角色";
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

[[nodiscard]] inline std::string characterSummary(CharacterPreset preset, BattleMode mode, bool extended) {
    const std::string stats = "生命 " + std::to_string(characterMaxHp(preset)) + " | 能量 3\n";
    if (!extended) {
        return stats + "5×打击 + 5×防御";
    }
    if (mode == BattleMode::Solo) {
        return stats + "3×打击、3×防御、2×测试·力量\n2×测试·虚弱、1×测试·群体易伤";
    }
    return stats + "4×打击、4×防御；以下各 1 张：\n" + (preset == CharacterPreset::Vanguard
        ? "力量、群体易伤、留盾、友方护盾"
        : "虚弱、群体易伤、中毒、抽牌");
}

} // namespace spire
