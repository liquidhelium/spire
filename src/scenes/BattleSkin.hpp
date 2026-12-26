#pragma once

#include "spire/session/GameSession.hpp"
#include "2d/CCMenuItem.h"

namespace spire::battleui {

enum class Pose;
bool reducedMotion();
void playPose(cocos2d::Sprite&, Pose);

// Positions are in the 1152 x 819 battle canvas. Card faces draw about their local origin.
inline constexpr float kGroundY = 336.f;
inline constexpr float kHealthY = 690.f;
inline constexpr float kDropY = 285.f;
inline const cocos2d::Vec2 drawPileCenter{76, 105};
inline const cocos2d::Vec2 discardPileCenter{1076, 105};

cocos2d::Node* cardFace(const session::CardView&, cocos2d::Size, bool playable);
void roundPlate(cocos2d::Node&, int round);
void console(cocos2d::Node&, int energy, int maxEnergy, std::size_t draw, std::size_t discard,
             std::size_t exhausted);
void health(cocos2d::Node&, float x, float width, const std::string& name, int hp, int maxHp,
            int block, bool active = false);
void intent(cocos2d::Node&, cocos2d::Vec2, const std::string& text);
cocos2d::Sprite* actor(cocos2d::Node&, float x, const std::string& folder, bool crowded, bool defeated);
cocos2d::Node* reticle(cocos2d::Node&, cocos2d::Sprite&);

} // namespace spire::battleui
