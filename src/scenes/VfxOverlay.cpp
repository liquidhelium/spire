#include "scenes/VfxOverlay.hpp"

#include "2d/CCActionEase.h"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "base/CCRefPtr.h"
#include "base/CCVector.h"
#include "renderer/CCTextureCache.h"

#include <algorithm>
#include <cstdlib>
#include <new>
#include <string>

namespace spire::battleui {
namespace {

using namespace cocos2d;

Sprite* createAnimatedClipSprite(Texture2D* tex, const assets::VfxClipDef& clip, float scale, float delay) {
    if (!tex) {
        return nullptr;
    }

    const int cols = std::max(1, clip.columns);
    const float w = static_cast<float>(std::max(1, clip.width));
    const float h = static_cast<float>(std::max(1, clip.height));

    const Rect firstRect(0.0f, 0.0f, w, h);
    auto* sprite = Sprite::createWithTexture(tex, firstRect);
    if (!sprite) {
        return nullptr;
    }
    sprite->setScale(scale);

    Vector<FiniteTimeAction*> steps;
    if (!clip.loop && delay > 0.0f) {
        sprite->setVisible(false);
        steps.pushBack(DelayTime::create(delay));
        steps.pushBack(Show::create());
    }

    const std::size_t frameCount = clip.frameStartMs.size();
    if (frameCount > 0) {
        for (std::size_t i = 0; i < frameCount; ++i) {
            const int col = static_cast<int>(i) % cols;
            const int row = static_cast<int>(i) / cols;
            const Rect rect(static_cast<float>(col) * w, static_cast<float>(row) * h, w, h);

            int durMs = 0;
            if (i + 1 < frameCount) {
                durMs = clip.frameStartMs[i + 1] - clip.frameStartMs[i];
            } else {
                durMs = clip.durationMs - clip.frameStartMs[i];
            }
            durMs = std::max(25, durMs);
            const float durSec = static_cast<float>(durMs) / 1000.0f;

            steps.pushBack(CallFunc::create([sprite, rect]() {
                sprite->setTextureRect(rect);
            }));
            steps.pushBack(DelayTime::create(durSec));
        }
    } else {
        const float durSec = static_cast<float>(std::max(25, clip.durationMs)) / 1000.0f;
        steps.pushBack(DelayTime::create(durSec));
    }

    if (clip.loop) {
        sprite->runAction(RepeatForever::create(Sequence::create(steps)));
    } else {
        steps.pushBack(RemoveSelf::create());
        sprite->runAction(Sequence::create(steps));
    }
    return sprite;
}

} // namespace

VfxOverlay* VfxOverlay::create() {
    auto* node = new (std::nothrow) VfxOverlay();
    if (node && node->init()) {
        node->autorelease();
        return node;
    }
    delete node;
    return nullptr;
}

bool VfxOverlay::init() {
    return Node::init();
}

void VfxOverlay::playV2Card(std::string_view cardDefId, Vec2 pos, float scale, float delay) {
    if (const auto* clip = assets::Act1AssetCatalog::instance().v2CardClip(cardDefId)) {
        spawnClipNode(*clip, pos, scale, delay);
    }
}

void VfxOverlay::playV2EnemyAction(std::string_view actionKey, Vec2 pos, float scale, float delay) {
    if (const auto* clip = assets::Act1AssetCatalog::instance().v2EnemyActionClip(actionKey)) {
        spawnClipNode(*clip, pos, scale, delay);
    }
}

void VfxOverlay::playV3(std::string_view clipName, Vec2 pos, float scale, float delay) {
    if (const auto* clip = assets::Act1AssetCatalog::instance().v3SystemClip(clipName)) {
        spawnClipNode(*clip, pos, scale, delay);
    }
}

void VfxOverlay::spawnClipNode(const assets::VfxClipDef& clip, Vec2 pos, float scale, float delay) {
    auto* cache = Director::getInstance()->getTextureCache();
    auto spawn = [this, &clip](Texture2D* tex, Vec2 point, float zoom, float wait) {
        if (auto* sprite = createAnimatedClipSprite(tex, clip, zoom, wait)) {
            sprite->setPosition(point);
            addChild(sprite);
        }
    };
    if (auto* tex = cache->getTextureForKey(clip.file)) {
        spawn(tex, pos, scale, delay);
        return;
    }

    // Decoding the first impact atlas synchronously stalls the card mid-dissolve.
    // All hits using the same catalog entry share one in-flight decode.
    auto& queue = pending_[&clip];
    queue.push_back({pos, scale, delay, std::chrono::steady_clock::now()});
    if (queue.size() > 1) return;
    cache->addImageAsync(clip.file, [overlay = RefPtr<VfxOverlay>(this), key = &clip, spawn](Texture2D* tex) {
        auto batch = overlay->pending_.extract(key);
        if (!tex || !overlay->isRunning()) return;
        const auto now = std::chrono::steady_clock::now();
        for (const auto& cue : batch.mapped()) {
            const float elapsed = std::chrono::duration<float>(now - cue.requested).count();
            spawn(tex, cue.position, cue.scale, std::max(0.f, cue.delay - elapsed));
        }
    });
}

void VfxOverlay::spawnDigits(int value, int colorRow, Vec2 pos, std::string_view prefix, float delay) {
    const auto& atlas = assets::Act1AssetCatalog::instance().digitsAtlas();
    auto* tex = Director::getInstance()->getTextureCache()->addImage(atlas.file);
    if (!tex) {
        return;
    }

    const std::string text = std::string(prefix) + std::to_string(std::abs(value));
    if (text.empty()) {
        return;
    }

    const int row = std::clamp(colorRow, 0, 4);
    const float cellW = static_cast<float>(std::max(1, atlas.width));
    const float cellH = static_cast<float>(std::max(1, atlas.height));
    constexpr float kDigitScale = 0.42f;
    const float advance = cellW * kDigitScale * 0.72f;
    const float startX = -0.5f * advance * static_cast<float>(text.size() - 1);

    auto* container = Node::create();
    if (!container) {
        return;
    }
    container->setPosition(pos);
    container->setCascadeOpacityEnabled(true);
    container->setScale(0.55f);

    for (std::size_t i = 0; i < text.size(); ++i) {
        const std::size_t glyphIndex = atlas.glyphs.find(text[i]);
        if (glyphIndex == std::string::npos) {
            continue;
        }
        const Rect rect(
            static_cast<float>(glyphIndex) * cellW,
            static_cast<float>(row) * cellH,
            cellW,
            cellH);
        auto* digitSprite = Sprite::createWithTexture(tex, rect);
        if (digitSprite) {
            digitSprite->setScale(kDigitScale);
            digitSprite->setPosition(Vec2(startX + static_cast<float>(i) * advance, 0.0f));
            container->addChild(digitSprite);
        }
    }

    auto* pop = Sequence::create(
        ScaleTo::create(0.10f, 1.15f),
        ScaleTo::create(0.10f, 1.0f),
        nullptr);
    auto* moveUp = EaseSineOut::create(MoveBy::create(0.72f, Vec2{0.0f, 54.0f}));
    auto* fade = Sequence::create(
        DelayTime::create(0.42f),
        FadeOut::create(0.30f),
        nullptr);
    auto* anim = Spawn::create(pop, moveUp, fade, nullptr);

    if (delay > 0.0f) {
        container->setVisible(false);
        container->runAction(Sequence::create(
            DelayTime::create(delay),
            Show::create(),
            anim,
            RemoveSelf::create(),
            nullptr));
    } else {
        container->runAction(Sequence::create(
            anim,
            RemoveSelf::create(),
            nullptr));
    }

    addChild(container);
}

Node* VfxOverlay::createStatusAura(game::StatusType status, float scale) {
    const std::string key = assets::Act1AssetCatalog::statusV3Key(status);
    if (key.empty()) {
        return nullptr;
    }
    const auto* clip = assets::Act1AssetCatalog::instance().v3SystemClip(key);
    if (!clip) {
        return nullptr;
    }
    assets::VfxClipDef auraClip = *clip;
    auraClip.loop = true;
    auto* tex = Director::getInstance()->getTextureCache()->addImage(clip->file);
    auto* sprite = createAnimatedClipSprite(tex, auraClip, scale, 0.0f);
    if (sprite) {
        sprite->setOpacity(175);
    }
    return sprite;
}

} // namespace spire::battleui
