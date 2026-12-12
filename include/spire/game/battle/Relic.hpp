#pragma once

#include "spire/game/battle/Combatant.hpp"
#include "spire/game/battle/Types.hpp"

#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace spire::game {

enum class RelicRarity {
    Starter,
    Common,
    Uncommon,
    Rare,
};

[[nodiscard]] constexpr const char* toString(RelicRarity value) {
    switch (value) {
    case RelicRarity::Starter: return "Starter";
    case RelicRarity::Common: return "Common";
    case RelicRarity::Uncommon: return "Uncommon";
    case RelicRarity::Rare: return "Rare";
    }
    return "Unknown";
}

[[nodiscard]] constexpr const char* toDisplayName(RelicRarity value) {
    switch (value) {
    case RelicRarity::Starter: return "初始";
    case RelicRarity::Common: return "普通";
    case RelicRarity::Uncommon: return "罕见";
    case RelicRarity::Rare: return "稀有";
    }
    return "未知";
}

struct RelicDef {
    std::string id;
    std::string name;
    std::string description;
    CardPool pool = CardPool::Shared;
    RelicRarity rarity = RelicRarity::Common;
    TriggerTiming trigger = TriggerTiming::OnBattleStart;
    std::string triggerLabel;
    std::string iconPath;
    bool hasCounter = false;
};

class RelicRegistry {
public:
    using Factory = std::function<std::unique_ptr<IRelic>(const RelicDef&)>;

    bool registerRelic(RelicDef def, Factory factory);
    [[nodiscard]] const RelicDef* find(std::string_view id) const;
    [[nodiscard]] std::unique_ptr<IRelic> create(std::string_view id) const;
    [[nodiscard]] std::vector<const RelicDef*> listRelics() const;
    [[nodiscard]] std::vector<std::string> filterRelicIds(const std::vector<std::string>& ids) const;

    [[nodiscard]] static RelicRegistry createOfficialRegistry();

private:
    struct Entry {
        RelicDef def;
        Factory factory;
    };

    std::unordered_map<std::string, Entry> entries_;
};

[[nodiscard]] std::string starterRelic(CharacterId id);
[[nodiscard]] const std::vector<std::string>& relicRewardPool();

} // namespace spire::game
