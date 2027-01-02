// SPDX-License-Identifier: MIT

#pragma once

#include <SDL3/SDL.h>

#include <atomic>
#include <map>
#include <memory>
#include <mugen/formats/music_cue.hpp>
#include <vector>

#include <mugen/game/fighter.hpp>
#include <mugen/music/music.hpp>

namespace om {

class Audio {
public:
    explicit Audio(bool openDevice = true);
    // With no device, the frontend pulls interleaved samples on the game thread.
    void mix(int16_t* out, size_t count);
    void updateMusic(const MusicCue& wanted);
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

    // SDL asks for more audio on its own thread, with the stream locked; mix fills out with count samples.
    static void SDLCALL request(void* user, SDL_AudioStream* stream, int additional, int total);
    MusicCue cue_;
    const std::vector<int16_t>* decode(const Sound& sound);

    SDL_AudioStream* stream_ = nullptr;  // 16-bit stereo at 44100 Hz, on the default output
    std::vector<int16_t> mixed_;
    std::map<std::tuple<const SoundFile*, int, int>, std::vector<int16_t>> cache_;
    std::vector<Voice> voices_;
    std::shared_ptr<const Music> music_;
    size_t musicAt_ = 0;  // in frames
    bool musicLoop_ = false;
    double musicGain_ = 1;
};

}
