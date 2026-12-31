// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <string>

#include <mugen/formats/formats.hpp>

namespace om {

// A font: an FNT file (a PCX sheet and a map of its glyphs) or a DEF naming an SFF with a sprite per character.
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

}
