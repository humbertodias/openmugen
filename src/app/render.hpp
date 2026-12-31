// SPDX-License-Identifier: MIT

#pragma once

#include <mugen/game/match.hpp>
#include <mugen/game/particles.hpp>
#include <mugen/game/stage.hpp>
#include "video.hpp"

namespace om {

void drawScene(Video& video, Match& match, const Stage& stage, const Screenpack* effects, int ticks, bool boxes,
               const Particles* particles = nullptr, const std::vector<Layer>* layers = nullptr);

}
