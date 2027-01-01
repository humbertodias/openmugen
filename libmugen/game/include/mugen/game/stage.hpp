// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <mugen/formats/formats.hpp>
#include <mugen/formats/music_cue.hpp>
#include <mugen/game/bounds.hpp>

namespace om {

struct Layer {
    int group = 0;
    int number = 0;
    double startX = 0;
    double startY = 0;
    double deltaX = 1;
    double deltaY = 1;
    int tileX = 0;
    int tileY = 0;
    bool masked = false;
    double velocityX = 0;
    double velocityY = 0;
    int blend = 0;
    bool windowed = false;
    double window[4] = {0, 0, 319, 239};
    bool parallax = false;
    double scaleTop = 1;
    double scaleBottom = 1;
    double yScaleStart = 100;
    double yScaleDelta = 0;
    double spacingX = 0;
    double spacingY = 0;
    int alpha = 255;
    int anim = -1;
    bool front = false;  // layerno 1: in front of the fighters
    bool under = false;  // layerno -1 (Ikemen GO): behind the layers of layerno 0, drawn before them
    double widthTop = 0;
    double widthBottom = 0;
    double scale = 1;  // sprite pixels to world pixels: 320 over the width of the stage's localcoord
    std::string name;
};

struct Section;
Layer parseLayer(const Section& section);

struct Stage {
    std::string name = "Training";
    SpriteFile sprites;
    std::filesystem::path spritesFile;  // [BGdef] spr, where load found it; empty without one
    std::vector<Layer> layers;
    Bounds bounds;
    double ground = 200;
    std::map<int, Animation> animations;
    double verticalFollow = 0;
    double boundHigh = 0;
    double floorTension = 0;
    double shadowScale = 0.4;
    int shadowAlpha = 96;
    int reflection = 0;
    double unit = 1;        // see Layer::scale
    int screenWidth = 320;  // of the 240 high screen; wider for a 16:9 localcoord
    MusicCue music;   // [Music] bgmusic, found next to the stage or in the folder above (the MUGEN folder)

    std::filesystem::path script;

    bool wide = false;  // set before load: a 16:9 localcoord gets a wide screen

    void load(const std::filesystem::path& def);
    void load(const std::filesystem::path& def, const std::string& text);
};

}
