// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "input.hpp"

#include <cstdlib>

#include "command.hpp"
#include "text.hpp"

namespace om {

namespace {

struct Binding {
    SDL_Scancode code;
    uint16_t key;
};

const std::vector<Binding> firstKeys = {
    {SDL_SCANCODE_W, KeyUp}, {SDL_SCANCODE_S, KeyDown}, {SDL_SCANCODE_A, KeyLeft},      {SDL_SCANCODE_D, KeyRight},
    {SDL_SCANCODE_U, KeyX},  {SDL_SCANCODE_I, KeyY},    {SDL_SCANCODE_O, KeyZ},         {SDL_SCANCODE_J, KeyA},
    {SDL_SCANCODE_K, KeyB},  {SDL_SCANCODE_L, KeyC},    {SDL_SCANCODE_RETURN, KeyStart}};

const std::vector<Binding> secondKeys = {
    {SDL_SCANCODE_UP, KeyUp},       {SDL_SCANCODE_DOWN, KeyDown},     {SDL_SCANCODE_LEFT, KeyLeft},
    {SDL_SCANCODE_RIGHT, KeyRight}, {SDL_SCANCODE_KP_4, KeyX},        {SDL_SCANCODE_KP_5, KeyY},
    {SDL_SCANCODE_KP_6, KeyZ},      {SDL_SCANCODE_KP_1, KeyA},        {SDL_SCANCODE_KP_2, KeyB},
    {SDL_SCANCODE_KP_3, KeyC},      {SDL_SCANCODE_KP_ENTER, KeyStart}};

uint16_t keyboardFrom(const std::vector<Binding>& bindings) {
    const Uint8* state = SDL_GetKeyboardState(nullptr);
    uint16_t keys = 0;
    for (const Binding& b : bindings)
        if (state[b.code]) keys |= b.key;
    return keys;
}

}

uint16_t readPad(SDL_GameController* c) {
    if (!c) return 0;
    uint16_t keys = 0;
    auto button = [&](SDL_GameControllerButton b, uint16_t key) {
        if (SDL_GameControllerGetButton(c, b)) keys |= key;
    };
    button(SDL_CONTROLLER_BUTTON_DPAD_UP, KeyUp);
    button(SDL_CONTROLLER_BUTTON_DPAD_DOWN, KeyDown);
    button(SDL_CONTROLLER_BUTTON_DPAD_LEFT, KeyLeft);
    button(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, KeyRight);
    button(SDL_CONTROLLER_BUTTON_X, KeyX);
    button(SDL_CONTROLLER_BUTTON_Y, KeyY);
    button(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, KeyZ);
    button(SDL_CONTROLLER_BUTTON_A, KeyA);
    button(SDL_CONTROLLER_BUTTON_B, KeyB);
    button(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, KeyC);
    button(SDL_CONTROLLER_BUTTON_START, KeyStart);
    int x = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTX);
    int y = SDL_GameControllerGetAxis(c, SDL_CONTROLLER_AXIS_LEFTY);
    if (x < -16000) keys |= KeyLeft;
    if (x > 16000) keys |= KeyRight;
    if (y < -16000) keys |= KeyUp;
    if (y > 16000) keys |= KeyDown;
    return keys;
}

std::vector<uint16_t> parseScript(const std::string& script) {
    std::vector<uint16_t> out;
    for (const std::string& part : splitList(script)) {
        size_t colon = part.find(':');
        if (colon == std::string::npos) continue;
        uint16_t keys = 0;
        for (char c : part.substr(0, colon)) {
            switch (c) {
                case 'U': keys |= KeyUp; break;
                case 'D': keys |= KeyDown; break;
                case 'L': keys |= KeyLeft; break;
                case 'R': keys |= KeyRight; break;
                case 'a': keys |= KeyA; break;
                case 'b': keys |= KeyB; break;
                case 'c': keys |= KeyC; break;
                case 'x': keys |= KeyX; break;
                case 'y': keys |= KeyY; break;
                case 'z': keys |= KeyZ; break;
                case 's': keys |= KeyStart; break;
                default: break;
            }
        }
        for (int i = std::atoi(part.c_str() + colon + 1); i > 0; --i) out.push_back(keys);
    }
    return out;
}

// The default bindings above, in keyActions order, with the configured names replacing them.
std::vector<Binding> bindings(int player, const KeyNames& names) {
    static const uint16_t order[] = {KeyUp, KeyDown, KeyLeft, KeyRight, KeyA, KeyB, KeyC, KeyX, KeyY, KeyZ, KeyStart};
    std::vector<Binding> out;
    for (size_t action = 0; action < names.size(); ++action) {
        SDL_Scancode code = SDL_SCANCODE_UNKNOWN;
        if (!names[action].empty()) code = SDL_GetScancodeFromName(names[action].c_str());
        if (code == SDL_SCANCODE_UNKNOWN)
            for (const Binding& b : player == 0 ? firstKeys : secondKeys)
                if (b.key == order[action]) code = b.code;
        out.push_back({code, order[action]});
    }
    return out;
}

uint16_t readKeyboard(int player, const KeyNames& names) {
    static KeyNames last[2];
    static std::vector<Binding> cached[2] = {firstKeys, secondKeys};
    if (names != last[player]) {
        last[player] = names;
        cached[player] = bindings(player, names);
    }
    return keyboardFrom(cached[player]);
}

std::string keyLabel(int player, size_t action, const KeyNames& names) {
    return SDL_GetScancodeName(bindings(player, names)[action].code);
}

}
