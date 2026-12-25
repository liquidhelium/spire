#pragma once

#include "scenes/Act1AssetCatalog.hpp"
#include "2d/CCNode.h"

#include <chrono>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace spire::battleui {

class VfxOverlay final : public cocos2d::Node {
public:
    static VfxOverlay* create();

    // Plays a V2 card or enemy-action effect sprite sheet at position (with optional delay seconds).
    void playV2Card(std::string_view cardDefId, cocos2d::Vec2 pos, float scale = 1.0f, float delay = 0.0f);
    void playV2EnemyAction(std::string_view actionKey, cocos2d::Vec2 pos, float scale = 1.0f, float delay = 0.0f);

    // Plays a V3 system effect (e.g. "damage", "critical", "block", "break", "heal", "energy", "draw", "win", "lose", "coins", "relic", "scrap", "elite", "boss").
    void playV3(std::string_view clipName, cocos2d::Vec2 pos, float scale = 1.0f, float delay = 0.0f);

    // Spawns floating digits from vfx/v3/digits.png.
    // colorRow: 0=red (HP damage), 1=gold (crit/gold), 2=cyan (block), 3=green (heal), 4=purple (poison/status).
    void spawnDigits(int value, int colorRow, cocos2d::Vec2 pos, std::string_view prefix = "", float delay = 0.0f);

    // Plays a looping V3 status aura attached to a parent node (e.g. actor overlay).
    static cocos2d::Node* createStatusAura(game::StatusType status, float scale = 0.42f);

private:
    bool init() override;
    void spawnClipNode(const assets::VfxClipDef& clip, cocos2d::Vec2 pos, float scale, float delay);

    struct PendingClip {
        cocos2d::Vec2 position;
        float scale, delay;
        std::chrono::steady_clock::time_point requested;
    };
    std::unordered_map<const assets::VfxClipDef*, std::vector<PendingClip>> pending_;
};

} // namespace spire::battleui
