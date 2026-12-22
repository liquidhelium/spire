#include "scenes/AudioManager.hpp"

#include "platform/Audio.hpp"
#include "platform/Viewport.hpp"
#include "json/document.h"
#include "platform/CCFileUtils.h"

#include <algorithm>

namespace spire::audio {
namespace {

constexpr float kBattlefieldGain = 0.68f;
constexpr float kFallbackAmbientScale = 0.34f;

constexpr BgmTrackSpec kBgmSpecs[] = {
    {BgmScene::None, "无", "无", "", "", 1.0f},
    {BgmScene::MainMenu, "主菜单", "Into the Unknown", "bgm/into_the_unknown.mp3", "sfx/08-ambient/abyss.wav", 1.0f},
    {BgmScene::CharSelect, "角色选择", "Engi (Explore)", "bgm/engi_explore.mp3", "sfx/08-ambient/water.wav", 1.0f},
    {BgmScene::Map, "服务器地图", "Deepspace (Explore)", "bgm/deepspace_explore.mp3", "sfx/08-ambient/room.wav", 1.0f},
    {BgmScene::BattleNormal, "普通战", "Debris (Battle)", "bgm/debris_battle.mp3", "sfx/08-ambient/room.wav", 1.0f},
    {BgmScene::EliteMonopolist, "算力垄断者", "Advance Australia", "bgm/advance_australia.mp3", "sfx/08-ambient/core.wav", kBattlefieldGain},
    {BgmScene::EliteParanoid, "安全偏执狂", "The Ambush", "bgm/the_ambush.mp3", "sfx/08-ambient/core.wav", kBattlefieldGain},
    {BgmScene::EliteTwins, "双子训练师", "The Swindle", "bgm/the_swindle.mp3", "sfx/08-ambient/core.wav", kBattlefieldGain},
    {BgmScene::CampfireDoubao, "豆包营火", "Civil (Explore)", "bgm/civil_explore.mp3", "sfx/08-ambient/coolant.wav", 1.0f},
    {BgmScene::CampfireWhiteDragon, "白龙娘营火", "Shallows", "bgm/shallows.mp3", "sfx/08-ambient/coolant.wav", 1.0f},
    {BgmScene::CampfireCatGirl, "猫娘营火", "Good Riddance", "bgm/good_riddance.mp3", "sfx/08-ambient/water.wav", 1.0f},
    {BgmScene::BossDarioP1, "达里奥一阶段", "Something Big Is Coming", "bgm/something_big_is_coming.mp3", "sfx/08-ambient/core.wav", kBattlefieldGain},
    {BgmScene::BossDarioP2, "达里奥二阶段", "Battlefield Classic Theme – Mayhem View", "bgm/bf_mayhem_view.mp3", "sfx/08-ambient/core.wav", kBattlefieldGain},
    {BgmScene::Victory, "第一章通关", "Battle Victorious", "bgm/battle_victorious.mp3", "sfx/08-ambient/water.wav", kBattlefieldGain},
};

std::string replaceExtension(std::string_view path, std::string_view newExt) {
    const auto dot = path.rfind('.');
    if (dot == std::string_view::npos) return std::string(path) + std::string(newExt);
    return std::string(path.substr(0, dot)) + std::string(newExt);
}

} // namespace

AudioManager& AudioManager::instance() {
    static AudioManager inst;
    return inst;
}

void AudioManager::ensureLoaded() {
    if (loaded_) return;
    loaded_ = true;

    const std::string content = cocos2d::FileUtils::getInstance()->getStringFromFile("sfx/manifest.json");
    if (content.empty()) return;

    rapidjson::Document doc;
    doc.Parse(content.c_str());
    if (doc.HasParseError() || !doc.IsArray()) return;

    for (const auto& entry : doc.GetArray()) {
        if (!entry.IsObject()) continue;
        if (!entry.HasMember("id") || !entry["id"].IsString()) continue;
        if (!entry.HasMember("file") || !entry["file"].IsString()) continue;

        SfxEntry sfx;
        sfx.file = std::string("sfx/") + entry["file"].GetString();
        if (entry.HasMember("loop") && entry["loop"].IsBool()) {
            sfx.loop = entry["loop"].GetBool();
        }
        sfxMap_[entry["id"].GetString()] = std::move(sfx);
    }
}

void AudioManager::playSfx(std::string_view cueId, float volumeScale, int minIntervalMs) {
    if (platform::backgroundPolling) return;
    ensureLoaded();
    if (sfxMuted_ || sfxVolume_ <= 0.001f || cueId.empty()) return;

    const std::string key(cueId);
    const auto it = sfxMap_.find(key);
    if (it == sfxMap_.end()) return;

    const auto now = std::chrono::steady_clock::now();
    if (minIntervalMs > 0) {
        if (const auto lastIt = lastPlayed_.find(key); lastIt != lastPlayed_.end()) {
            const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastIt->second).count();
            if (elapsedMs < minIntervalMs) return;
        }
    }

    const float gain = std::clamp(sfxVolume_ * volumeScale, 0.0f, 1.0f);
    if (platform::audio::playEffect(it->second.file, gain)) lastPlayed_[key] = now;
}

void AudioManager::playSceneBgm(BgmScene scene) {
    if (platform::backgroundPolling) return;
    ensureLoaded();
    if (scene == BgmScene::None) {
        stopBgm();
        return;
    }
    if (scene == currentScene_ && platform::audio::playingMusic()) return;

    const BgmTrackSpec& spec = bgmSpec(scene);
    usingFallbackAmbient_ = false;
    currentTrackGain_ = spec.gainMultiplier;
    auto* fu = cocos2d::FileUtils::getInstance();

    if (spec.primaryFile && spec.primaryFile[0] != '\0') {
        const std::string candidates[] = {
            std::string(spec.primaryFile),
            replaceExtension(spec.primaryFile, ".m4a"),
            replaceExtension(spec.primaryFile, ".mp3"),
            replaceExtension(spec.primaryFile, ".wav"),
        };
        for (const auto& candidate : candidates) {
            if (!fu->isFileExist(candidate)) continue;
            if (platform::audio::playMusic(candidate, musicGain())) {
                currentScene_ = scene;
                return;
            }
            break;
        }
    }
    if (spec.fallbackFile && spec.fallbackFile[0] != '\0' && fu->isFileExist(spec.fallbackFile)) {
        usingFallbackAmbient_ = true;
        if (platform::audio::playMusic(spec.fallbackFile, musicGain())) {
            currentScene_ = scene;
            return;
        }
    }
    stopBgm();
}

void AudioManager::stopBgm() {
    platform::audio::stopMusic();
    currentScene_ = BgmScene::None;
    usingFallbackAmbient_ = false;
}

void AudioManager::stopAll() {
    stopBgm();
    platform::audio::stopEffects();
}

void AudioManager::setMusicVolume(float volume) {
    musicVolume_ = std::clamp(volume, 0.0f, 1.0f);
    platform::audio::setMusicGain(musicGain());
}

void AudioManager::setSfxVolume(float volume) {
    sfxVolume_ = std::clamp(volume, 0.0f, 1.0f);
}

void AudioManager::setMusicMuted(bool muted) {
    musicMuted_ = muted;
    platform::audio::setMusicGain(musicGain());
}

void AudioManager::setSfxMuted(bool muted) {
    sfxMuted_ = muted;
}

float AudioManager::musicGain() const {
    return musicMuted_
        ? 0.0f
        : std::clamp(musicVolume_ * currentTrackGain_ * (usingFallbackAmbient_ ? kFallbackAmbientScale : 1.0f),
                     0.0f, 1.0f);
}

const BgmTrackSpec& AudioManager::bgmSpec(BgmScene scene) {
    for (const auto& spec : kBgmSpecs) {
        if (spec.scene == scene) return spec;
    }
    return kBgmSpecs[0];
}

BgmScene AudioManager::bgmForMerchant(game::MerchantId merchant) {
    switch (merchant) {
    case game::MerchantId::Doubao: return BgmScene::CampfireDoubao;
    case game::MerchantId::WhiteDragon: return BgmScene::CampfireWhiteDragon;
    case game::MerchantId::CatGirl: return BgmScene::CampfireCatGirl;
    case game::MerchantId::BothVault: return BgmScene::CampfireWhiteDragon;
    case game::MerchantId::None: return BgmScene::Map;
    }
    return BgmScene::Map;
}

} // namespace spire::audio
