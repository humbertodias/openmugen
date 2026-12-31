// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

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
    void applyPalette(const std::filesystem::path& act);
    void selectPalette(int number);
    const Sprite* find(int group, int number) const;
    size_t size() const { return sprites_.size(); }
    std::shared_ptr<Palette> palette(int index) const;
    // The palette numbers selectPalette takes: those an SFF v2 brings (group 1), in order.
    std::vector<int> paletteChoices() const;

private:
    void loadSecond(const std::string& data);
    std::map<int, std::shared_ptr<Palette>> choices_;
    std::vector<std::shared_ptr<Palette>> palettes_;
    std::vector<Sprite> sprites_;
    std::map<std::pair<int, int>, size_t> index_;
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
// in lines of each frame's own line.
Animation parseAction(const std::vector<std::string>& lines, std::vector<size_t>* frameLines = nullptr);
std::map<int, Animation> loadAnimations(const std::filesystem::path& path);
struct Section;
std::map<int, Animation> animationsOf(const std::vector<Section>& sections);

struct SoundFile {
    std::map<std::pair<int, int>, std::vector<uint8_t>> waves;
    void load(const std::filesystem::path& path);
};

}
