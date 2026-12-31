// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <string>
#include <vector>

namespace om {

// A MUGEN install's select.def: its characters and stages, in the file's order. Nothing is checked to exist.
struct SelectDef {
    struct Character {
        std::string name;           // as written: a folder in chars, or a .def path under chars
        std::filesystem::path def;  // its DEF: chars/<name>/<name>.def, or chars/<name> when name is a file
        std::string stage;          // the stage written after it, empty when none
    };
    std::vector<Character> characters;
    // Each character's stage and the [ExtraStages], as they come, in mugen.
    std::vector<std::filesystem::path> stages;
};

// Reads select.def, looking for characters in mugen/chars and stages in mugen. Throws when it can't be read.
SelectDef loadSelect(const std::filesystem::path& file, const std::filesystem::path& mugen);

}
