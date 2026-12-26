#include "scenes/BattleStage.hpp"

#include "2d/CCSprite.h"
#include "base/CCDirector.h"
#include "renderer/CCTexture2D.h"
#include "renderer/backend/Device.h"
#include "renderer/backend/ProgramState.h"
#include "renderer/ccShaders.h"

#include <algorithm>
#include <cmath>

namespace spire {
namespace {
using namespace cocos2d;

constexpr float duration = .38f;
constexpr float settle = .08f;
constexpr float faceZoom = 2.f;
constexpr float discardDuration = .52f;
constexpr float powerDuration = .32f;

// The two render targets use the same UV orientation. u_frame.zw maps one
// card-space point to a screen UV offset, including the backend's Y direction.
constexpr auto fragment = R"GLSL(
#ifdef GL_ES
precision highp float;
varying lowp vec4 v_fragmentColor;
varying mediump vec2 v_texCoord;
#else
varying vec4 v_fragmentColor;
varying vec2 v_texCoord;
#endif
uniform sampler2D u_texture;
uniform sampler2D u_face;
uniform vec4 u_frame;
uniform vec4 u_pose;
uniform vec2 u_phase;

float hash(float x) {
    x = fract(x * 0.1031);
    x *= x + 33.33;
    return fract(x * (x + x));
}

vec3 composite(vec2 p, float edge) {
    vec2 uv = u_frame.xy + p * u_frame.zw;
    vec3 scene = texture2D(u_texture, uv).rgb;
    vec2 local = mat2(u_pose.z, u_pose.w, -u_pose.w, u_pose.z) * p;
    vec4 card = texture2D(u_face, 0.5 + local * u_pose.xy);
    float feather = mix(2.0, 14.0, smoothstep(0.60, 1.0, u_phase.x));
    card *= u_phase.y * smoothstep(edge - feather, edge + feather, p.y);
    return scene * (1.0 - card.a) + card.rgb;
}

void orderPair(inout vec3 lo, inout vec3 hi) {
    if (dot(lo - hi, vec3(0.2126, 0.7152, 0.0722)) > 0.0) {
        vec3 temp = lo; lo = hi; hi = temp;
    }
}

vec3 dissolve(vec2 p) {
    float t = u_phase.x;
    float column = floor(p.x * 0.8);
    float noise = hash(column + 71.0);
    float edge = mix(-188.0, 188.0, t) + (noise - 0.5) * 74.0
               + (hash(floor(column / 5.0) + 32.0) - 0.5) * 28.0;
    vec3 base = composite(p, edge);
    float radius = 40.0 + hash(column + 193.0) * 83.0;
    float depth = (p.y - edge) / radius;
    float weight = (1.0 - smoothstep(0.68, 1.0, abs(depth)))
                 * (1.0 - smoothstep(80.0, 96.0, abs(p.x)))
                 * smoothstep(0.02, 0.24, t) * (1.0 - smoothstep(0.72, 1.0, t));
    if (weight <= 0.0) return base;

    // One eight-input sorting network per vertical interval. The samples
    // straddle the mask: both battlefield and face pixels participate.
    float pitch = radius * 0.25;
    vec2 start = vec2(p.x, edge - 3.5 * pitch);
    vec2 stepY = vec2(0.0, pitch);
    vec3 a = composite(start, edge);
    vec3 b = composite(start + stepY, edge);
    vec3 c = composite(start + 2.0 * stepY, edge);
    vec3 d = composite(start + 3.0 * stepY, edge);
    vec3 e = composite(start + 4.0 * stepY, edge);
    vec3 f = composite(start + 5.0 * stepY, edge);
    vec3 g = composite(start + 6.0 * stepY, edge);
    vec3 h = composite(start + 7.0 * stepY, edge);
    orderPair(a,c); orderPair(b,d); orderPair(e,g); orderPair(f,h);
    orderPair(a,e); orderPair(b,f); orderPair(c,g); orderPair(d,h);
    orderPair(a,b); orderPair(c,d); orderPair(e,f); orderPair(g,h);
    orderPair(c,e); orderPair(d,f);
    orderPair(b,e); orderPair(d,g);
    orderPair(b,c); orderPair(d,e); orderPair(f,g);

    // Stretch the brightest ranks down into the newly exposed battlefield.
    float rank = clamp(3.5 - 4.0 * depth, 0.0, 7.0);
    vec3 sorted = mix(a, b, min(rank, 1.0));
    sorted = mix(sorted, c, clamp(rank - 1.0, 0.0, 1.0));
    sorted = mix(sorted, d, clamp(rank - 2.0, 0.0, 1.0));
    sorted = mix(sorted, e, clamp(rank - 3.0, 0.0, 1.0));
    sorted = mix(sorted, f, clamp(rank - 4.0, 0.0, 1.0));
    sorted = mix(sorted, g, clamp(rank - 5.0, 0.0, 1.0));
    sorted = mix(sorted, h, max(rank - 6.0, 0.0));
    return mix(base, sorted, weight);
}

void main() {
    vec2 p = (v_texCoord - u_frame.xy) / u_frame.zw;
    if (abs(p.x) > 101.0 || abs(p.y) > 312.0) {
        gl_FragColor = texture2D(u_texture, v_texCoord) * v_fragmentColor;
    } else {
        gl_FragColor = vec4(dissolve(p), 1.0) * v_fragmentColor;
    }
}
)GLSL";
} // namespace

void BattleStage::animateCard(Node& card, game::CardDisposition disposition, Vec2 target) {
    disposition_ = disposition;
    auto* hand = card.getParent();
    origin_ = hand->convertToWorldSpace(card.getPosition());
    const Vec2 delta = hand->convertToWorldSpace(target) - origin_;
    unit_ = hand->convertToWorldSpace({1.f, 0.f}).distance(hand->convertToWorldSpace(Vec2::ZERO));
    drift_ = disposition == game::CardDisposition::Exhaust
        ? delta * std::min(.28f, 58.f * unit_ / std::max(1.f, delta.length())) : delta;
    scale_ = unit_ * card.getScale();
    rotation_ = CC_DEGREES_TO_RADIANS(card.getRotation());
    opacity_ = card.getOpacity() / 255.f;
    if (!card_) scheduleUpdate();
    card_ = &card;
    capture_ = true;
    elapsed_ = 0.f;
}

void BattleStage::cancelCardMotion() {
    if (!card_) return;
    unscheduleUpdate();
    card_.reset();
    capture_ = false;
}

void BattleStage::update(float dt) {
    elapsed_ += dt;
    const float end = disposition_ == game::CardDisposition::Discard ? discardDuration
                    : disposition_ == game::CardDisposition::Power ? powerDuration : duration + settle;
    if (elapsed_ >= end) cancelCardMotion();
}

void BattleStage::prepareTextures(Size size) {
    // Leave a transparent gutter for the frame shadow and clamped UVs.
    if (!face_) {
        const auto extent = cardSize_ + Size{14, 20};
        face_ = RenderTexture::create(int(extent.width * faceZoom), int(extent.height * faceZoom));
    }
    if (!frame_ || !frame_->getSprite()->getContentSize().equals(size)) {
        frame_ = RenderTexture::create(int(size.width), int(size.height));
        frame_->setKeepMatrix(true);
        auto* sprite = frame_->getSprite();
        sprite->setAnchorPoint(Vec2::ZERO);
        auto* program = backend::Device::getInstance()->newProgram(positionTextureColor_vert, fragment);
        auto* state = new backend::ProgramState(program);
        program->release();
        sprite->setProgramState(state);
        state->setTexture(state->getUniformLocation("u_face"), 1, face_->getSprite()->getTexture()->getBackendTexture());
        state->release();
    }
}

void BattleStage::visit(Renderer* renderer, const Mat4& transform, std::uint32_t flags) {
    // Run the pass once with an empty face when dealing the first hand.
    // Drivers can defer shader compilation until the first actual draw.
    if (!card_ && (frame_ || cardSize_.width == 0.f)) {
        Node::visit(renderer, transform, flags);
        return;
    }
    const auto size = Director::getInstance()->getWinSize();
    prepareTextures(size);
    const auto faceSize = face_->getSprite()->getContentSize();
    if (capture_) {
        card_->setPosition(faceSize.width * .5f, faceSize.height * .5f);
        card_->setRotation(0.f);
        card_->setScale(faceZoom);
        card_->setOpacity(255);
        face_->beginWithClear(0.f, 0.f, 0.f, 0.f);
        card_->visit(renderer, Mat4::IDENTITY, FLAGS_TRANSFORM_DIRTY);
        face_->end();
        if (disposition_ == game::CardDisposition::Discard) {
            if (!stream_) stream_ = DiscardStream::create(*face_->getSprite());
            stream_->start(origin_, unit_);
        }
        capture_ = false;
    }

    if (card_ && disposition_ != game::CardDisposition::Exhaust) {
        Node::visit(renderer, transform, flags);
        if (disposition_ == game::CardDisposition::Discard) {
            const float t = elapsed_ / discardDuration;
            stream_->pose(t, drift_ / unit_, scale_ / (unit_ * faceZoom), rotation_, opacity_);
            stream_->visit(renderer, Mat4::IDENTITY, FLAGS_TRANSFORM_DIRTY);
        } else {
            // Powers are installed on their owner, not moved to either pile.
            auto* face = face_->getSprite();
            const float t = elapsed_ / powerDuration;
            const float pull = t * t * (3.f - 2.f * t);
            face->setPosition(origin_ + drift_ * pull);
            face->setScale(scale_ * (1.f - pull) / faceZoom);
            face->setRotation(CC_RADIANS_TO_DEGREES(rotation_) * (1.f - pull));
            face->setOpacity(static_cast<std::uint8_t>(255.f * opacity_ * (1.f - pull * pull)));
            face->visit(renderer, Mat4::IDENTITY, FLAGS_TRANSFORM_DIRTY);
        }
        return;
    }

    // Render once, not a screenshot: the actors and hit FX keep moving under the card.
    frame_->begin();
    Node::visit(renderer, transform, flags);
    frame_->end();
    const float t = std::min(elapsed_ / duration, 1.f);
    const float remain = (1.f - t) * (1.f - t) * (1.f - t);
    const Vec2 center = origin_ + drift_ * (1.f - remain);
    const float zoom = scale_ * (.84f + .16f * remain);
    auto* sprite = frame_->getSprite();
    const float sign = sprite->isFlippedY() ? 1.f : -1.f;
    const Vec4 frame{center.x / size.width, .5f + sign * (center.y / size.height - .5f),
                     zoom / size.width, sign * zoom / size.height};
    const Vec4 pose{faceZoom / faceSize.width, sign * faceZoom / faceSize.height,
                    std::cos(rotation_ * remain), std::sin(rotation_ * remain)};
    // Stretch the final interval to twice its length. Match the incoming
    // speed at the join and reach zero speed as the last streaks clear.
    const float tail = std::max(0.f, elapsed_ - (duration - settle));
    const float clock = (elapsed_ - tail * tail / (4.f * settle)) / duration;
    const float progress = (std::exp2(3.f * clock) - 1.f) / 7.f;
    const Vec2 phase{progress, card_ ? 1.f - (1.f - opacity_) * remain : 0.f};
    auto* state = sprite->getProgramState();
    state->setUniform(state->getUniformLocation("u_frame"), &frame, sizeof(frame));
    state->setUniform(state->getUniformLocation("u_pose"), &pose, sizeof(pose));
    state->setUniform(state->getUniformLocation("u_phase"), &phase, sizeof(phase));
    sprite->visit(renderer, Mat4::IDENTITY, FLAGS_TRANSFORM_DIRTY);
}
} // namespace spire
