// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include "match.hpp"
#include "stage.hpp"
#include "video.hpp"

namespace om {

void drawScene(Video& video, Match& match, const Stage& stage, const Screenpack* effects, int ticks, bool boxes);

}
