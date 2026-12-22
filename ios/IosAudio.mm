#include "platform/Audio.hpp"

#include "audio/include/AudioEngine.h"
#include "platform/CCFileUtils.h"

#import <AVFoundation/AVFoundation.h>
#import <dispatch/dispatch.h>
#include <cstdint>

namespace spire::platform::audio {
namespace {
constexpr NSTimeInterval kCrossfadeSeconds = 0.35;

AVAudioPlayer *musicPlayer = nil;
AVAudioPlayer *fadingOutPlayer = nil;
float musicGain = 1.0f;
bool suspended = false;
std::uint64_t fadeToken = 0;

void ensureAudioSessionConfigured(bool reactivate = false) {
    static bool configured = false;
    AVAudioSession *session = [AVAudioSession sharedInstance];
    NSError *error = nil;
    if (!configured) {
        configured = true;
        [session setCategory:AVAudioSessionCategoryAmbient error:&error];
        [session setActive:YES error:&error];
    } else if (reactivate) {
        [session setActive:YES error:&error];
    }
}
} // namespace

bool playEffect(const std::string &file, float gain) {
    ensureAudioSessionConfigured();
    return cocos2d::AudioEngine::play2d(file, false, gain) != cocos2d::AudioEngine::INVALID_AUDIO_ID;
}

void stopEffects() {
    cocos2d::AudioEngine::stopAll();
}

bool playMusic(const std::string &file, float gain) {
    ensureAudioSessionConfigured();

    const std::string fullPath = cocos2d::FileUtils::getInstance()->fullPathForFilename(file);
    if (fullPath.empty()) {
        return false;
    }

    NSString *nsPath = [NSString stringWithUTF8String:fullPath.c_str()];
    if (!nsPath) {
        return false;
    }

    NSURL *url = [NSURL fileURLWithPath:nsPath];
    NSError *error = nil;
    AVAudioPlayer *nextPlayer = [[AVAudioPlayer alloc] initWithContentsOfURL:url error:&error];
    if (!nextPlayer || error) {
        return false;
    }

    nextPlayer.numberOfLoops = -1;
    if (![nextPlayer prepareToPlay]) {
        return false;
    }

    if (fadingOutPlayer != nil) {
        ++fadeToken;
        [fadingOutPlayer stop];
        fadingOutPlayer = nil;
    }

    if (musicPlayer != nil) {
        if (musicPlayer.isPlaying && !suspended) {
            fadingOutPlayer = musicPlayer;
            [fadingOutPlayer setVolume:0.0f fadeDuration:kCrossfadeSeconds];
            const std::uint64_t token = ++fadeToken;
            dispatch_after(
                dispatch_time(DISPATCH_TIME_NOW, static_cast<int64_t>((kCrossfadeSeconds + 0.02) * NSEC_PER_SEC)),
                dispatch_get_main_queue(),
                ^{
                    if (fadeToken == token && fadingOutPlayer != nil) {
                        [fadingOutPlayer stop];
                        fadingOutPlayer = nil;
                    }
                });
        } else {
            [musicPlayer stop];
        }
    }

    musicPlayer = nextPlayer;
    musicGain = gain;

    if (suspended) {
        musicPlayer.volume = musicGain;
    } else {
        musicPlayer.volume = 0.0f;
        if (![musicPlayer play]) {
            musicPlayer = nil;
            return false;
        }
        [musicPlayer setVolume:musicGain fadeDuration:kCrossfadeSeconds];
    }

    return true;
}

bool playingMusic() {
    return musicPlayer != nil;
}

void stopMusic() {
    ++fadeToken;
    if (fadingOutPlayer != nil) {
        [fadingOutPlayer stop];
        fadingOutPlayer = nil;
    }
    if (musicPlayer != nil) {
        [musicPlayer stop];
        musicPlayer = nil;
    }
}

void setMusicGain(float gain) {
    musicGain = gain;
    if (musicPlayer != nil) {
        musicPlayer.volume = musicGain;
    }
}

void suspend() {
    suspended = true;
    if (fadingOutPlayer != nil) {
        ++fadeToken;
        [fadingOutPlayer stop];
        fadingOutPlayer = nil;
    }
    if (musicPlayer != nil && musicPlayer.isPlaying) {
        [musicPlayer pause];
    }
    cocos2d::AudioEngine::pauseAll();
}

void resume() {
    suspended = false;
    ensureAudioSessionConfigured(true);
    if (musicPlayer != nil && !musicPlayer.isPlaying) {
        musicPlayer.volume = musicGain;
        [musicPlayer play];
    }
    cocos2d::AudioEngine::resumeAll();
}
} // namespace spire::platform::audio
