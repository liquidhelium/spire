#include "scenes/ScreenSkin.hpp"
#include "platform/Viewport.hpp"

#include <algorithm>

namespace spire::skin {
using namespace cocos2d;

LayerGradient* backdrop() {
    return LayerGradient::create(sky, deep);
}

Label* body(Node& parent, const std::string& text, Vec2 left, float font, Size box, Color4B color) {
    auto* label = Label::createWithSystemFont(text, platform::fontName(platform::FontRole::Body), font * 2);
    label->setScale(.5f);
    label->setAlignment(TextHAlignment::LEFT, TextVAlignment::CENTER);
    label->setAnchorPoint({0, .5f});
    label->setDimensions(box.width * 2, box.height * 2);
    label->setOverflow(Label::Overflow::SHRINK);
    label->setPosition(left);
    label->setTextColor(color);
    parent.addChild(label);
    return label;
}

Label* code(Node& parent, const std::string& text, Vec2 left, float font, Color4B color) {
    const bool ascii = std::all_of(text.begin(), text.end(), [](unsigned char c) { return c < 128; });
    const auto role = ascii ? platform::FontRole::Code : platform::FontRole::Body;
    auto* label = Label::createWithSystemFont(text, platform::fontName(role), font * 2);
    label->setScale(.5f);
    label->setAnchorPoint({0, .5f});
    label->setPosition(left);
    label->setTextColor(color);
    parent.addChild(label);
    return label;
}

void traces(Node& parent) {
    auto* lines = layer(parent, -1);
    // Offset fragments of the title screen's diagonal signal. Keep text areas quiet.
    for (float dx : {0.f, 19.f, 27.f}) {
        lines->drawSegment({516+dx,0}, {886+dx,370}, dx == 0 ? 3.f : .85f, {.12f,.09f,1,.44f});
        lines->drawSegment({914+dx,373}, {1152,611-dx}, 1.2f, {.1f,.12f,1,.56f});
    }
    lines->drawSolidRect({857,368}, {1060,369}, {.06f,.26f,1,.6f});
    lines->drawSolidRect({898,365}, {946,367}, {.23f,.14f,1,.72f});
    lines->drawSegment({0,177}, {175,2}, .8f, {.08f,.29f,1,.54f});
    lines->drawSegment({0,196}, {136,60}, 2, {.08f,.17f,1,.52f});
}

void heading(Node& parent, const std::string& id, const std::string& title) {
    auto* mark = layer(parent);
    mark->drawSegment({54,776}, {68,790}, 3, Color4F(lime));
    mark->drawSegment({54,790}, {68,776}, 3, Color4F(lime));
    mark->drawSolidRect({51,781}, {72,784}, Color4F(ink));
    mark->drawSolidRect({58,782}, {73,784}, Color4F(lime));
    code(parent, id, {85,783}, 18);
    caption(parent, title, {50,728}, 44, 740, white, 64)->setAnchorPoint({0,.5f});
    mark->drawSolidRect({52,682}, {1100,683}, line);
    mark->drawSolidRect({52,681}, {139,684}, Color4F(lime));
    mark->drawSolidRect({145,681}, {159,684}, Color4F(lime));
}

Label* caption(Node& parent, const std::string& text, Vec2 center, float font, float width,
               Color4B color, float maxHeight, platform::FontRole role) {
    // A shared dynamic TTF atlas drops glyphs as successive pages introduce new
    // Chinese text. Rasterize each caption at 2x using the bundled private font.
    auto* label = Label::createWithSystemFont(text, platform::fontName(role), font * 2);
    label->setHorizontalAlignment(TextHAlignment::CENTER);
    label->setTextColor(color);
    const Size actual = label->getContentSize();
    float scale = std::min(.5f, width / std::max(1.f, actual.width));
    if (maxHeight > 0) scale = std::min(scale, maxHeight / std::max(1.f, actual.height));
    label->setScale(scale);
    label->setPosition(center);
    parent.addChild(label);
    return label;
}

DrawNode* layer(Node& parent, int z) {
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

namespace {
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
    const float font = platform::touchFirst() ? (primary ? 22.f : 19.f) : (primary ? 21.f : 16.f);
    caption(*face, title, center + Vec2{0, pressed ? -2.f : 0.f}, font,
            size.width - 14, primary ? ink : white, size.height - 8,
            primary ? platform::FontRole::Display : platform::FontRole::Body);
    return face;
}

} // namespace

MenuItem* key(const std::string& title, Size size, const ccMenuCallback& callback, bool primary, bool enabled) {
    // The paired deck steppers have a tighter row pitch than regular controls.
    if (platform::touchFirst()) size.height = std::max(size.height, size.width < 60.f ? 42.f : 52.f);
    auto* item = MenuItemSprite::create(keyFace(title, size, primary, false), keyFace(title, size, primary, true), callback);
    item->setEnabled(enabled);
    if (!enabled) item->setOpacity(145);
    return item;
}

} // namespace spire::skin
