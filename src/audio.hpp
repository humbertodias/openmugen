// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <SDL.h>

#include <atomic>
#include <map>
#include <vector>

#include "fighter.hpp"

namespace om {

class Audio {
public:
    Audio();
    ~Audio();
    Audio(const Audio&) = delete;
    Audio& operator=(const Audio&) = delete;

    void play(const Sound& sound);
    // 0 to 100. Applied while mixing, so a change also affects sounds already decoded.
    std::atomic<int> volume = 80;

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
};

}
