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

// Source rectangles in the transparent, 1536 x 1024 console texture.
const Rect roundFrame{35, 184, 629, 155};
const Rect healthFrame{32, 438, 639, 110};
const Rect meterFrame{72, 629, 558, 266};
const Rect parchment{693, 146, 442, 756};
const Rect amberKey{1159, 143, 338, 338};
const Rect deck{1183, 519, 292, 386};
const Color4B ink{38, 27, 46, 255};
const Color4B ivory{255, 248, 224, 255};

Sprite* part(Node& parent, const Rect& rect, Vec2 center, Size size) {
    auto* sprite = Sprite::create("backgrounds/battle_console.png", rect);
    if (sprite) {
        sprite->setScale(size.width / rect.size.width, size.height / rect.size.height);
        sprite->setPosition(center);
        parent.addChild(sprite);
    }
    return sprite;
}

Label* caption(Node& parent, const std::string& text, Vec2 center, float font, float width,
               Color4B color = ivory, float maxHeight = 0, float atlasSize = 48.f) {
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
    if (auto* sprite = part(*face, primary ? amberKey : meterFrame, center, size); sprite && pressed)
        sprite->setColor({205, 188, 165});
    caption(*face, title, center + Vec2{0, pressed ? -2.f : 1.f}, primary ? 26.f : 17.f,
            size.width * (primary ? .66f : .7f), primary ? Color4B{61, 28, 6, 255} : ivory);
    return face;
}

void pile(Node& parent, float x, const std::string& title, std::size_t count) {
    const auto center = Vec2{x, 155};
    if (auto* back = part(parent, deck, center, {89, 112})) {
        back->setRotation(6);
        if (count == 0) back->setColor({150, 157, 165});
    }
    const Vec2 labelCenter{x, 80};
    auto* frame = layer(parent);
    plate(*frame, labelCenter - Vec2{0, 3}, {110, 36}, 9, {.05f,.07f,.10f,.9f});
    plate(*frame, labelCenter, {110, 36}, 9, {.37f,.32f,.3f,1});
    plate(*frame, labelCenter, {106, 32}, 8, {.97f,.86f,.68f,1});
    plate(*frame, labelCenter, {102, 28}, 6, {.88f,.77f,.61f,1});
    caption(parent, title + " " + std::to_string(count), labelCenter, 18, 96, ink);
}

} // namespace

Node* cardFace(const session::CardView& card, Size size, bool playable) {
    auto* node = Node::create();
    node->setContentSize(size);
    node->setCascadeOpacityEnabled(true);
    const float w = size.width, h = size.height;
    plate(*layer(*node), {0,-5}, size, 11, {.02f,.03f,.05f,.7f});
    part(*node, parchment, Vec2::ZERO, size);

    // The original 1024 x 1536 sheets include static titles and costs. Only sample their artwork.
    const Vec2 artCenter{0, .19f*h};
    const Size artSize{.90f*w, .49f*h};
    if (auto* art = Sprite::create(card.artPath)) {
        const auto sheet = art->getContentSize();
        art->setTextureRect({sheet.width*.048f, sheet.height*.137f, sheet.width*.904f, sheet.height*.534f});
        const auto crop = art->getContentSize();
        art->setScale(artSize.width/crop.width, artSize.height/crop.height);
        art->setPosition(artCenter);
        if (!playable) art->setColor({144, 151, 167});
        node->addChild(art);
    }

    auto* trim = layer(*node);
    const Vec2 costPos{-.33f*w, .43f*h};
    const Size badge{.34f*w, .145f*h};
    plate(*trim, costPos - Vec2{0,2}, badge + Size{4,4}, 9, {.12f,.08f,.17f,.9f});
    plate(*trim, costPos, badge + Size{3,3}, 9, {1,.88f,.66f,1});
    plate(*trim, costPos, badge, 8, {.14f,.09f,.2f,1});
    plate(*trim, costPos, badge - Size{4,4}, 7, playable ? Color4F{.32f,.19f,.39f,1} : Color4F{.47f,.12f,.11f,1});
    caption(*node, card.isXCost ? "X" : std::to_string(card.cost), costPos, w*.188f, badge.width-6, ivory, 0, 52);
    caption(*node, card.name, {0, -.128f*h}, w*.16f, .865f*w,
            card.definitionId.ends_with('+') ? Color4B{15, 100, 77, 255} : ink, 0, 36);
    trim->drawSegment({-.4f*w,-.195f*h}, {.4f*w,-.195f*h}, .65f, {.36f,.23f,.15f,.76f});
    const auto description = effectText(card.description, card.description.size() > 78 ? 12 : 9);
    caption(*node, description, {0, -.312f*h}, w*.132f, .85f*w, ink, .23f*h, 28);
    if (!playable) plate(*layer(*node), {}, size, 12, {.04f,.06f,.12f,.29f});
    return node;
}

MenuItem* key(const std::string& title, Size size, const ccMenuCallback& callback, bool primary, bool enabled) {
    auto* item = MenuItemSprite::create(keyFace(title, size, primary, false), keyFace(title, size, primary, true), callback);
    item->setEnabled(enabled);
    if (!enabled) item->setOpacity(145);
    return item;
}

void roundPlate(Node& parent, int round) {
    part(parent, roundFrame, {576, 784}, {326, 68});
    caption(parent, "第 " + std::to_string(round) + " 回合", {576, 785}, 28, 151);
}

void console(Node& parent, int energy, int maxEnergy, std::size_t draw, std::size_t discard, std::size_t exhausted) {
    auto* tray = layer(parent);
    plate(*tray, {619,195}, {737,304}, 18, {.45f,.69f,.73f,.47f});
    plate(*tray, {619,197}, {737,304}, 18, {.02f,.05f,.07f,.91f});
    plate(*tray, {619,192}, {729,292}, 16, {.08f,.14f,.17f,.95f});
    part(parent, meterFrame, {132, 281}, {222,109});
    caption(parent, "能量", {84, 300}, 24, 61);
    caption(parent, std::to_string(energy) + "/" + std::to_string(maxEnergy), {173,299}, 34, 85);
    auto* battery = layer(parent);
    const int slots = std::clamp(maxEnergy, 1, 8);
    const float step = 158.f / slots;
    for (int i = 0; i < slots; ++i) {
        const float x = 132 + (i - (slots-1)*.5f)*step;
        const bool on = i < energy;
        const auto bar = [&](float pad, Color4F color) {
            const float half = step*.5f-5-pad, height = 12-pad;
            const Vec2 pts[]{{x-half-5,257-height},{x+half-5,257-height},
                             {x+half+5,257+height},{x-half+5,257+height}};
            battery->drawSolidPoly(pts, 4, color);
        };
        if (on) bar(-3, {1,.49f,.01f,.2f});
        bar(0, on ? Color4F{1,.51f,.02f,1} : Color4F{.41f,.44f,.45f,1});
        bar(2, on ? Color4F{1,.83f,.18f,1} : Color4F{.2f,.22f,.24f,1});
        if (on) bar(5, {1,.96f,.61f,.8f});
    }
    pile(parent, 67, "抽牌堆", draw);
    pile(parent, 186, "弃牌堆", discard);
    if (exhausted) {
        part(parent, meterFrame, {1071, 94}, {119, 41});
        caption(parent, "量化堆 " + std::to_string(exhausted), {1071,94}, 16, 94);
    }
}

void health(Node& parent, float x, float width, const std::string& name, int hp, int maxHp, int block, bool active) {
    const float y = 417;
    const Vec2 center{x,y};
    if (active) {
        auto* ring = layer(parent);
        plate(*ring, center, {width+5, 50}, 16, {1,.74f,.16f,1});
    }
    part(parent, healthFrame, center, {width,46});
    const float ratio = std::clamp(static_cast<float>(hp) / std::max(1, maxHp), 0.f, 1.f);
    const float barWidth = .53f*width;
    const float filled = ratio * barWidth;
    const Vec2 fill{x - width*.102f + filled/2, y+1};
    auto* bar = layer(parent);
    plate(*bar, fill, {filled,21}, 4, {.73f,.08f,.09f,1});
    plate(*bar, fill + Vec2{0,2}, {filled,17}, 4, {.86f,.14f,.14f,1});
    plate(*bar, fill + Vec2{0,8}, {filled-4,3}, 1, {1,.52f,.45f,.55f});
    caption(parent, name, {x-width*.284f,y+1}, 20, .28f*width, ink);
    caption(parent, std::to_string(hp) + "/" + std::to_string(maxHp), {x + width*.16f,y+2}, 19, .49f*width);
    if (block > 0) {
        const Vec2 pos{x + width*.35f,y+32};
        plate(*bar, pos, {88,27}, 7, {.44f,.91f,1,1});
        plate(*bar, pos, {85,24}, 6, {.03f,.23f,.39f,1});
        caption(parent, "护盾 " + std::to_string(block), pos, 16, 78);
    }
}

void intent(Node& parent, Vec2 pos, const std::string& text) {
    auto* tag = layer(parent);
    const float width = text.size() > 11 ? 125.f : 95.f;
    plate(*tag, pos - Vec2{0,2}, {width+3,34}, 9, {.12f,.07f,.12f,.7f});
    plate(*tag, pos, {width,33}, 8, {1,.79f,.5f,1});
    plate(*tag, pos, {width-3,30}, 7, {.6f,.09f,.08f,1});
    caption(parent, text, pos, 17, width-14);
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
    actor.setPositionY(451 + crop.size.height * actor.getScale()/2);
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
    const float height = crowded ? 194.f : (player ? 249.f : 223.f);
    const float scale = std::min(height / crop.size.height, (crowded ? 210.f : 270.f)/crop.size.width);
    sprite->setScale(scale);
    sprite->setPosition({x, 451 + scale*crop.size.height/2});
    auto* shadow = layer(parent, -1);
    shadow->setPosition({x,456});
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
        draw->drawSegment(a, b, 8, {1,.17f,.01f,.18f});
        draw->drawSegment(a, b, 4, {1,.27f,.03f,.87f});
        draw->drawSegment(a, b, 2, {1,1,.83f,1});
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
        copy->setColor({255,147,64});
        copy->setOpacity(175);
        copy->setBlendFunc(BlendFunc::ADDITIVE);
        copy->setScale(sprite.getScale());
        marker->addChild(copy);
    }
    return marker;
}

} // namespace spire::battleui
