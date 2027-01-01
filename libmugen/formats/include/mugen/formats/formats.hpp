// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include <mugen/formats/diagnostic.hpp>

namespace om {

using Palette = std::array<uint32_t, 256>;

struct Sprite {
    int group = 0;
    int number = 0;
    int axisX = 0;
    int axisY = 0;
    int width = 0;
    int height = 0;
    bool shared = false;
    std::vector<uint8_t> pixels;      // palette indices
    std::shared_ptr<Palette> palette;
    std::vector<uint32_t> rgba;       // instead of pixels and palette: colors of their own (PNG24 and PNG32)
    bool truecolor() const { return !rgba.empty(); }
    bool drawable() const { return truecolor() || palette; }
};

Sprite decodeImage(const std::string& pcx);

// A sprite's colors, row by row, as 0xAARRGGBB with alpha 0 for transparent (QImage's ARGB32): its own, or its
// pixels through palette, or through its own palette when palette is null. Empty when it can't be drawn.
std::vector<uint32_t> spriteColors(const Sprite& sprite, const Palette* palette = nullptr);

class SpriteFile {
public:
    void load(const std::filesystem::path& path);
    void parse(const std::string& data);  // an SFF file's bytes, as load reads them
    // The sprites as an SFF file of version 1 or 2, which parse reads back as the same sprites: their group, number,
    // axis, size, pixels or colors, palette colors, and whether they are shared (those an ACT file recolors).
    // Identical pixels are written once, the later sprites linking to the first. Throws std::invalid_argument for a
    // version other than 1 or 2, or a sprite the version can't hold: pixels or colors that don't match its size, or
    // a size, group, number or axis beyond the format's fields.
    //
    // SFF v1 holds palette sprites only, not colors of their own (PNG24 and PNG32), nor palette choices. As the game
    // reads SFF v1, a sprite can take the palette of the sprite before it (the one before it that isn't 9000,n with n
    // not 0), and the shared sprites are those with the first palette: a sprite takes that palette when it has its
    // colors and is shared alike, and otherwise brings its own. So a shared sprite after one with other colors can't
    // stay shared: it brings a copy, which reads back not shared. A sprite without a palette takes the one before it.
    // When that would leave a shared sprite not shared (one of its own colors first, or between shared ones), the
    // shared sprites are written first, then the others, each in their order: parse reads them back in that order,
    // which the game doesn't mind (it finds sprites by group and number).
    //
    // SFF v2 (version 2.00, whose palettes' index 0 is transparent) keeps the palette choices as group 1, and holds
    // colors of their own as PNG. Palette 0 is the shared one: the shared sprites' palette, or the first choice without
    // them. A shared sprite with other colors than palette 0 brings its own, and reads back not shared.
    std::string encode(int version = 1) const;
    void save(const std::filesystem::path& path, int version = 1) const;  // encode, written; throws when it can't be
    const std::vector<Sprite>& sprites() const { return sprites_; }
    // Adds the sprite at the end, or replaces in place the one with its group and number.
    void put(Sprite sprite);
    // Adds the sprite before the one at position (at the end past them); throws std::invalid_argument when a sprite
    // has its group and number already.
    void insert(size_t position, Sprite sprite);
    int version() const { return version_; }  // the SFF version parse read, 1 or 2; 1 before any
    bool remove(int group, int number);  // false when there is no such sprite
    void applyPalette(const std::filesystem::path& act);
    void selectPalette(int number);
    const Sprite* find(int group, int number) const;
    size_t size() const { return sprites_.size(); }
    std::shared_ptr<Palette> palette(int index) const;
    // The palette numbers selectPalette takes: those an SFF v2 brings (group 1), in order.
    std::vector<int> paletteChoices() const;

private:
    void loadFirst(const std::string& data);
    void loadSecond(const std::string& data);
    void reindex();
    std::string encodeFirst() const;
    // The subfiles of an SFF v1 from offset start on; kept tells whether each shared sprite reads back shared.
    static std::string encodeSubfiles(const std::vector<const Sprite*>& list, size_t start, bool& kept);
    std::string encodeSecond() const;
    std::map<int, std::shared_ptr<Palette>> choices_;
    std::vector<std::shared_ptr<Palette>> palettes_;
    std::vector<Sprite> sprites_;
    std::map<std::pair<int, int>, size_t> index_;
    int version_ = 1;
};

struct Box {
    double x1 = 0;
    double y1 = 0;
    double x2 = 0;
    double y2 = 0;
    bool operator==(const Box&) const = default;
};

struct Frame {
    int group = 0;
    int number = 0;
    int x = 0;
    int y = 0;
    int time = 1;
    bool flipH = false;
    bool flipV = false;
    bool additive = false;
    bool subtractive = false;
    int alpha = 255;
    double scaleX = 1;
    double scaleY = 1;
    double angle = 0;
    bool lerpOffset = false;
    bool lerpScale = false;
    bool lerpAngle = false;
    bool lerpBlend = false;
    std::vector<Box> attack;
    std::vector<Box> body;
    bool operator==(const Frame&) const = default;
};

struct Animation {
    std::vector<Frame> frames;
    int loopStart = 0;
    bool operator==(const Animation&) const = default;

    int startOf(int element) const;
    int totalTime() const;
    int elementAt(int tick) const;
    int wrap(int tick) const;
    Frame sample(int tick) const;
};

// One [Begin Action n] of an AIR file, from its lines as parseIni gives them. frameLines, when given, gets the index
// in lines of each frame's own line; skipped, the index of each line the game skips: an element with fewer than five
// values, or a box before any Clsn line.
Animation parseAction(const std::vector<std::string>& lines, std::vector<size_t>* frameLines = nullptr,
                      std::vector<size_t>* skipped = nullptr);
std::map<int, Animation> loadAnimations(const std::filesystem::path& path);
struct Section;
std::map<int, Animation> animationsOf(const std::vector<Section>& sections);
// What the game skips or can't find in an AIR file, where it is: lines it skips, actions without elements (left out)
// or whose number an action before them has (the first is kept), and, given the character's sprites, elements showing
// a sprite that isn't there (group and number from 0: -1 is no sprite).
std::vector<Diagnostic> checkAnimations(const std::vector<Section>& sections, const std::filesystem::path& file,
                                        const SpriteFile* sprites = nullptr);

// An SND's sounds, by group and number: each a WAV file's bytes. Adding, replacing or removing one is a change to
// waves.
struct SoundFile {
    std::map<std::pair<int, int>, std::vector<uint8_t>> waves;
    void load(const std::filesystem::path& path);
    void parse(const std::string& data);  // an SND file's bytes, as load reads them
    // The sounds as an SND file, in group and number order, which parse reads back as the same sounds. Throws
    // std::invalid_argument for a negative group or number.
    std::string encode() const;
    void save(const std::filesystem::path& path) const;  // encode, written to path; throws when it can't be
};

}
