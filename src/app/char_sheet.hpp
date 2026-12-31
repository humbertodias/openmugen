// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <filesystem>
#include <string>

namespace om {

struct SheetNumber {
    const char* label;
    const char* section;
    const char* key;
    int fallback;
    int step;
    int low;
    int high;
    bool percent;
};

constexpr std::array<SheetNumber, 6> sheetNumbers = {{{"Life", "Data", "life", 1000, 50, 1, 9999, false},
                                                      {"Power", "Data", "power", 3000, 500, 0, 9000, false},
                                                      {"Attack", "Data", "attack", 100, 5, 1, 500, false},
                                                      {"Defence", "Data", "defence", 100, 5, 1, 500, false},
                                                      {"Width %", "Size", "xscale", 100, 2, 10, 300, true},
                                                      {"Height %", "Size", "yscale", 100, 2, 10, 300, true}}};

constexpr std::array<const char*, 3> sheetTexts = {"Name", "Author", "Description"};

struct CharSheet {
    std::filesystem::path def;
    std::filesystem::path cns;
    std::array<std::string, sheetTexts.size()> texts;
    std::array<int, sheetNumbers.size()> numbers{};
    std::array<std::string, sheetTexts.size()> savedTexts;
    std::array<int, sheetNumbers.size()> savedNumbers{};
};

CharSheet loadSheet(const std::filesystem::path& def);
void saveSheet(CharSheet& sheet);

}
