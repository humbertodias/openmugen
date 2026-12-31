// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

#include <mugen/document/ini.hpp>

namespace om {

// A character's constants as written in one of its CNS, ST or CMD files: the entries of its [Data], [Size],
// [Velocity] and [Movement] sections, as Character::loadStates reads them. The game keeps the first entry of each key,
// across a character's files in the order it reads them.
struct ConstantEntry {
    size_t line = 0;
    std::string key;  // "section.name", in lower case: "data.life"
    std::string value;
};

// The file's constants entries, in order, duplicates included.
std::vector<ConstantEntry> constantEntries(const IniDocument& doc);

// The section of a constant's key ("data" for "data.life") when it is one of the four, or empty.
std::string constantSection(std::string_view key);

// Sets a constant in the file: the value of its first entry, or a new entry after the last entry of the file's first
// section of its kind, or a new section of its own after the file's last constants section (or before its first
// section, without one). Returns the entry's line. Throws std::invalid_argument for a key outside the four sections or
// without a name, or a value the game would read otherwise (empty, with ';' or a line end), changing nothing.
size_t setConstant(IniDocument& doc, std::string_view key, std::string_view value);

}
