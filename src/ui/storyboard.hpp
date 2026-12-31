// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <vector>

#include "formats.hpp"
#include "music.hpp"

namespace om {

// A storyboard (a character's intro and ending): scenes of animation layers over a clear color, faded in and
// out, each lasting end.time ticks.
struct Storyboard {
    struct Layer {
        int anim = -1;
        double x = 0;  // layerall.pos plus the layer's offset, in 320x240 pixels
        double y = 0;
        int start = 0;  // layerN.starttime
        int end = -1;   // layerN.endtime; -1: to the end of the scene
    };
    struct Scene {
        int fadeInTime = 0;
        std::array<int, 3> fadeInColor{0, 0, 0};
        int fadeOutTime = 0;
        std::array<int, 3> fadeOutColor{0, 0, 0};
        std::array<int, 3> clearColor{0, 0, 0};  // carried over from the scene before unless given
        std::vector<Layer> layers;
        int endTime = 0;
        MusicCue music;  // bgm and bgm.loop; a scene without bgm keeps the music of the one before
    };

    SpriteFile sprites;
    std::map<int, Animation> animations;
    std::vector<Scene> scenes;
    int startScene = 0;

    void load(const std::filesystem::path& def);
};

// Plays a storyboard a tick at a time, from its startscene to the end of its last scene.
class StoryPlayer {
public:
    explicit StoryPlayer(const Storyboard& story) : story_(story), scene_(story.startScene) {}
    void step(bool skip);
    bool finished() const { return scene_ >= static_cast<int>(story_.scenes.size()) || scene_ < 0; }
    const Storyboard::Scene* scene() const { return finished() ? nullptr : &story_.scenes[scene_]; }
    int sceneNumber() const { return scene_; }
    int tick() const { return tick_; }
    // How much of the fade color covers the screen now: 0 to 255, and which color.
    int fade(std::array<int, 3>& color) const;

private:
    const Storyboard& story_;
    int scene_;
    int tick_ = 0;
};

}
