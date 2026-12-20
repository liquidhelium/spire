#pragma once

#include "spire/game/battle/Combatant.hpp"
#include "spire/game/battle/Types.hpp"
#include "spire/game/run/Adventure.hpp"
#include "2d/CCSprite.h"

#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace spire::assets {

struct TimelineFrame {
    std::string path; // Relative resource path e.g. "actors/boss_dario/frames/f01.png"
    int durationMs = 100;
};

struct TimelineClip {
    std::string id;
    std::string title;
    std::vector<TimelineFrame> frames;
};

struct ActorTimeline {
    std::string actorId;
    int width = 768;
    int height = 640;
    int baseline = 588;
    std::unordered_map<std::string, TimelineClip> clips;
};

struct VfxClipDef {
    std::string key;
    std::string file; // Relative resource path e.g. "vfx/v2/token_strike.png"
    int width = 480;
    int height = 256;
    int columns = 6;
    int durationMs = 500;
    bool loop = false;
    std::string target;
    std::vector<int> impactMs;
    std::vector<int> frameStartMs;
};

struct DigitsAtlasDef {
    std::string file; // "vfx/v3/digits.png"
    int width = 80;
    int height = 100;
    std::string glyphs = "0123456789+-";
};

struct UiIconDef {
    std::string key;
    std::string name;
    std::string category;
    std::string polarity; // "positive", "negative", or ""
    int column = 0;
    int row = 0;
};

struct IconAtlasInfo {
    std::string file;
    int cell = 36;
    int padding = 2;
};

class Act1AssetCatalog {
public:
    static Act1AssetCatalog& instance();

    void ensureLoaded();

    [[nodiscard]] const ActorTimeline* actorTimeline(std::string_view stableActorId);
    [[nodiscard]] const VfxClipDef* v2CardClip(std::string_view cardDefId);
    [[nodiscard]] const VfxClipDef* v2EnemyActionClip(std::string_view actionKey);
    [[nodiscard]] const VfxClipDef* v3SystemClip(std::string_view clipName);
    [[nodiscard]] const DigitsAtlasDef& digitsAtlas();
    [[nodiscard]] const UiIconDef* uiIcon(std::string_view key);

    // Creates a cropped Sprite from icons/atlas/{24,32,64,128}.png (sizePx: 24, 32, 64, or 128).
    [[nodiscard]] cocos2d::Sprite* createIconSprite(std::string_view key, int sizePx = 32);

    // Stable ID helper mappings (never dispatch by Chinese display names).
    [[nodiscard]] static std::string intentIconKey(game::EnemyIntentKind kind);
    [[nodiscard]] static std::string statusIconKey(game::StatusType status);
    [[nodiscard]] static std::string statusTooltip(game::StatusType status);
    [[nodiscard]] static std::string statusV3Key(game::StatusType status);
    [[nodiscard]] static bool isPositiveStatus(game::StatusType status);
    [[nodiscard]] static std::string merchantActorId(game::MerchantId merchant);
    [[nodiscard]] static std::string staticEnemyFolder(std::string_view archetypeId);

private:
    Act1AssetCatalog() = default;
    void loadV2();
    void loadV3();
    void loadIcons();

    bool loaded_ = false;
    std::unordered_map<std::string, ActorTimeline> timelines_;
    std::unordered_map<std::string, VfxClipDef> v2ByFile_;
    std::unordered_map<std::string, VfxClipDef> v2Cards_;
    std::unordered_map<std::string, VfxClipDef> v2EnemyActions_;
    std::unordered_map<std::string, VfxClipDef> v3Clips_;
    DigitsAtlasDef digits_;
    std::unordered_map<int, IconAtlasInfo> iconAtlases_;
    std::unordered_map<std::string, UiIconDef> icons_;
};

} // namespace spire::assets
