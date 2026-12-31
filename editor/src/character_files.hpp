// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>

#include <mugen/document/ini.hpp>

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
// The same from a DEF already read, such as one being edited.
CharacterFiles characterFiles(const std::filesystem::path& def, const IniDocument& doc);
// The palettes alone (palette, acts and act), from the DEF as it is now: they change with it, while the sprite and
// animation files are the ones opened.
void readPalettes(CharacterFiles& files, const IniDocument& doc);

}
