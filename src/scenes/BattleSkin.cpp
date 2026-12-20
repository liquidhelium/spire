#include "scenes/BattleSkin.hpp"

#include "scenes/BattleMotionPlan.hpp"
#include "2d/CCActionEase.h"
#include "2d/CCActionInstant.h"
#include "2d/CCActionInterval.h"
#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCSprite.h"
#include "platform/CCFileUtils.h"
#include <Windows.h>
#include <cstdlib>
#include <algorithm>
#include <cmath>
#include <string_view>

namespace spire::battleui {
namespace {
using namespace cocos2d;

const Color4B ink{2, 4, 52, 255};
const Color4B white{241, 245, 255, 255};
const Color4B lime{200, 255, 0, 255};
const Color4B cyan{0, 255, 238, 255};
const Color4F panel{.025f, .035f, .21f, 1};

Label* caption(Node& parent, const std::string& text, Vec2 center, float font, float width,
               Color4B color = white, float maxHeight = 0, float atlasSize = 48.f) {
    // Cocos caches glyphs by font and size. Keep card names and costs separate
    // from the large changing vocabulary of effect descriptions.
    static const std::string bold = []() -> std::string {
        char windows[260]{};
        std::size_t length = 0;
        if (getenv_s(&length, windows, sizeof windows, "WINDIR") != 0 || !length) return {};
        auto path = std::string(windows) + "/Fonts/msyhbd.ttc";
        std::replace(path.begin(), path.end(), '\\', '/');
        return FileUtils::getInstance()->isFileExist(path) ? path : std::string{};
    }();
    auto* label = bold.empty() ? nullptr : Label::createWithTTF(text, bold, atlasSize);
    const float naturalScale = label ? font / atlasSize : .5f;
    if (!label) label = Label::createWithSystemFont(text, "Microsoft YaHei", font * 2);
    label->setHorizontalAlignment(TextHAlignment::CENTER);
    label->setTextColor(color);
    const Size actual = label->getContentSize();
    float scale = std::min(naturalScale, width / std::max(1.f, actual.width));
    if (maxHeight > 0) scale = std::min(scale, maxHeight / std::max(1.f, actual.height));
    label->setScale(scale);
    label->setPosition(center);
    parent.addChild(label);
    return label;
}

DrawNode* layer(Node& parent, int z = 0) {
    auto* draw = DrawNode::create();
    parent.addChild(draw, z);
    return draw;
}

void plate(DrawNode& draw, Vec2 center, Size size, float cut, Color4F color) {
    float w = size.width / 2, h = size.height / 2;
    if (w <= 0 || h <= 0) return;
    float c = std::min({cut, w, h});
    Vec2 corners[]{{-w+c,-h}, {w-c,-h}, {w,-h+c}, {w,h-c}, {w-c,h}, {-w+c,h}, {-w,h-c}, {-w,-h+c}};
    for (auto& p : corners) p += center;
    draw.drawSolidPoly(corners, 8, color);
}

// Chinese descriptions include runtime values. Prefer line breaks between effects.
std::string effectText(std::string_view source, int columns) {
    if (source.ends_with("。")) source.remove_suffix(3);
    std::string result;
    int used = 0;
    for (std::size_t i = 0; i < source.size();) {
        const auto start = i++;
        while (i < source.size() && (source[i] & 0xc0) == 0x80) ++i;
        const auto ch = source.substr(start, i-start);
        if (ch == " ") continue;
        if ((ch == "，" || ch == "。") && used >= columns) {
            result += '\n';
            used = 0;
            continue;
        }
        const int units = ch.size() == 1 ? 1 : 2;
        if (used + units > 2 * columns && ch != "】" && ch != "）") {
            result += '\n';
            used = 0;
        }
        result += ch;
        used += units;
    }
    return result;
}

Node* keyFace(const std::string& title, Size size, bool primary, bool pressed) {
    auto* face = Node::create();
    face->setContentSize(size);
    face->setCascadeOpacityEnabled(true);
    const Vec2 center{size.width/2, size.height/2};
    auto* draw = layer(*face);
    const auto accent = pressed ? cyan : lime;
    if (primary) {
        plate(*draw, center, size, 7, Color4F(accent));
    } else {
        plate(*draw, center, size, 5, pressed ? Color4F{0, .44f, .62f, .6f} : Color4F{.2f, .28f, .74f, .19f});
        draw->drawSolidRect({8, 0}, {size.width-8, 1}, {.36f, .72f, 1, .64f});
    }
    caption(*face, title, center + Vec2{0, pressed ? -2.f : 0.f}, primary ? 20.f : 16.f,
            size.width - 14, primary ? ink : white, size.height - 8);
    return face;
}

void pile(Node& parent, float x, const std::string& title, std::size_t count) {
    auto* cards = layer(parent);
    cards->setPosition({x, 105});
    for (int i = 2; i >= 0; --i) {
        const Vec2 p{4.f - i*4.f, 4.f - i*4.f};
        plate(*cards, p, {54, 69}, 4, i == 0 ? Color4F(cyan) : Color4F{.26f, .54f, .64f, 1});
        plate(*cards, p, {51, 66}, 3, panel);
    }
    caption(*cards, std::to_string(count), {4, 4}, 26, 48, cyan);
    caption(parent, title, {x, 47}, 16, 96);
}

} // namespace

Node* cardFace(const session::CardView& card, Size size, bool playable) {
    auto* node = Node::create();
    node->setContentSize(size);
    node->setCascadeOpacityEnabled(true);
    const float w = size.width, h = size.height;
    auto* frame = layer(*node);
    plate(*frame, {0,-4}, size + Size{4, 4}, 9, {.0f,.0f,.06f,.65f});
    plate(*frame, {}, size, 8, playable ? Color4F(lime) : Color4F{.37f,.42f,.56f,1});
    plate(*frame, {}, size - Size{3,3}, 7, panel);

    // Sample just the illustration; costs and effect values come from the live snapshot.
    const Vec2 artCenter{0, .215f*h};
    const Size artSize{.935f*w, .52f*h};
    if (auto* art = Sprite::create(card.artPath)) {
        const auto sheet = art->getContentSize();
        art->setTextureRect({sheet.width*.048f, sheet.height*.137f, sheet.width*.904f, sheet.height*.534f});
        const auto crop = art->getContentSize();
        art->setScale(artSize.width/crop.width, artSize.height/crop.height);
        art->setPosition(artCenter);
        if (!playable) art->setColor({144, 151, 167});
        node->addChild(art);
    }

    const Vec2 costPos{-.37f*w, .407f*h};
    auto* trim = layer(*node);
    plate(*trim, costPos, {.25f*w, .17f*h}, 6, panel);
    plate(*trim, costPos, {.22f*w, .15f*h}, 4, playable ? Color4F(lime) : Color4F{.61f,.65f,.73f,1});
    caption(*node, card.isXCost ? "X" : std::to_string(card.cost), costPos, w*.16f, .21f*w, ink, 0, 52);
    caption(*node, card.name, {0, -.13f*h}, w*.129f, .88f*w,
            card.definitionId.ends_with('+') ? lime : white, 0, 36);
    trim->drawSolidRect({-.42f*w,-.208f*h}, {.42f*w,-.208f*h+1}, {.26f,.51f,.75f,.8f});
    const auto description = effectText(card.description, card.description.size() > 78 ? 12 : 9);
    caption(*node, description, {0, -.34f*h}, w*.099f, .88f*w, {212,228,255,255}, .215f*h, 28);
    if (!playable) plate(*layer(*node), {}, size, 8, {.02f,.02f,.12f,.29f});
    return node;
}

MenuItem* key(const std::string& title, Size size, const ccMenuCallback& callback, bool primary, bool enabled) {
    auto* item = MenuItemSprite::create(keyFace(title, size, primary, false), keyFace(title, size, primary, true), callback);
    item->setEnabled(enabled);
    if (!enabled) item->setOpacity(145);
    return item;
}

void roundPlate(Node& parent, int round) {
    auto* rule = layer(parent);
    for (float x : {461.f, 643.f})
        rule->drawSolidRect({x,784}, {x+48,786}, Color4F(lime));
    caption(parent, "第 " + std::to_string(round) + " 回合", {576, 785}, 21, 120, lime);
}

void console(Node& parent, int energy, int maxEnergy, std::size_t draw, std::size_t discard, std::size_t exhausted) {
    caption(parent, "能量", {76, 266}, 16, 104, lime);
    caption(parent, std::to_string(energy) + " / " + std::to_string(maxEnergy), {76, 230}, 30, 110);
    auto* meter = layer(parent);
    const int slots = std::clamp(maxEnergy, 1, 8);
    const float step = 98.f / slots;
    for (int i = 0; i < slots; ++i) {
        const float x = 27 + i * step;
        meter->drawSolidRect({x+2, 198}, {x+step-2, 206},
                             i < energy ? Color4F(lime) : Color4F{.22f,.26f,.45f,1});
    }
    pile(parent, 76, "抽牌堆", draw);
    pile(parent, 1076, "弃牌堆", discard);
    if (exhausted)
        caption(parent, "量化 " + std::to_string(exhausted), {1076, 168}, 15, 112, cyan);
}

void health(Node& parent, float x, float width, const std::string& name, int hp, int maxHp, int block, bool active) {
    const float left = x - width/2, right = x + width/2;
    const float ratio = std::clamp(static_cast<float>(hp) / std::max(1, maxHp), 0.f, 1.f);
    const auto accent = x < 576.f ? lime : cyan;
    auto* bar = layer(parent);
    bar->drawSolidRect({left,kHealthY-7}, {right,kHealthY+7}, {.16f,.18f,.36f,1});
    if (ratio > 0)
        bar->drawSolidRect({left,kHealthY-7}, {left+width*ratio,kHealthY+7}, Color4F(accent));
    for (int i = 1; i < 10; ++i) {
        const float tick = left + width*i/10.f;
        bar->drawSolidRect({tick,kHealthY-7}, {tick+1,kHealthY-2}, panel);
    }
    caption(parent, name, {left,kHealthY+29}, 21, width*.56f, active ? lime : white)->setAnchorPoint({0,.5f});
    caption(parent, std::to_string(hp) + " / " + std::to_string(maxHp),
            {right,kHealthY+29}, 18, width*.41f, accent)->setAnchorPoint({1,.5f});
    if (block > 0)
        caption(parent, "护盾 " + std::to_string(block), {right,kHealthY-33}, 16, 78, cyan)->setAnchorPoint({1,.5f});
}

void intent(Node& parent, Vec2 pos, const std::string& text) {
    caption(parent, text, pos, 17, 130, {255, 180, 113, 255})->setAnchorPoint({0,.5f});
}

bool reducedMotion() {
    static const bool reduce = [] {
        BOOL animate = TRUE;
        return SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animate, 0) && !animate;
    }();
    return reduce;
}

void playPose(Sprite& actor, Pose pose) {
    if (pose == Pose::Idle) return;
    const auto& folder = actor.getName();
    const bool player = folder.starts_with("characters/");
    const bool boss = folder.starts_with("enemies/boss");
    const char* frame = pose == Pose::Attack ? "attack.png" :
                        pose == Pose::Guard ? "guard.png" :
                        pose == Pose::Skill ? "skill.png" :
                        pose == Pose::Hurt ? "hurt.png" : "defeat.png";
    auto* art = Sprite::create(folder + frame);
    if (!art) return;
    // The idle sprite is cropped for targeting. Action art uses the full canvas, registered
    // against the same baseline, so extended arms, tails and particle trails are never cut off.
    const auto crop = actor.getTextureRect();
    const auto canvas = art->getContentSize();
    art->setAnchorPoint({crop.getMidX() / canvas.width, 1 - (boss ? 704.f : 588.f) / canvas.height});
    const Vec2 feet{crop.size.width/2, 2};
    art->setPosition(feet);
    actor.stopAllActions();
    actor.setPositionY(kGroundY + crop.size.height * actor.getScale()/2);
    actor.setOpacity(0);
    constexpr int poseTag = 240;
    if (auto* old = actor.getChildByTag(poseTag)) old->removeFromParent();
    actor.addChild(art, 0, poseTag);
    const float direction = player ? 1.f : -1.f;
    const float amount = reducedMotion() ? 0.f : 1.f;
    const float duration = poseDuration(pose);
    if (pose == Pose::Defeat) {
        art->setOpacity(210);
        return;
    }

    const bool strike = pose == Pose::Attack;
    const bool hit = pose == Pose::Hurt;
    const float windup = strike ? .06f : 0.f;
    const float impact = hit ? .06f : .09f;
    const float hold = hit ? .04f : .08f;
    const Vec2 shift = strike ? Vec2{direction * 44,5} : hit ? Vec2{-direction * 30,3} :
                       pose == Pose::Guard ? Vec2{-7,0} : Vec2{10,10};
    const Color3B flash = hit ? Color3B{255,135,123} : pose == Pose::Guard ? Color3B{179,222,255} :
                          pose == Pose::Skill ? Color3B{255,230,171} : Color3B::WHITE;
    const float scale = 1 + amount * (pose == Pose::Guard || pose == Pose::Skill ? .05f : .015f);
    const float recover = duration - windup - impact - hold;
    art->runAction(Sequence::create(
        EaseSineOut::create(MoveTo::create(windup, feet - Vec2{direction * 12 * amount,0} * (strike ? 1.f : 0.f))),
        EaseSineOut::create(Spawn::create(MoveTo::create(impact,feet + shift*amount),
            ScaleTo::create(impact,scale),TintTo::create(impact,flash.r,flash.g,flash.b),nullptr)),
        DelayTime::create(hold),
        EaseSineInOut::create(Spawn::create(MoveTo::create(recover,feet),ScaleTo::create(recover,1),
            TintTo::create(recover,255,255,255),nullptr)),
        CallFunc::create([&actor]{ actor.setOpacity(255); }),RemoveSelf::create(),nullptr));
}

Sprite* actor(Node& parent, float x, const std::string& folder, bool crowded, bool defeated) {
    const bool player = folder.starts_with("characters/");
    Rect crop;
    if (folder.starts_with("characters/small")) crop = {258,158,274,432};
    else if (player) crop = {107,41,443,549};
    else if (folder.starts_with("enemies/ban")) crop = {128,58,511,535};
    else if (folder.starts_with("enemies/boss")) crop = {99,30,699,680};
    else crop = {136,137,471,454};
    auto* sprite = Sprite::create(folder+"idle.png", crop);
    if (!sprite) return nullptr;
    sprite->setName(folder);
    sprite->setCascadeOpacityEnabled(false);
    const float height = crowded ? 210.f : (player ? 254.f : 238.f);
    const float scale = std::min(height / crop.size.height, (crowded ? 210.f : 270.f)/crop.size.width);
    sprite->setScale(scale);
    sprite->setPosition({x, kGroundY + scale*crop.size.height/2});
    auto* shadow = layer(parent, -1);
    shadow->setPosition({x,kGroundY+5});
    shadow->setScaleY(.108f);
    const float radius = crop.size.width*scale*.47f;
    shadow->drawSolidCircle({},radius+9,0,48,{.02f,.05f,.13f,.24f});
    shadow->drawSolidCircle({},radius,0,48,{.02f,.05f,.13f,.45f});
    parent.addChild(sprite);
    if (defeated) playPose(*sprite, Pose::Defeat);
    else if (!reducedMotion()) {
        const float period = player ? .95f : 1.2f;
        const float lift = player ? 3.f : 2.f;
        sprite->runAction(RepeatForever::create(Sequence::create(
            EaseSineInOut::create(MoveBy::create(period,{0,lift})),
            EaseSineInOut::create(MoveBy::create(period,{0,-lift})),nullptr)));
    }
    return sprite;
}

Node* reticle(Node& parent, Sprite& sprite) {
    auto* marker = Node::create();
    parent.addChild(marker, -1);
    marker->setPosition(sprite.getPosition());
    const auto size = sprite.getContentSize() * sprite.getScale();
    const float w = size.width*.47f, h = size.height*.41f;
    auto* draw = layer(*marker);
    auto stroke = [&](Vec2 a, Vec2 b) {
        draw->drawSegment(a, b, 8, {.78f,1,0,.18f});
        draw->drawSegment(a, b, 3, Color4F(lime));
    };
    for (float dx : {-1.f, 1.f}) for (float dy : {-1.f, 1.f}) {
        const Vec2 corner{dx*w,dy*h};
        stroke(corner - Vec2{dx*20,0}, corner - Vec2{dx*6,0});
        stroke(corner - Vec2{dx*6,0}, corner - Vec2{0,dy*6});
        stroke(corner - Vec2{0,dy*6}, corner - Vec2{0,dy*21});
    }
    const auto point = [&](float t) {
        return Vec2{w*std::cos(t), 5 - size.height/2 + 13*std::sin(t)};
    };
    for (int i=0; i<64; ++i)
        stroke(point(i*.09817477f),point((i+1)*.09817477f));
    // Additive silhouettes make a rim that follows the original sprite's alpha.
    for (int i=0; i<12; ++i) {
        const float angle = i*.5235988f;
        auto* copy = Sprite::createWithTexture(sprite.getTexture(), sprite.getTextureRect());
        copy->setPosition({4*std::cos(angle),4*std::sin(angle)});
        copy->setColor({200,255,0});
        copy->setOpacity(175);
        copy->setBlendFunc(BlendFunc::ADDITIVE);
        copy->setScale(sprite.getScale());
        marker->addChild(copy);
    }
    return marker;
}

} // namespace spire::battleui
