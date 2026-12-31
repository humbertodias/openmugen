// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>

namespace om::editor {

// The files of a character the editor opens, from its DEF's [Files], found as the game finds them.
struct CharacterFiles {
    std::filesystem::path def;
    std::filesystem::path sprite;  // [Files] sprite
    std::filesystem::path anim;    // [Files] anim
    std::filesystem::path act;     // the ACT of the first palette, empty when there is none
    int palette = 1;               // the first palette: [Info] pal.defaults' first, or 1
    std::map<int, std::filesystem::path> acts;  // [Files] pal1 to pal12 that exist
};

// Throws when the DEF can't be read or names no sprite or anim file.
CharacterFiles findCharacterFiles(const std::filesystem::path& def);

}
