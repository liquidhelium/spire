#pragma once

#include "scenes/DiscardStream.hpp"
#include "spire/game/battle/Types.hpp"
#include "2d/CCRenderTexture.h"
#include "base/CCRefPtr.h"

namespace spire {

// Only exhaust needs a composited battlefield. Other motions draw the captured face directly.
class BattleStage final : public cocos2d::Node {
public:
    CREATE_FUNC(BattleStage);
    void prepare(cocos2d::Size cardSize) { cardSize_ = cardSize; }
    void animateCard(cocos2d::Node& card, game::CardDisposition disposition, cocos2d::Vec2 target);
    void cancelCardMotion();

private:
    void update(float dt) override;
    void visit(cocos2d::Renderer*, const cocos2d::Mat4&, std::uint32_t) override;
    void prepareTextures(cocos2d::Size frameSize);

    cocos2d::RefPtr<cocos2d::RenderTexture> frame_, face_;
    cocos2d::RefPtr<cocos2d::Node> card_;
    cocos2d::RefPtr<DiscardStream> stream_;
    game::CardDisposition disposition_ = game::CardDisposition::Exhaust;
    cocos2d::Size cardSize_;
    cocos2d::Vec2 origin_, drift_;
    float rotation_ = 0.f, scale_ = 1.f, unit_ = 1.f, opacity_ = 1.f;
    float elapsed_ = 0.f;
    bool capture_ = false;
};

} // namespace spire
