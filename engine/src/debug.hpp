// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include "match.hpp"
#include "video.hpp"

namespace om {

struct DebugInfo {
    double fps = 0;
    double workTime = 0;
    int frame = 0;
    bool paused = false;
    bool boxes = false;
    const char* screen = "";
};

void drawDebug(Video& video, Match* match, const DebugInfo& info);

}
