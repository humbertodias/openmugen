// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <SDL.h>

#include <atomic>
#include <map>
#include <memory>
#include <vector>

#include "fighter.hpp"
#include "music.hpp"

namespace om {

class Audio {
public:
    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    void play(const Sound& sound);
    // Plays music in place of what was playing, from its start; nullptr stops it. With loop, it goes back to the
    // music's loopStart on reaching its loopEnd.
    void playMusic(std::shared_ptr<const Music> music, bool loop, double gain);
    // 0 to 100. Applied while mixing, so a change also affects sounds already decoded.
    std::atomic<int> volume = 80;
    std::atomic<int> musicVolume = 80;  // music only, on top of volume

private:
    struct Voice {
        const std::vector<int16_t>* samples;
        size_t at;
        const void* player;
        int channel;
        double pan;
        double volume;
    };

    static void mix(void* user, Uint8* stream, int length);
    const std::vector<int16_t>* decode(const Sound& sound);

    SDL_AudioDeviceID device_ = 0;
    SDL_AudioSpec spec_{};
    std::map<std::tuple<const SoundFile*, int, int>, std::vector<int16_t>> cache_;
    std::vector<Voice> voices_;
    std::shared_ptr<const Music> music_;
    size_t musicAt_ = 0;  // in frames
    bool musicLoop_ = false;
    double musicGain_ = 1;
};

}
