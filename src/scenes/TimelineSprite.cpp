#include "scenes/TimelineSprite.hpp"

#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "base/CCDirector.h"
#include "platform/CCFileUtils.h"
#include "renderer/CCTextureCache.h"

#include <algorithm>
#include <new>
#include <utility>

namespace spire::battleui {
namespace {

using namespace cocos2d;

const assets::TimelineClip* findClipWithFallback(const assets::ActorTimeline& timeline, std::string_view clipId) {
    const std::string key(clipId);
    if (const auto it = timeline.clips.find(key); it != timeline.clips.end() && !it->second.frames.empty()) {
        return &it->second;
    }
    if (key != "hurt" && key != "defeat" && key != "idle") {
        if (const auto it = timeline.clips.find("attack"); it != timeline.clips.end() && !it->second.frames.empty()) {
            return &it->second;
        }
    }
    if (key != "idle") {
        if (const auto it = timeline.clips.find("hurt"); it != timeline.clips.end() && !it->second.frames.empty()) {
            return &it->second;
        }
    }
    if (const auto it = timeline.clips.find("idle"); it != timeline.clips.end() && !it->second.frames.empty()) {
        return &it->second;
    }
    for (const auto& [id, clip] : timeline.clips) {
        (void)id;
        if (!clip.frames.empty()) {
            return &clip;
        }
    }
    return nullptr;
}

std::string resolveStaticPosePath(const std::string& folder, std::string_view clipId) {
    auto* fu = FileUtils::getInstance();
    auto exists = [fu, &folder](std::string_view fileName) -> std::string {
        std::string full = folder + std::string(fileName);
        return fu->isFileExist(full) ? full : std::string{};
    };

    if (clipId == "idle") {
        return exists("idle.png");
    }
    if (clipId == "attack") {
        if (auto p = exists("attack.png"); !p.empty()) return p;
    } else if (clipId == "guard" || clipId == "defend" || clipId == "block") {
        if (auto p = exists("guard.png"); !p.empty()) return p;
    } else if (clipId == "skill" || clipId == "cast" || clipId == "buff") {
        if (auto p = exists("skill.png"); !p.empty()) return p;
    } else if (clipId == "hurt" || clipId == "hit") {
        if (auto p = exists("hurt.png"); !p.empty()) return p;
    } else if (clipId == "defeat") {
        if (auto p = exists("defeat.png"); !p.empty()) return p;
        if (auto p = exists("hurt.png"); !p.empty()) return p;
    } else {
        std::string custom = std::string(clipId) + ".png";
        if (auto p = exists(custom); !p.empty()) return p;
        if (auto p = exists("attack.png"); !p.empty()) return p;
    }
    return exists("idle.png");
}

} // namespace

TimelineSprite* TimelineSprite::createAnimated(std::string_view stableActorId, float targetHeight) {
    auto* node = new (std::nothrow) TimelineSprite();
    if (node && node->initAnimated(stableActorId, targetHeight)) {
        node->autorelease();
        return node;
    }
    delete node;
    return nullptr;
}

TimelineSprite* TimelineSprite::createStatic(std::string_view folder, float targetHeight, bool isPlayer) {
    auto* node = new (std::nothrow) TimelineSprite();
    if (node && node->initStatic(folder, targetHeight, isPlayer)) {
        node->autorelease();
        return node;
    }
    delete node;
    return nullptr;
}

bool TimelineSprite::initAnimated(std::string_view stableActorId, float targetHeight) {
    if (!Node::init()) {
        return false;
    }
    actorId_ = std::string(stableActorId);
    timeline_ = assets::Act1AssetCatalog::instance().actorTimeline(stableActorId);
    if (!timeline_ || timeline_->clips.empty()) {
        return false;
    }

    const float texW = static_cast<float>(std::max(1, timeline_->width));
    const float texH = static_cast<float>(std::max(1, timeline_->height));
    const float baseline = static_cast<float>(timeline_->baseline > 0 ? timeline_->baseline : timeline_->height);
    baseScale_ = targetHeight / std::max(1.0f, baseline);
    displaySize_ = Size(texW * baseScale_, texH * baseScale_);

    const float anchorY = 1.0f - (baseline / texH);
    sprite_ = Sprite::create();
    if (!sprite_) {
        return false;
    }
    sprite_->setAnchorPoint(Vec2(0.5f, anchorY));
    sprite_->setPosition(Vec2::ZERO);
    sprite_->setScale(baseScale_);
    addChild(sprite_);

    playIdle();
    scheduleUpdate();
    return true;
}

bool TimelineSprite::initStatic(std::string_view folder, float targetHeight, bool isPlayer) {
    if (!Node::init()) {
        return false;
    }
    staticFolder_ = std::string(folder);
    if (!staticFolder_.empty() && staticFolder_.back() != '/') {
        staticFolder_.push_back('/');
    }
    isPlayer_ = isPlayer;
    timeline_ = nullptr;

    const std::string idlePath = staticFolder_ + "idle.png";
    sprite_ = Sprite::create(idlePath);
    if (!sprite_) {
        return false;
    }

    const Size texSize = sprite_->getContentSize();
    const float texW = std::max(1.0f, texSize.width);
    const float texH = std::max(1.0f, texSize.height);
    const float baseline = texH * (588.0f / 640.0f);
    baseScale_ = targetHeight / std::max(1.0f, baseline);
    displaySize_ = Size(texW * baseScale_, texH * baseScale_);

    const float anchorY = 1.0f - (588.0f / 640.0f);
    sprite_->setAnchorPoint(Vec2(0.5f, anchorY));
    sprite_->setPosition(Vec2::ZERO);
    sprite_->setScale(baseScale_);
    addChild(sprite_);

    return true;
}

float TimelineSprite::playClip(std::string_view clipId, bool loop, std::function<void()> onComplete) {
    defeated_ = (clipId == "defeat");

    if (timeline_ != nullptr) {
        const auto* clip = findClipWithFallback(*timeline_, clipId);
        if (!clip || clip->frames.empty()) {
            if (onComplete) {
                onComplete();
            }
            return 0.0f;
        }
        activeClip_ = clip;
        activeClipId_ = clip->id;
        frameIndex_ = 0;
        frameElapsedMs_ = 0.0f;
        looping_ = loop;
        onComplete_ = std::move(onComplete);
        applyCurrentFrame();

        int totalMs = 0;
        for (const auto& f : clip->frames) {
            totalMs += std::max(1, f.durationMs);
        }
        return static_cast<float>(totalMs) / 1000.0f;
    }

    // Static 4-pose fallback
    if (!sprite_) {
        if (onComplete) {
            onComplete();
        }
        return 0.0f;
    }

    sprite_->stopAllActions();
    sprite_->setScale(baseScale_);
    sprite_->setOpacity(255);

    auto applyPoseTexture = [this](const std::string& path) {
        if (path.empty() || !sprite_) {
            return;
        }
        auto* tex = Director::getInstance()->getTextureCache()->addImage(path);
        if (tex) {
            sprite_->setTexture(tex);
            const Size sz = tex->getContentSize();
            sprite_->setTextureRect(Rect(0.0f, 0.0f, sz.width, sz.height));
        }
    };

    if (clipId == "idle") {
        applyPoseTexture(staticFolder_ + "idle.png");
        if (onComplete) {
            onComplete();
        }
        return 0.0f;
    }

    const std::string posePath = resolveStaticPosePath(staticFolder_, clipId);
    applyPoseTexture(posePath);

    if (defeated_) {
        sprite_->setOpacity(210);
        if (onComplete) {
            auto cb = std::move(onComplete);
            sprite_->runAction(Sequence::create(
                DelayTime::create(0.35f),
                CallFunc::create([cb = std::move(cb)]() { cb(); }),
                nullptr));
        }
        return 0.35f;
    }

    const std::string idlePath = staticFolder_ + "idle.png";
    auto cb = std::move(onComplete);
    sprite_->runAction(Sequence::create(
        ScaleTo::create(0.08f, baseScale_ * 1.06f),
        ScaleTo::create(0.12f, baseScale_),
        DelayTime::create(0.15f),
        CallFunc::create([this, idlePath, cb = std::move(cb)]() {
            if (sprite_) {
                auto* tex = Director::getInstance()->getTextureCache()->addImage(idlePath);
                if (tex) {
                    sprite_->setTexture(tex);
                    const Size sz = tex->getContentSize();
                    sprite_->setTextureRect(Rect(0.0f, 0.0f, sz.width, sz.height));
                }
                sprite_->setScale(baseScale_);
                sprite_->setOpacity(255);
            }
            if (cb) {
                cb();
            }
        }),
        nullptr));
    return 0.35f;
}

void TimelineSprite::playIdle() {
    playClip("idle", true, nullptr);
}

void TimelineSprite::playDefeat() {
    playClip("defeat", false, nullptr);
}

void TimelineSprite::playSequence(std::string_view firstClip, std::string_view secondClip) {
    std::string second(secondClip);
    playClip(firstClip, false, [this, second = std::move(second)]() {
        playClip(second, false, nullptr);
    });
}

void TimelineSprite::applyCurrentFrame() {
    if (!sprite_ || !activeClip_ || activeClip_->frames.empty()) {
        return;
    }
    const std::size_t idx = std::min(frameIndex_, activeClip_->frames.size() - 1);
    const auto& frame = activeClip_->frames[idx];
    auto* tex = Director::getInstance()->getTextureCache()->addImage(frame.path);
    if (tex) {
        sprite_->setTexture(tex);
        const Size sz = tex->getContentSize();
        sprite_->setTextureRect(Rect(0.0f, 0.0f, sz.width, sz.height));
        sprite_->setOpacity(255);
    }
}

void TimelineSprite::update(float dt) {
    if (!activeClip_ || activeClip_->frames.empty()) {
        return;
    }

    frameElapsedMs_ += dt * 1000.0f;
    while (activeClip_ && !activeClip_->frames.empty()) {
        const float curDur = static_cast<float>(std::max(1, activeClip_->frames[frameIndex_].durationMs));
        if (frameElapsedMs_ < curDur) {
            break;
        }
        frameElapsedMs_ -= curDur;
        ++frameIndex_;

        if (frameIndex_ >= activeClip_->frames.size()) {
            if (looping_) {
                frameIndex_ = 0;
                applyCurrentFrame();
            } else if (defeated_) {
                frameIndex_ = activeClip_->frames.size() - 1;
                frameElapsedMs_ = 0.0f;
                applyCurrentFrame();
                auto cb = std::move(onComplete_);
                onComplete_ = nullptr;
                if (cb) {
                    cb();
                }
                return;
            } else {
                auto cb = std::move(onComplete_);
                onComplete_ = nullptr;
                playIdle();
                if (cb) {
                    cb();
                }
                return;
            }
        } else {
            applyCurrentFrame();
        }
    }
}

} // namespace spire::battleui
