#include "scenes/MainMenuDecorations.hpp"

#include "2d/CCSprite.h"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <string>

namespace spire {
namespace {

constexpr float assetScale = 0.5f; // PNGs are exported at 2×.
constexpr float limeSpeed = 90.0f;
constexpr float limeLeftInset = 180.0f;
constexpr float limeVerticalInset = 72.0f;
constexpr float flashHalfPeriod = 0.05f;
constexpr float flashDuration = 4.0f * flashHalfPeriod;
// Centre of the red cross relative to the centre of the SVG artwork; Y points up.
const cocos2d::Vec2 redArtworkOffset{368.0f, 246.0f};

struct ArtworkSpec {
    const char* stem;
    cocos2d::Vec2 offset;
    int entranceOrder;
};

// Cropped 2× exports in the source SVG's draw order.
const ArtworkSpec artworkSpecs[] = {
    {"main-menu/decor/blue-line-1", {-72.5f, 64.0f}, 5},
    {"main-menu/decor/blue-line-2", {-71.5f, -81.0f}, 6},
    {"main-menu/decor/blue-line-3", {-74.75f, 93.5f}, 4},
    {"main-menu/decor/blue-line-4", {-72.25f, 133.5f}, 3},
    {"main-menu/decor/blue-line-5", {-72.0f, 206.5f}, 2},
    {"main-menu/decor/blue-line-6", {-75.0f, 254.0f}, 1},
    {"main-menu/decor/blue-line-7", {-71.5f, 389.0f}, 0},
    {"main-menu/decor/red-form", {76.0f, -210.0f}, 7},
    {"main-menu/decor/blue-form", {98.5f, 0.0f}, 8},
};
constexpr float artworkStagger = 0.045f;
constexpr float firstMaskEnd = 0.075f;
constexpr float flashStart = 0.140f;
constexpr float artworkEntranceDuration = 0.190f;
constexpr int redEntranceOrder = 9;
constexpr float entranceEnd = redEntranceOrder * artworkStagger + artworkEntranceDuration;

} // namespace

bool MainMenuDecorations::ArtworkLayer::init(cocos2d::Node& parent, const char* stem, cocos2d::Vec2 position) {
    const std::string path = stem;
    original = cocos2d::Sprite::create(path + ".png");
    mask = cocos2d::Sprite::create(path + "-mask.png");
    if (!original || !mask) {
        return false;
    }

    mask->setColor({255, 40, 184});
    for (auto* sprite : {original, mask}) {
        sprite->setPosition(position);
        sprite->setScale(assetScale);
        sprite->setVisible(false);
        parent.addChild(sprite);
    }
    return true;
}

void MainMenuDecorations::ArtworkLayer::showAt(float time) {
    const bool showMask = (time >= 0.0f && time < firstMaskEnd) ||
                          (time >= flashStart && time < artworkEntranceDuration);
    mask->setVisible(showMask);
    original->setVisible(time >= 0.0f && !showMask);
}

bool MainMenuDecorations::init() {
    using namespace cocos2d;
    if (!Node::init()) {
        return false;
    }
    artwork_ = Node::create();
    limeLayer_ = Node::create();
    red_ = Node::create();
    if (!artwork_ || !limeLayer_ || !red_) {
        return false;
    }
    addChild(artwork_);
    addChild(limeLayer_);
    addChild(red_);

    static_assert(std::tuple_size_v<decltype(artworkLayers_)> == std::size(artworkSpecs));
    for (std::size_t i = 0; i < artworkLayers_.size(); ++i) {
        const auto& spec = artworkSpecs[i];
        if (!artworkLayers_[i].init(*artwork_, spec.stem, spec.offset)) {
            return false;
        }
    }
    if (!redLayer_.init(*red_, "main-menu/cross-red", Vec2::ZERO)) {
        return false;
    }

    for (auto& cross : limeCrosses_) {
        cross.sprite = Sprite::create("main-menu/cross-lime.png");
        if (!cross.sprite) {
            return false;
        }
        cross.sprite->setScale(assetScale);
        cross.sprite->setVisible(false);
        limeLayer_->addChild(cross.sprite);
    }
    for (auto& phase : redPhases_) {
        phase = randomBetween(0.0f, 2.0f * std::numbers::pi_v<float>);
    }
    scheduleUpdate();
    return true;
}

void MainMenuDecorations::beginEntrance() {
    elapsed_ = 0.0f;
    untilSpawn_ = 0.0f;
    for (auto& cross : limeCrosses_) {
        cross.phase = LimePhase::Inactive;
        cross.sprite->setVisible(false);
    }
    updateEntrance();
}

void MainMenuDecorations::updateEntrance() {
    for (std::size_t i = 0; i < artworkLayers_.size(); ++i) {
        artworkLayers_[i].showAt(elapsed_ - static_cast<float>(artworkSpecs[i].entranceOrder) * artworkStagger);
    }
    redLayer_.showAt(elapsed_ - redEntranceOrder * artworkStagger);
}

void MainMenuDecorations::layout(cocos2d::Size canvas, float uiScale, float artworkScale) {
    const cocos2d::Vec2 centre{canvas.width * 0.5f, canvas.height * 0.5f};
    artworkScale_ = artworkScale;
    artwork_->setPosition(centre);
    artwork_->setScale(artworkScale);
    redOrigin_ = centre + redArtworkOffset * artworkScale;
    red_->setScale(artworkScale);
    updateRedCross();

    const cocos2d::Size field{canvas.width / uiScale, canvas.height / uiScale};
    if (field_.width > 0.0f && field_.height > 0.0f && !field.equals(field_)) {
        for (auto& cross : limeCrosses_) {
            if (cross.phase != LimePhase::Inactive) {
                const auto pos = cross.sprite->getPosition();
                cross.sprite->setPosition(pos.x * field.width / field_.width,
                                          pos.y * field.height / field_.height);
            }
        }
    }
    field_ = field;
    limeLayer_->setScale(uiScale);
}

void MainMenuDecorations::update(float dt) {
    if (field_.width <= 0.0f || field_.height <= 0.0f) {
        return;
    }

    const bool entering = elapsed_ < entranceEnd;
    elapsed_ += dt;
    if (entering) {
        updateEntrance();
    }
    updateRedCross();
    if (elapsed_ < entranceEnd) {
        return;
    }

    for (auto& cross : limeCrosses_) {
        if (cross.phase == LimePhase::Inactive) {
            continue;
        }
        auto* sprite = cross.sprite;
        const float x = sprite->getPositionX() - limeSpeed * dt;
        const float halfWidth = sprite->getContentSize().width * assetScale * 0.5f;
        if (x + halfWidth <= 0.0f) {
            cross.phase = LimePhase::Inactive;
            sprite->setVisible(false);
            continue;
        }
        sprite->setPositionX(x);

        if (cross.phase == LimePhase::Exiting) {
            continue;
        }

        cross.remaining -= dt;
        if (cross.phase == LimePhase::Drifting) {
            if (cross.remaining > 0.0f) {
                continue;
            }
            cross.phase = LimePhase::Flashing;
            cross.remaining = flashDuration;
        }

        // Leave visibly through the window edge if a full flash sequence won't fit.
        const float t = cross.remaining;
        if (x - halfWidth <= limeSpeed * std::max(t, 0.0f)) {
            cross.phase = LimePhase::Exiting;
            sprite->setVisible(true);
        } else if (t <= 0.0f) {
            cross.phase = LimePhase::Inactive;
            sprite->setVisible(false);
        } else {
            // Off, on, off, on.
            sprite->setVisible((t <= 3.0f * flashHalfPeriod && t > 2.0f * flashHalfPeriod) ||
                               t <= flashHalfPeriod);
        }
    }

    untilSpawn_ -= dt;
    if (untilSpawn_ <= 0.0f) {
        spawnLimeCross();
        untilSpawn_ = randomBetween(0.65f, 1.25f);
    }
}

void MainMenuDecorations::spawnLimeCross() {
    for (auto& cross : limeCrosses_) {
        if (cross.phase != LimePhase::Inactive) {
            continue;
        }
        cross.phase = LimePhase::Drifting;
        cross.remaining = randomBetween(4.0f, 10.0f);
        cross.sprite->setPosition(randomBetween(limeLeftInset, field_.width),
                                  randomBetween(limeVerticalInset, field_.height - limeVerticalInset));
        cross.sprite->setVisible(true);
        return;
    }
}

void MainMenuDecorations::updateRedCross() {
    const float t = elapsed_;
    // Non-harmonic frequencies change direction and acceleration without sharp turns.
    const cocos2d::Vec2 drift{
        8.0f * std::sin(0.91f * t + redPhases_[0]) + 4.0f * std::sin(1.79f * t + redPhases_[1]),
        6.0f * std::sin(0.73f * t + redPhases_[2]) + 3.0f * std::sin(1.43f * t + redPhases_[3]),
    };
    const float ramp = std::min(t, 1.0f);
    red_->setPosition(redOrigin_ + drift * (artworkScale_ * ramp * ramp * (3.0f - 2.0f * ramp)));
}

float MainMenuDecorations::randomBetween(float low, float high) {
    return std::uniform_real_distribution<float>{low, high}(rng_);
}

} // namespace spire
