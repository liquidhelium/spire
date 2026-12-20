#pragma once

#include "scenes/Act1AssetCatalog.hpp"
#include "2d/CCNode.h"
#include "2d/CCSprite.h"

#include <functional>
#include <string>
#include <string_view>

namespace spire::battleui {

class TimelineSprite final : public cocos2d::Node {
public:
    // Creates an animated sprite from "actors/<stableActorId>/timeline.json"
    static TimelineSprite* createAnimated(std::string_view stableActorId, float targetHeight);
    // Creates a static 4-pose enemy/character fallback sprite from folder (e.g. "enemies/ban_enforcer/sprites/")
    static TimelineSprite* createStatic(std::string_view folder, float targetHeight, bool isPlayer = false);

    // Plays a named clip from timeline.json (or static pose fallback).
    // Returns total clip duration in seconds (0 if not found).
    float playClip(std::string_view clipId, bool loop = false, std::function<void()> onComplete = nullptr);
    void playIdle();
    void playDefeat();

    // Plays two clips back-to-back (e.g., merchant "collect" -> "deal" or "relic")
    void playSequence(std::string_view firstClip, std::string_view secondClip);

    [[nodiscard]] const std::string& actorId() const { return actorId_; }
    [[nodiscard]] cocos2d::Sprite* currentSprite() const { return sprite_; }
    [[nodiscard]] bool isAnimated() const { return timeline_ != nullptr; }
    [[nodiscard]] cocos2d::Size displaySize() const { return displaySize_; }

    void update(float dt) override;

private:
    bool initAnimated(std::string_view stableActorId, float targetHeight);
    bool initStatic(std::string_view folder, float targetHeight, bool isPlayer);
    void applyCurrentFrame();

    std::string actorId_;
    std::string staticFolder_;
    bool isPlayer_ = false;
    const assets::ActorTimeline* timeline_ = nullptr;
    const assets::TimelineClip* activeClip_ = nullptr;
    std::string activeClipId_;
    std::size_t frameIndex_ = 0;
    float frameElapsedMs_ = 0.0f;
    bool looping_ = true;
    bool defeated_ = false;
    float baseScale_ = 1.0f;
    cocos2d::Size displaySize_;
    std::function<void()> onComplete_;
    cocos2d::Sprite* sprite_ = nullptr;
};

} // namespace spire::battleui
