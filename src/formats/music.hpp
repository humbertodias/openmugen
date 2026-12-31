// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace om {

constexpr int musicRate = 44100;

// What should be playing: a music file, whether it loops and between which points, and how loud.
struct MusicCue {
    std::filesystem::path file;  // empty: silence
    bool loop = true;
    double volume = 1;     // 1 is the file's own level
    long loopStart = 0;    // in the file's samples, as the DEF files give them
    long loopEnd = -1;     // -1: the end of the file
    bool operator==(const MusicCue&) const = default;
};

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

// The first of bases/name that exists, matching the file name's case loosely; empty when none does.
std::filesystem::path findMusic(const std::string& name, const std::vector<std::filesystem::path>& bases);

}
