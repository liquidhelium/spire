#pragma once

#include "2d/CCSprite.h"
#include <array>
#include <random>

namespace cocos2d { class DrawNode; }

namespace spire {

// One textured mesh, not one node per pixel. Adjacent tiles share UV edges
// until they leave the card, then collapse to samples of the actual face.
class DiscardStream final : public cocos2d::Sprite {
public:
    static DiscardStream* create(cocos2d::Sprite& face);
    void start(cocos2d::Vec2 origin, float unit);
    void pose(float progress, cocos2d::Vec2 travel,
              float scale, float rotation, float opacity);

private:
    static constexpr int columns = 10, rows = 14, side = 3;
    static constexpr int count = columns * rows * side * side;
    struct Block {
        float delay, lane;
    };
    struct Tile {
        cocos2d::Vec2 offset;
        cocos2d::Tex2F uv;
        float scatter;
    };
    std::minstd_rand random_{71};
    std::array<Block, columns * rows> blocks_;
    std::array<Tile, count> tiles_;
    std::array<cocos2d::V3F_C4B_T2F, count * 4> vertices_;
    std::array<unsigned short, count * 6> indices_;
    cocos2d::Vec2 halfTile_, halfUV_;
    cocos2d::DrawNode* rim_ = nullptr;
};

} // namespace spire
