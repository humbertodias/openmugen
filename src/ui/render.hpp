// SPDX-License-Identifier: MIT

#pragma once

#include "match.hpp"
#include "stage.hpp"
#include "video.hpp"

namespace om {

void drawScene(Video& video, Match& match, const Stage& stage, const Screenpack* effects, int ticks, bool boxes);

}
