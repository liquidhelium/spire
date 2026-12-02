#pragma once

#include "2d/CCNode.h"

#include <array>
#include <random>

namespace cocos2d {
class Sprite;
}

namespace spire {

class MainMenuDecorations final : public cocos2d::Node {
public:
    CREATE_FUNC(MainMenuDecorations);
    bool init() override;
    void beginEntrance();
    void layout(cocos2d::Size canvas, float uiScale, float artworkScale);

private:
    struct ArtworkLayer {
        cocos2d::Sprite* original = nullptr;
        cocos2d::Sprite* mask = nullptr;

        bool init(cocos2d::Node& parent, const char* stem, cocos2d::Vec2 position);
        void showAt(float time);
    };

    enum class LimePhase { Inactive, Drifting, Flashing, Exiting };

    struct LimeCross {
        cocos2d::Sprite* sprite = nullptr;
        LimePhase phase = LimePhase::Inactive;
        float remaining = 0.0f;
    };

    void update(float dt) override;
    void updateEntrance();
    void spawnLimeCross();
    void updateRedCross();
    float randomBetween(float low, float high);

    cocos2d::Node* artwork_ = nullptr;
    cocos2d::Node* limeLayer_ = nullptr;
    cocos2d::Node* red_ = nullptr;
    std::array<ArtworkLayer, 9> artworkLayers_{};
    ArtworkLayer redLayer_;
    std::array<LimeCross, 4> limeCrosses_{};
    std::mt19937 rng_{std::random_device{}()};
    std::array<float, 4> redPhases_{};
    cocos2d::Size field_;
    cocos2d::Vec2 redOrigin_;
    float artworkScale_ = 1.0f;
    float untilSpawn_ = 0.0f;
    float elapsed_ = 0.0f;
};

} // namespace spire
