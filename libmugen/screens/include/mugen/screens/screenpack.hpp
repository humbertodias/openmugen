// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <mugen/formats/font.hpp>
#include <mugen/formats/formats.hpp>
#include <mugen/formats/integer.hpp>
#include <mugen/game/stage.hpp>

namespace om {

struct Screenpack {
    SpriteFile sprites;
    SoundFile sounds;
    std::map<int, Animation> animations;
    SpriteFile fxSprites;
    std::map<int, Animation> fxAnimations;
    SoundFile common;
    std::map<int, Font> fonts;
    std::map<std::string, std::string> values;
    std::filesystem::path def;
    std::filesystem::path script;

    void load(const std::filesystem::path& file);
    int width() const { return toInt(number("info.localcoord", 0, 320)); }
    int height() const { return toInt(number("info.localcoord", 1, 240)); }
    bool has(const std::string& key) const { return values.count(key) != 0; }
    std::string text(const std::string& key, const std::string& fallback = "") const;
    double number(const std::string& key, size_t index = 0, double fallback = 0) const;
    std::vector<Layer> layers(const std::string& prefix) const;
};

}
