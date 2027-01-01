// SPDX-License-Identifier: MIT

// Loads a character with the installed libmugen and says what it has: mugen_package <character.def> <data folder>.

#include <cstdio>
#include <exception>
#include <mugen/game/character.hpp>

int main(int argc, char** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "usage: mugen_package <character.def> <data folder>\n");
        return 2;
    }
    try {
        om::Character character;
        character.load(argv[1], {argv[2]}, 1);
        std::printf("%s: %zu states, %zu animations, %zu sprites\n", character.name.c_str(), character.states.size(),
                    character.animations.size(), character.sprites.size());
        return character.states.empty() ? 1 : 0;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "%s\n", e.what());
        return 1;
    }
}
