#include "platform/Audio.hpp"
#include "audio/include/AudioEngine.h"

namespace spire::platform::audio {
using cocos2d::AudioEngine;
namespace {
int music = AudioEngine::INVALID_AUDIO_ID;
}

bool playEffect(const std::string& file, float gain) {
    return AudioEngine::play2d(file, false, gain) != AudioEngine::INVALID_AUDIO_ID;
}

bool playMusic(const std::string& file, float gain) {
    const int next = AudioEngine::play2d(file, true, gain);
    if (next == AudioEngine::INVALID_AUDIO_ID) return false;
    if (music != AudioEngine::INVALID_AUDIO_ID) AudioEngine::stop(music);
    music = next;
    return true;
}

bool playingMusic() {
    return music != AudioEngine::INVALID_AUDIO_ID && AudioEngine::getState(music) != AudioEngine::AudioState::ERROR;
}

void stopMusic() {
    if (music != AudioEngine::INVALID_AUDIO_ID) AudioEngine::stop(music);
    music = AudioEngine::INVALID_AUDIO_ID;
}

void stopEffects() {
    // AudioManager stops the music first when resetting the whole mixer.
    AudioEngine::stopAll();
}

void setMusicGain(float gain) {
    if (music != AudioEngine::INVALID_AUDIO_ID) AudioEngine::setVolume(music, gain);
}

void suspend() { AudioEngine::pauseAll(); }
void resume() { AudioEngine::resumeAll(); }
} // namespace spire::platform::audio
