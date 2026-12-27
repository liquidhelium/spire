#include "scenes/AudioSettings.hpp"

#include "scenes/AudioManager.hpp"
#include "scenes/PointerInput.hpp"
#include "scenes/ScreenSkin.hpp"
#include "2d/CCMenu.h"

#include <algorithm>
#include <cmath>

namespace spire {
namespace {
using namespace cocos2d;

void drawChannel(Node& row, bool music) {
    auto& mixer = audio::AudioManager::instance();
    const bool muted = music ? mixer.isMusicMuted() : mixer.isSfxMuted();
    const float gain = music ? mixer.musicVolume() : mixer.sfxVolume();
    const auto accent = muted ? skin::muted : music ? skin::lime : skin::cyan;
    skin::code(row, music ? "01   BGM" : "02   SFX", {52,56}, 17, accent);
    const auto level = std::to_string(std::lround(gain * 100)) + "%";
    skin::caption(row, muted ? "已静音" : level, {1098,54}, 36, 140, accent)->setAnchorPoint({1,.5f});
    auto* meter = skin::layer(row);
    for (int i = 0; i < 20; ++i) {
        const float x = 351.f + 26 * i;
        const float filled = muted ? 0 : std::clamp(20 * gain - i, 0.f, 1.f);
        meter->drawSolidRect({x,-15}, {x+21,15}, skin::line);
        if (filled > 0) meter->drawSolidRect({x,-15}, {x+21*filled,15}, Color4F(accent));
    }

    // Never tear down an active TapMenu on its own touch stack.
    const auto redraw = [&row, music] {
        row.scheduleOnce([&row, music](float) {
            row.removeAllChildren();
            drawChannel(row, music);
        }, 0.f, "audio_level");
    };
    auto* menu = tapMenu();
    menu->setPosition(Vec2::ZERO);
    row.addChild(menu);
    for (int direction : {-1, 1}) {
        auto* button = skin::key(direction < 0 ? "−10%" : "+10%", {80,50},
            [music, direction, redraw](Ref*) {
                auto& manager = audio::AudioManager::instance();
                if (music) manager.setMusicVolume(manager.musicVolume() + .1f * direction);
                else {
                    manager.setSfxVolume(manager.sfxVolume() + .1f * direction);
                    manager.playSfx("click");
                }
                redraw();
            }, false, direction < 0 ? gain > 0 : gain < 1);
        button->setPosition(direction < 0 ? 298.f : 919.f, 0);
        menu->addChild(button);
    }
    auto* toggle = skin::key(muted ? "取消静音" : "静音", {126,50}, [music, redraw](Ref*) {
        auto& manager = audio::AudioManager::instance();
        if (music) manager.setMusicMuted(!manager.isMusicMuted());
        else manager.setSfxMuted(!manager.isSfxMuted());
        redraw();
    }, muted);
    toggle->setPosition(1037, 0);
    menu->addChild(toggle);
}
} // namespace

void addAudioSettings(cocos2d::Node& page) {
    skin::heading(page, "AUDIO  //  MIXER", "音量控制");
    for (bool music : {true, false}) {
        const float y = music ? 526.f : 316.f;
        skin::caption(page, music ? "音乐与环境声" : "战斗与界面音效", {52,y}, 27, 214)->setAnchorPoint({0,.5f});
        auto* row = cocos2d::Node::create();
        row->setPositionY(y);
        page.addChild(row);
        drawChannel(*row, music);
    }
    const auto& track = audio::AudioManager::bgmSpec(audio::AudioManager::instance().currentBgmScene());
    skin::code(page, "TRACK  //", {52,115}, 17);
    skin::body(page, std::string(track.sceneName) + "   /   " + track.targetTitle, {176,115}, 19, {916,54});
}
} // namespace spire
