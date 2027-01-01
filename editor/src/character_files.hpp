// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <vector>

#include <mugen/document/ini.hpp>

namespace om::editor {

// The files of a character the editor opens, from its DEF's [Files], found as the game finds them.
struct CharacterFiles {
    std::filesystem::path def;
    std::filesystem::path sprite;  // [Files] sprite
    std::filesystem::path anim;    // [Files] anim
    std::filesystem::path cmd;     // [Files] cmd, empty when there is none
    std::filesystem::path sound;   // [Files] sound, empty when there is none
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
// The CNS, ST and CMD files whose states the game reads, in its order (cns, st, st0 to st9, cmd), each once, and only
// those that exist; stcommon is left out, as it is shared by every character.
std::vector<std::filesystem::path> stateFiles(const std::filesystem::path& def, const IniDocument& doc);

// A file the DEF's [Files] names that isn't there: its key, its name as written, and where the game would look for it.
struct MissingFile {
    std::string key;
    std::string written;
    std::filesystem::path path;
};
// Those of sprite, anim, cmd, cns, st, st0 to st9, sound and pal1 to pal12, in that order, each place once. In the
// browser the editor has only the folder uploaded, and asks for these. stcommon is left out: the game also finds it
// in its data folders.
std::vector<MissingFile> missingFiles(const std::filesystem::path& def, const IniDocument& doc);

// A character's DEF in a folder or the folders in it: a DEF whose [Files] names an anim, the one named as its folder
// first (kfm/kfm.def), then in name order. Empty when there is none. A character's folder has other DEFs, such as its
// storyboards, which have no [Files].
std::filesystem::path findCharacter(const std::filesystem::path& folder);

}
