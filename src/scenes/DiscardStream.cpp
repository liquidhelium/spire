#include "scenes/DiscardStream.hpp"
#include "scenes/ScreenSkin.hpp"

#include <algorithm>
#include <cmath>
#include <new>

namespace spire {
using namespace cocos2d;

DiscardStream* DiscardStream::create(Sprite& face) {
    auto* mesh = new (std::nothrow) DiscardStream;
    if (!mesh || !mesh->initWithTexture(face.getTexture())) {
        delete mesh;
        return nullptr;
    }
    mesh->autorelease();
    mesh->setAnchorPoint(Vec2::ZERO);
    mesh->rim_ = skin::layer(*mesh);
    mesh->_renderMode = RenderMode::POLYGON;
    mesh->_polyInfo.setTriangles({mesh->vertices_.data(), mesh->indices_.data(), count * 4, count * 6});
    const auto size = face.getContentSize();
    const auto& quad = face.getQuad();
    const auto lo = quad.bl.texCoords, hi = quad.tr.texCoords;
    mesh->halfTile_ = {size.width / (2 * columns * side), size.height / (2 * rows * side)};
    mesh->halfUV_ = {(hi.u - lo.u) / (2 * columns * side), (hi.v - lo.v) / (2 * rows * side)};
    std::uniform_real_distribution<float> noise(-.5f, .5f);
    for (int i = 0; i < columns * rows; ++i)
        mesh->blocks_[i] = {.58f * i / (columns * rows - 1), noise(mesh->random_)};
    for (int i = 0; i < count; ++i) {
        const int block = i / (side * side);
        const float x = (block % columns + (i % side + .5f) / side) / columns;
        const float y = (block / columns + (i / side % side + .5f) / side) / rows;
        mesh->tiles_[i] = {{(x - .5f) * size.width, (y - .5f) * size.height},
                           {lo.u + x * (hi.u - lo.u), lo.v + y * (hi.v - lo.v)}, noise(mesh->random_)};
        constexpr int corners[]{0, 1, 2, 3, 2, 1};
        for (int j = 0; j < 6; ++j) mesh->indices_[6*i+j] = static_cast<unsigned short>(4*i + corners[j]);
    }
    return mesh;
}

void DiscardStream::start(Vec2 origin, float unit) {
    setPosition(origin);
    setScale(unit);
    // Randomize where each departure starts, not the flow rate or the battle RNG.
    std::shuffle(blocks_.begin(), blocks_.end(), random_);
}

void DiscardStream::pose(float progress, Vec2 travel, float scale, float rotation, float opacity) {
    const float c = std::cos(rotation), s = std::sin(rotation);
    const Vec2 right{c * scale, -s * scale}, up{s * scale, c * scale};
    // Approach from the left of the end-turn button, even for a release near the right edge.
    const Vec2 bend{.16f * travel.x - 126.f, -.14f * travel.y};
    const auto value = static_cast<std::uint8_t>(255.f * opacity);
    auto* vertex = vertices_.data();
    auto* tile = tiles_.data();
    for (const auto& block : blocks_) {
        // A block stays intact at its release pose until its own clock starts.
        // Its nine pixels separate only after it has travelled as a single piece.
        const float t = std::clamp((progress - block.delay) / .42f, 0.f, 1.f);
        const float split = std::clamp((t - .20f) / .25f, 0.f, 1.f);
        const float sample = 1.f - split;
        const float size = (1.f - .35f * split) * std::min(1.f, 9.f * (1.f - t));
        for (int k = 0; k < side * side; ++k, ++tile) {
            const float phase = t + .32f * tile->scatter * split * t * (1.f - t);
            const float pull = phase * phase * (3.f - 2.f * phase);
            const float arc = 4.f * pull * (1.f - pull);
            const Vec2 offset = right * tile->offset.x + up * tile->offset.y;
            const Vec2 spread{block.lane * 32.f, block.lane * 74.f + tile->scatter * split * 24.f};
            const Vec2 center = travel * pull + offset * (1.f - pull) + (bend + spread) * arc;
            const Color4B tint{value, value, value, static_cast<std::uint8_t>(value * (1.f - .78f * pull))};
            for (int j = 0; j < 4; ++j, ++vertex) {
                const float x = j & 1 ? 1.f : -1.f, y = j & 2 ? 1.f : -1.f;
                const Vec2 corner = center + (right * (x * halfTile_.x) + up * (y * halfTile_.y)) * size;
                vertex->vertices = {corner.x, corner.y, 0.f};
                vertex->texCoords = {tile->uv.u + x * halfUV_.x * sample, tile->uv.v + y * halfUV_.y * sample};
                vertex->colors = tint;
            }
        }
    }

    rim_->clear();
    const float arrival = std::clamp((progress - .46f) / .54f, 0.f, 1.f);
    if (arrival > 0.f) {
        const float glow = 4.f * arrival * (1.f - arrival);
        rim_->setPosition(travel);
        rim_->setScale(1.24f - .24f * arrival);
        skin::plate(*rim_, {}, {60, 75}, 6, {0.f, 1.f, .95f, .20f * glow});
        const Vec2 corners[]{{-25,-37},{25,-37},{30,-32},{30,32},{25,37},{-25,37},{-30,32},{-30,-32}};
        for (int i = 0; i < 8; ++i)
            rim_->drawSegment(corners[i], corners[(i+1)%8], 1.6f, {.45f, 1.f, 1.f, glow});
    }
}
} // namespace spire
