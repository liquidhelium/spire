#include "scenes/AudioManager.hpp"

#include "AL/al.h"
#include "AL/alc.h"
#include "json/document.h"
#include "platform/CCFileUtils.h"
#include "mpg123.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>

namespace spire::audio {
namespace {

constexpr float kBattlefieldGain = 0.68f;
constexpr float kFallbackAmbientScale = 0.34f;
constexpr std::size_t kMaxSfxOverlap = 3;
constexpr std::size_t kVoicePoolSize = 28;

constexpr BgmTrackSpec kBgmSpecs[] = {
    {BgmScene::None, "无", "无", "", "", 1.0f},
    {BgmScene::MainMenu, "主菜单", "Into the Unknown", "bgm/into_the_unknown.wav", "sfx/08-ambient/abyss.wav", 1.0f},
    {BgmScene::CharSelect, "角色选择", "Engi (Explore)", "bgm/engi_explore.wav", "sfx/08-ambient/water.wav", 1.0f},
    {BgmScene::Map, "服务器地图", "Deepspace (Explore)", "bgm/deepspace_explore.wav", "sfx/08-ambient/room.wav", 1.0f},
    {BgmScene::BattleNormal, "普通战", "Debris (Battle)", "bgm/debris_battle.wav", "sfx/08-ambient/room.wav", 1.0f},
    {BgmScene::EliteMonopolist, "算力垄断者", "Advance Australia", "bgm/advance_australia.wav", "sfx/08-ambient/core.wav", kBattlefieldGain},
    {BgmScene::EliteParanoid, "安全偏执狂", "The Ambush", "bgm/the_ambush.wav", "sfx/08-ambient/core.wav", kBattlefieldGain},
    {BgmScene::EliteTwins, "双子训练师", "The Swindle", "bgm/the_swindle.wav", "sfx/08-ambient/core.wav", kBattlefieldGain},
    {BgmScene::CampfireDoubao, "豆包营火", "Civil (Explore)", "bgm/civil_explore.wav", "sfx/08-ambient/coolant.wav", 1.0f},
    {BgmScene::CampfireWhiteDragon, "白龙娘营火", "Shallows", "bgm/shallows.wav", "sfx/08-ambient/coolant.wav", 1.0f},
    {BgmScene::CampfireCatGirl, "猫娘营火", "Good Riddance", "bgm/good_riddance.wav", "sfx/08-ambient/water.wav", 1.0f},
    {BgmScene::BossDarioP1, "达里奥一阶段", "Something Big Is Coming", "bgm/something_big_is_coming.wav", "sfx/08-ambient/core.wav", 1.0f},
    {BgmScene::BossDarioP2, "达里奥二阶段", "Battlefield Classic Theme – Mayhem View", "bgm/bf_mayhem_view.wav", "sfx/08-ambient/core.wav", kBattlefieldGain},
    {BgmScene::Victory, "第一章通关", "Battle Victorious", "bgm/battle_victorious.wav", "sfx/08-ambient/water.wav", 1.0f},
};

struct DecodedPcm {
    ALenum format = AL_FORMAT_MONO16;
    ALsizei sampleRate = 44100;
    std::vector<std::uint8_t> data;
};

std::uint16_t readU16(const std::uint8_t* p) {
    return static_cast<std::uint16_t>(p[0] | (static_cast<std::uint16_t>(p[1]) << 8));
}

std::uint32_t readU32(const std::uint8_t* p) {
    return static_cast<std::uint32_t>(p[0])
         | (static_cast<std::uint32_t>(p[1]) << 8)
         | (static_cast<std::uint32_t>(p[2]) << 16)
         | (static_cast<std::uint32_t>(p[3]) << 24);
}

bool decodeWavBytes(const std::uint8_t* bytes, std::size_t size, DecodedPcm& out) {
    if (!bytes || size < 44) return false;
    if (std::memcmp(bytes, "RIFF", 4) != 0 || std::memcmp(bytes + 8, "WAVE", 4) != 0) return false;

    std::uint16_t audioFormat = 0;
    std::uint16_t channels = 0;
    std::uint32_t sampleRate = 0;
    std::uint16_t bitsPerSample = 0;
    const std::uint8_t* pcmPtr = nullptr;
    std::size_t pcmBytes = 0;

    std::size_t offset = 12;
    while (offset + 8 <= size) {
        const std::uint8_t* hdr = bytes + offset;
        const std::uint32_t chunkSize = readU32(hdr + 4);
        offset += 8;
        if (offset + chunkSize > size) break;

        if (std::memcmp(hdr, "fmt ", 4) == 0 && chunkSize >= 16) {
            audioFormat = readU16(bytes + offset);
            channels = readU16(bytes + offset + 2);
            sampleRate = readU32(bytes + offset + 4);
            bitsPerSample = readU16(bytes + offset + 14);
        } else if (std::memcmp(hdr, "data", 4) == 0) {
            pcmPtr = bytes + offset;
            pcmBytes = chunkSize;
        }
        offset += chunkSize + (chunkSize & 1u);
    }

    if (!pcmPtr || pcmBytes == 0 || sampleRate == 0) return false;
    if (audioFormat == 1) {
        if (channels == 1 && bitsPerSample == 8) out.format = AL_FORMAT_MONO8;
        else if (channels == 1 && bitsPerSample == 16) out.format = AL_FORMAT_MONO16;
        else if (channels == 2 && bitsPerSample == 8) out.format = AL_FORMAT_STEREO8;
        else if (channels == 2 && bitsPerSample == 16) out.format = AL_FORMAT_STEREO16;
        else return false;
        out.sampleRate = static_cast<ALsizei>(sampleRate);
        out.data.assign(pcmPtr, pcmPtr + pcmBytes);
        return true;
    }
    // Support IEEE float 32-bit WAV by converting to 16-bit PCM.
    if (audioFormat == 3 && bitsPerSample == 32 && (channels == 1 || channels == 2)) {
        const std::size_t samples = pcmBytes / 4;
        out.format = channels == 1 ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
        out.sampleRate = static_cast<ALsizei>(sampleRate);
        out.data.resize(samples * 2);
        for (std::size_t i = 0; i < samples; ++i) {
            float sample = 0.0f;
            std::memcpy(&sample, pcmPtr + i * 4, 4);
            sample = std::clamp(sample, -1.0f, 1.0f);
            const auto i16 = static_cast<std::int16_t>(sample * 32767.0f);
            out.data[i * 2] = static_cast<std::uint8_t>(i16 & 0xff);
            out.data[i * 2 + 1] = static_cast<std::uint8_t>((i16 >> 8) & 0xff);
        }
        return true;
    }
    return false;
}

bool decodeMp3File(const std::string& fullPath, DecodedPcm& out) {
    static bool mpgInit = []() { return mpg123_init() == MPG123_OK; }();
    if (!mpgInit) return false;
    int err = 0;
    mpg123_handle* mh = mpg123_new(nullptr, &err);
    if (!mh) return false;
    if (mpg123_open(mh, fullPath.c_str()) != MPG123_OK) {
        mpg123_delete(mh);
        return false;
    }
    long rate = 0;
    int channels = 0, encoding = 0;
    if (mpg123_getformat(mh, &rate, &channels, &encoding) != MPG123_OK) {
        mpg123_close(mh);
        mpg123_delete(mh);
        return false;
    }
    mpg123_format_none(mh);
    mpg123_format(mh, rate, channels, MPG123_ENC_SIGNED_16);
    out.format = (channels == 1) ? AL_FORMAT_MONO16 : AL_FORMAT_STEREO16;
    out.sampleRate = static_cast<ALsizei>(rate);
    std::array<std::uint8_t, 16384> chunk{};
    std::size_t done = 0;
    while (true) {
        const int r = mpg123_read(mh, chunk.data(), chunk.size(), &done);
        if (done > 0) out.data.insert(out.data.end(), chunk.begin(), chunk.begin() + static_cast<std::ptrdiff_t>(done));
        if (r == MPG123_DONE || (r != MPG123_OK && r != MPG123_NEW_FORMAT)) break;
    }
    mpg123_close(mh);
    mpg123_delete(mh);
    return !out.data.empty();
}

struct OpenAlBackend {
    ALCdevice* device = nullptr;
    ALCcontext* context = nullptr;
    ALuint bgmSource = 0;
    std::vector<ALuint> sfxSources;
    std::unordered_map<std::string, ALuint> buffers;
    std::unordered_map<ALuint, std::string> voiceCue;

    bool init() {
        if (context) return true;
        device = alcOpenDevice(nullptr);
        if (!device) return false;
        context = alcCreateContext(device, nullptr);
        if (!context || !alcMakeContextCurrent(context)) {
            if (context) alcDestroyContext(context);
            context = nullptr;
            alcCloseDevice(device);
            device = nullptr;
            return false;
        }
        alGenSources(1, &bgmSource);
        sfxSources.resize(kVoicePoolSize, 0);
        alGenSources(static_cast<ALsizei>(sfxSources.size()), sfxSources.data());
        return true;
    }

    ALuint loadBuffer(const std::string& resourcePath) {
        if (!init()) return 0;
        if (const auto it = buffers.find(resourcePath); it != buffers.end()) return it->second;
        auto* fu = cocos2d::FileUtils::getInstance();
        if (!fu->isFileExist(resourcePath)) return 0;

        DecodedPcm pcm;
        bool ok = false;
        if (resourcePath.ends_with(".mp3")) {
            ok = decodeMp3File(fu->fullPathForFilename(resourcePath), pcm);
        } else {
            const auto raw = fu->getDataFromFile(resourcePath);
            if (!raw.isNull()) ok = decodeWavBytes(raw.getBytes(), static_cast<std::size_t>(raw.getSize()), pcm);
        }
        if (!ok || pcm.data.empty()) return 0;

        ALuint buf = 0;
        alGenBuffers(1, &buf);
        alBufferData(buf, pcm.format, pcm.data.data(), static_cast<ALsizei>(pcm.data.size()), pcm.sampleRate);
        if (alGetError() != AL_NO_ERROR) {
            alDeleteBuffers(1, &buf);
            return 0;
        }
        buffers[resourcePath] = buf;
        return buf;
    }

    ~OpenAlBackend() {
        if (!context) return;
        if (bgmSource) {
            alSourceStop(bgmSource);
            alDeleteSources(1, &bgmSource);
        }
        for (ALuint s : sfxSources) {
            if (s) alSourceStop(s);
        }
        if (!sfxSources.empty()) {
            alDeleteSources(static_cast<ALsizei>(sfxSources.size()), sfxSources.data());
        }
        for (auto& [_, b] : buffers) {
            if (b) alDeleteBuffers(1, &b);
        }
        alcMakeContextCurrent(nullptr);
        alcDestroyContext(context);
        alcCloseDevice(device);
    }
};

OpenAlBackend& backend() {
    static OpenAlBackend instance;
    return instance;
}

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

    auto& al = backend();
    const ALuint buf = al.loadBuffer(it->second.file);
    if (!buf) return;

    std::size_t sameCuePlaying = 0;
    ALuint freeSource = 0;
    for (ALuint src : al.sfxSources) {
        ALint state = AL_STOPPED;
        alGetSourcei(src, AL_SOURCE_STATE, &state);
        if (state == AL_PLAYING) {
            if (al.voiceCue[src] == key) ++sameCuePlaying;
        } else if (freeSource == 0) {
            freeSource = src;
        }
    }
    if (sameCuePlaying >= kMaxSfxOverlap || freeSource == 0) return;

    const float gain = std::clamp(sfxVolume_ * volumeScale, 0.0f, 1.0f);
    alSourceStop(freeSource);
    alSourcei(freeSource, AL_BUFFER, static_cast<ALint>(buf));
    alSourcei(freeSource, AL_LOOPING, AL_FALSE);
    alSourcef(freeSource, AL_GAIN, gain);
    alSourcePlay(freeSource);
    al.voiceCue[freeSource] = key;
    lastPlayed_[key] = now;
}

void AudioManager::playSceneBgm(BgmScene scene) {
    ensureLoaded();
    auto& al = backend();
    if (scene == BgmScene::None) {
        stopBgm();
        return;
    }
    if (scene == currentScene_ && al.bgmSource != 0) {
        ALint state = AL_STOPPED;
        alGetSourcei(al.bgmSource, AL_SOURCE_STATE, &state);
        if (state == AL_PLAYING) {
            applyMusicGain();
            return;
        }
    }

    stopBgm();
    currentScene_ = scene;

    const BgmTrackSpec& spec = bgmSpec(scene);
    currentTrackGain_ = spec.gainMultiplier;
    auto* fu = cocos2d::FileUtils::getInstance();

    std::string chosenFile;
    usingFallbackAmbient_ = false;
    if (spec.primaryFile && spec.primaryFile[0] != '\0') {
        const std::string candidates[] = {
            std::string(spec.primaryFile),
            replaceExtension(spec.primaryFile, ".mp3"),
            replaceExtension(spec.primaryFile, ".wav"),
        };
        for (const auto& candidate : candidates) {
            if (fu->isFileExist(candidate)) {
                chosenFile = candidate;
                break;
            }
        }
    }
    if (chosenFile.empty() && spec.fallbackFile && spec.fallbackFile[0] != '\0') {
        if (fu->isFileExist(spec.fallbackFile)) {
            chosenFile = spec.fallbackFile;
            usingFallbackAmbient_ = true;
        }
    }
    if (chosenFile.empty()) return;

    const ALuint buf = al.loadBuffer(chosenFile);
    if (!buf || al.bgmSource == 0) return;

    alSourceStop(al.bgmSource);
    alSourcei(al.bgmSource, AL_BUFFER, static_cast<ALint>(buf));
    alSourcei(al.bgmSource, AL_LOOPING, AL_TRUE);
    currentBgmAudioId_ = static_cast<int>(al.bgmSource);
    applyMusicGain();
    alSourcePlay(al.bgmSource);
}

void AudioManager::stopBgm() {
    auto& al = backend();
    if (al.bgmSource != 0) {
        alSourceStop(al.bgmSource);
    }
    currentBgmAudioId_ = -1;
    currentScene_ = BgmScene::None;
    usingFallbackAmbient_ = false;
}

void AudioManager::stopAll() {
    stopBgm();
    auto& al = backend();
    for (ALuint src : al.sfxSources) {
        if (src) alSourceStop(src);
    }
    activeCueIds_.clear();
}

void AudioManager::setMusicVolume(float volume) {
    musicVolume_ = std::clamp(volume, 0.0f, 1.0f);
    applyMusicGain();
}

void AudioManager::setSfxVolume(float volume) {
    sfxVolume_ = std::clamp(volume, 0.0f, 1.0f);
}

void AudioManager::setMusicMuted(bool muted) {
    musicMuted_ = muted;
    applyMusicGain();
}

void AudioManager::setSfxMuted(bool muted) {
    sfxMuted_ = muted;
}

void AudioManager::applyMusicGain() {
    auto& al = backend();
    if (al.bgmSource == 0) return;
    const float effective = musicMuted_
        ? 0.0f
        : std::clamp(musicVolume_ * currentTrackGain_ * (usingFallbackAmbient_ ? kFallbackAmbientScale : 1.0f),
                     0.0f, 1.0f);
    alSourcef(al.bgmSource, AL_GAIN, effective);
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
