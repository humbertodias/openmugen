// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

#include <mugen/formats/music_cue.hpp>

// Decodes music files; MusicCue and findMusic, which only name and find them, are in formats.

namespace om {

constexpr int musicRate = 44100;

// A piece of music decoded to interleaved stereo at musicRate, its loop points in frames.
struct Music {
    std::vector<int16_t> samples;
    size_t loopStart = 0;
    size_t loopEnd = 0;  // one past the last frame played before going back to loopStart
    size_t frames() const { return samples.size() / 2; }
};

// Reads a WAV (PCM or float), MP3 or Ogg Vorbis file, telling them apart by their contents. Throws when the file
// can't be read or decoded.
Music loadMusic(const std::filesystem::path& file, long loopStart = 0, long loopEnd = -1);
Music decodeMusic(const std::string& bytes, long loopStart = 0, long loopEnd = -1);

}
