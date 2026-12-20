#pragma once

#include "spire/game/run/Adventure.hpp"

#include <chrono>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace spire::audio {

enum class BgmScene {
    None,
    MainMenu,
    CharSelect,
    Map,
    BattleNormal,
    EliteMonopolist,
    EliteParanoid,
    EliteTwins,
    CampfireDoubao,
    CampfireWhiteDragon,
    CampfireCatGirl,
    BossDarioP1,
    BossDarioP2,
    Victory,
};

struct BgmTrackSpec {
    BgmScene scene;
    const char* sceneName;
    const char* targetTitle;
    const char* primaryFile;   // e.g. "bgm/into_the_unknown.ogg"
    const char* fallbackFile;  // bundled local ambient fallback e.g. "sfx/08-ambient/abyss.wav"
    float gainMultiplier = 1.0f; // Battlefield 1 tracks lowered so combat SFX stays clear
};

class AudioManager {
public:
    static AudioManager& instance();

    void ensureLoaded();

    // Plays one of the 70 V2 SFX cues by stable cue ID (e.g. "click", "hit", "heavy", "block", "coins").
    // Applies per-cue cooldown throttling (default 55ms) and overlap limiting.
    void playSfx(std::string_view cueId, float volumeScale = 1.0f, int minIntervalMs = 55);

    // Switches scene BGM/ambient with crossfade semantics. Same scene is a no-op (never restarts on redraw).
    void playSceneBgm(BgmScene scene);
    void stopBgm();
    void stopAll();

    // Volume & mute controls
    void setMusicVolume(float volume);
    void setSfxVolume(float volume);
    void setMusicMuted(bool muted);
    void setSfxMuted(bool muted);
    [[nodiscard]] float musicVolume() const { return musicVolume_; }
    [[nodiscard]] float sfxVolume() const { return sfxVolume_; }
    [[nodiscard]] bool isMusicMuted() const { return musicMuted_; }
    [[nodiscard]] bool isSfxMuted() const { return sfxMuted_; }
    [[nodiscard]] BgmScene currentBgmScene() const { return currentScene_; }
    [[nodiscard]] static const BgmTrackSpec& bgmSpec(BgmScene scene);
    [[nodiscard]] static BgmScene bgmForMerchant(game::MerchantId merchant);

private:
    AudioManager() = default;
    void applyMusicGain();

    struct SfxEntry {
        std::string file;
        bool loop = false;
    };

    bool loaded_ = false;
    std::unordered_map<std::string, SfxEntry> sfxMap_;
    std::unordered_map<std::string, std::chrono::steady_clock::time_point> lastPlayed_;
    std::unordered_map<std::string, std::vector<int>> activeCueIds_;

    BgmScene currentScene_ = BgmScene::None;
    int currentBgmAudioId_ = -1;
    float currentTrackGain_ = 1.0f;
    bool usingFallbackAmbient_ = false;
    float musicVolume_ = 0.55f;
    float sfxVolume_ = 0.80f;
    bool musicMuted_ = false;
    bool sfxMuted_ = false;
};

} // namespace spire::audio
