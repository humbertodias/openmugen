// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <SDL.h>

#include <cstdint>
#include <string>
#include <vector>

#include "settings.hpp"

namespace om {

struct Keys {
    uint16_t first = 0;
    uint16_t second = 0;
};

uint16_t readKeyboard(int player, const KeyNames& names);
// The key bound to an action: the configured name, or the default one.
std::string keyLabel(int player, size_t action, const KeyNames& names);
uint16_t readPad(SDL_GameController* pad);
std::vector<uint16_t> parseScript(const std::string& script);

}
