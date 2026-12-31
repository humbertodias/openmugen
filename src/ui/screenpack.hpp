// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "formats.hpp"
#include "integer.hpp"
#include "stage.hpp"

namespace om {

struct Glyph {
    int x = 0;
    int width = 0;
};

struct Font {
    Sprite sheet;
    int width = 6;
    int height = 8;
    int spacing = 0;
    int offsetX = 0;
    int offsetY = 0;
    int colors = 0;
    std::map<char, Glyph> glyphs;
    std::shared_ptr<SpriteFile> pages;

    bool loaded() const { return pages || !glyphs.empty(); }
    const Sprite* page(char c) const;
    void load(const std::filesystem::path& path);
    int measure(const std::string& text) const;
};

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

    void load(const std::filesystem::path& file);
    int width() const { return toInt(number("info.localcoord", 0, 320)); }
    int height() const { return toInt(number("info.localcoord", 1, 240)); }
    bool has(const std::string& key) const { return values.count(key) != 0; }
    std::string text(const std::string& key, const std::string& fallback = "") const;
    double number(const std::string& key, size_t index = 0, double fallback = 0) const;
    std::vector<Layer> layers(const std::string& prefix) const;
};

}
