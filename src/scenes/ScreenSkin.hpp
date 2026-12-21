#pragma once

#include "platform/Viewport.hpp"
#include "2d/CCDrawNode.h"
#include "2d/CCLabel.h"
#include "2d/CCLayer.h"
#include "2d/CCMenuItem.h"

namespace spire::skin {

inline const cocos2d::Color4B ink{2, 4, 52, 255}, white{241, 245, 255, 255}, muted{179, 185, 231, 255},
    lime{200, 255, 0, 255}, cyan{0, 255, 238, 255}, alert{255, 104, 143, 255};
inline const cocos2d::Color4F panel{.025f, .035f, .21f, 1}, line{.42f, .48f, .98f, .42f};
inline const cocos2d::Color4B sky{53, 0, 64, 255}, deep{0, 6, 101, 255};

cocos2d::LayerGradient* backdrop();
void traces(cocos2d::Node& parent);
// 1152 x 819 canvas: left rail at 52, right rail at 1100. Content below y=670.
void heading(cocos2d::Node& parent, const std::string& code, const std::string& title);
cocos2d::DrawNode* layer(cocos2d::Node& parent, int z = 0);
void plate(cocos2d::DrawNode&, cocos2d::Vec2 center, cocos2d::Size size, float cut, cocos2d::Color4F color);
cocos2d::Label* caption(cocos2d::Node&, const std::string&, cocos2d::Vec2 center, float font, float width,
                        cocos2d::Color4B color = white, float maxHeight = 0,
                        platform::FontRole role = platform::FontRole::Display);
// Left-aligned, vertically centered. Body wraps within the supplied box; code is for ASCII identifiers.
cocos2d::Label* body(cocos2d::Node&, const std::string&, cocos2d::Vec2 left, float font, cocos2d::Size box,
                     cocos2d::Color4B color = muted);
cocos2d::Label* code(cocos2d::Node&, const std::string&, cocos2d::Vec2 left, float font, cocos2d::Color4B color = cyan);
cocos2d::MenuItem* key(const std::string&, cocos2d::Size, const cocos2d::ccMenuCallback&,
                       bool primary = false, bool enabled = true);

} // namespace spire::skin
