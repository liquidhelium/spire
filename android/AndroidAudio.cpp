#include "platform/Audio.hpp"
#include "audio/include/AudioEngine.h"

namespace spire::platform::audio {
using cocos2d::AudioEngine;
namespace {
int music = AudioEngine::INVALID_AUDIO_ID;
}

bool playEffect(const std::string& file, float gain) {
    cocos2d::AudioProfile cue;
    cue.name = file;
    cue.maxInstances = 3;
    return AudioEngine::play2d(file, false, gain, &cue) != AudioEngine::INVALID_AUDIO_ID;
}

void playMusic(const std::string& file, float gain) {
    music = AudioEngine::play2d(file, true, gain);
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
