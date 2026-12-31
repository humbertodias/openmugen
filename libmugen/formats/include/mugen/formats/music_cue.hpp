// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace om {

// What should be playing: a music file, whether it loops and between which points, and how loud.
struct MusicCue {
    std::filesystem::path file;  // empty: silence
    bool loop = true;
    double volume = 1;     // 1 is the file's own level
    long loopStart = 0;    // in the file's samples, as the DEF files give them
    long loopEnd = -1;     // -1: the end of the file
    bool operator==(const MusicCue&) const = default;
};

// The first of bases/name that exists, matching the file name's case loosely; empty when none does.
std::filesystem::path findMusic(const std::string& name, const std::vector<std::filesystem::path>& bases);

}
