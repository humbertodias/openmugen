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

inline std::string fontBytes(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char lead = text[i];
        const unsigned char next = i + 1 < text.size() ? text[i + 1] : 0;
        if ((lead == 0xC2 || lead == 0xC3) && (next & 0xC0) == 0x80) {
            out += static_cast<char>(lead == 0xC2 ? next : next + 0x40);
            ++i;
        } else {
            out += text[i];
        }
    }
    return out;
}

inline char plainLetter(char c) {
    if (static_cast<unsigned char>(c) == 0xF1) return 'n';
    return static_cast<unsigned char>(c) == 0xD1 ? 'N' : c;
}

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
    const Glyph* glyph(char c) const;
    void load(const std::filesystem::path& path);
    int measure(const std::string& text) const;
};

}
