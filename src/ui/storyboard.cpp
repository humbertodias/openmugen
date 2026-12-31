// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "storyboard.hpp"

#include <algorithm>

#include "text.hpp"

namespace om {

void Storyboard::load(const std::filesystem::path& def) {
    std::filesystem::path base = def.parent_path();
    scenes.clear();
    animations = loadAnimations(def);
    std::array<int, 3> clear{0, 0, 0};
    double allX = 0, allY = 0;
    MusicCue music;
    // bgm is looked for next to the storyboard, then up to the MUGEN folder (chars/name/intro.def).
    std::vector<std::filesystem::path> bases{base, base.parent_path(), base.parent_path().parent_path()};
    for (const Section& s : parseIni(def)) {
        auto number = [&](const std::string& key, size_t index, double fallback) {
            return numberAt(splitList(s.get(key)), index, fallback);
        };
        auto color = [&](const std::string& key, std::array<int, 3> fallback) {
            if (s.get(key).empty()) return fallback;
            for (size_t i = 0; i < 3; ++i) fallback[i] = std::clamp(static_cast<int>(number(key, i, 0)), 0, 255);
            return fallback;
        };
        if (s.title == "scenedef") {
            if (!s.get("spr").empty()) sprites.load(resolveFile(base, unquote(s.get("spr"))));
            startScene = static_cast<int>(number("startscene", 0, 0));
            continue;
        }
        if (s.title.rfind("scene", 0) != 0 || s.title == "scenedef") continue;
        Scene scene;
        scene.fadeInTime = static_cast<int>(number("fadein.time", 0, 0));
        scene.fadeInColor = color("fadein.col", scene.fadeInColor);
        scene.fadeOutTime = static_cast<int>(number("fadeout.time", 0, 0));
        scene.fadeOutColor = color("fadeout.col", scene.fadeOutColor);
        clear = scene.clearColor = color("clearcolor", clear);
        if (!s.get("layerall.pos").empty()) {
            allX = number("layerall.pos", 0, 0);
            allY = number("layerall.pos", 1, 0);
        }
        for (int i = 0; i < 10; ++i) {
            std::string key = "layer" + std::to_string(i);
            if (s.get(key + ".anim").empty()) continue;
            Layer layer;
            layer.anim = static_cast<int>(number(key + ".anim", 0, -1));
            layer.x = allX + number(key + ".offset", 0, 0);
            layer.y = allY + number(key + ".offset", 1, 0);
            layer.start = static_cast<int>(number(key + ".starttime", 0, 0));
            layer.end = static_cast<int>(number(key + ".endtime", 0, -1));
            scene.layers.push_back(layer);
        }
        if (s.has("bgm")) {
            music = {};
            music.file = findMusic(s.get("bgm"), bases);
            music.loop = number("bgm.loop", 0, 0) != 0;
        }
        scene.music = music;
        scene.endTime = static_cast<int>(number("end.time", 0, 100));
        scenes.push_back(scene);
    }
    startScene = std::clamp(startScene, 0, std::max(0, static_cast<int>(scenes.size()) - 1));
}

void StoryPlayer::step(bool skip) {
    if (finished()) return;
    if (skip) {
        scene_ = static_cast<int>(story_.scenes.size());
        return;
    }
    if (++tick_ >= story_.scenes[scene_].endTime) {
        ++scene_;
        tick_ = 0;
    }
}

int StoryPlayer::fade(std::array<int, 3>& color) const {
    const Storyboard::Scene* s = scene();
    if (!s) return 0;
    if (tick_ < s->fadeInTime) {
        color = s->fadeInColor;
        return 255 - 255 * tick_ / s->fadeInTime;
    }
    int outFrom = s->endTime - s->fadeOutTime;
    if (s->fadeOutTime > 0 && tick_ >= outFrom) {
        color = s->fadeOutColor;
        return std::min(255, 255 * (tick_ - outFrom + 1) / s->fadeOutTime);
    }
    return 0;
}

}
