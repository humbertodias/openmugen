// SPDX-License-Identifier: MIT

#include <cstdio>

#include <mugen/formats/text.hpp>
#include "game.hpp"

namespace om {

#ifdef OM_LUA
namespace {

std::unique_ptr<SceneScript> openScript(const std::filesystem::path& path) {
    if (path.empty()) return nullptr;
    try {
        return std::make_unique<SceneScript>(path);
    } catch (const std::exception& error) {
        std::fprintf(stderr, "script: %s\n", error.what());
        return nullptr;
    }
}

}
#endif

void Game::loadScripts() {
#ifdef OM_LUA
    menuScript_ = settings.lua ? openScript(system_.script) : nullptr;
    hudScript_ = settings.lua ? openScript(fight_.script) : nullptr;
    stageScript_ = settings.lua ? openScript(stage_ ? stage_->script : std::filesystem::path()) : nullptr;
#endif
}

void Game::runScripts([[maybe_unused]] Video& video) {
    scene_ = {};
#ifdef OM_LUA
    if (!settings.lua) return;
    SceneView view;
    view.screen = lower(screenName());
    view.tick = ticks_;
    view.width = canvasWidth();
    view.height = canvasHeight();
    std::vector<SceneScript*> scripts;
    if (screen_ == Screen::Fight) {
        view.camera = match_->camera;
        view.time = match_->timeLimit > 0 ? (match_->timer + 59) / 60 : -1;
        for (int i = 0; i < match_->players(); ++i) {
            const Fighter& f = match_->fighter(i);
            view.players.push_back({f.x, f.y, f.life, static_cast<int>(f.character.constant("data.life")), f.stateNo,
                                    f.power, f.powerMax(), f.character.name});
        }
        scripts = {stageScript_.get(), hudScript_.get()};
    } else {
        scripts = {menuScript_.get()};
    }
    for (SceneScript* script : scripts) {
        if (!script) continue;
        const SceneOutput& output = script->draw(view);
        for (const auto& change : output.layers) scene_.layers.insert(change);
        scene_.texts.insert(scene_.texts.end(), output.texts.begin(), output.texts.end());
        scene_.boxes.insert(scene_.boxes.end(), output.boxes.begin(), output.boxes.end());
        for (SceneSprite sprite : output.sprites) {
            sprite.stage = sprite.file == "stage" || (sprite.file != "fight" && script == stageScript_.get());
            scene_.sprites.push_back(sprite);
        }
    }
#endif
}

std::vector<Layer> Game::dressed(const std::vector<Layer>& layers) const { return changedLayers(layers, scene_); }

void Game::overlay(Video& video, const Screenpack& pack, const SceneOutput& scene) {
    for (const SceneBox& b : scene.boxes)
        video.fill(b.x, b.y, b.w, b.h,
                   {static_cast<Uint8>(b.color[0]), static_cast<Uint8>(b.color[1]), static_cast<Uint8>(b.color[2]),
                    static_cast<Uint8>(b.color[3])});
    video.models(scene.models);
    for (const SceneSprite& s : scene.sprites) {
        if (s.stage && !stage_) continue;
        const SpriteFile& file = s.sprites ? *s.sprites : s.stage ? stage_->sprites : pack.sprites;
        if (const Sprite* found = file.find(s.group, s.number)) video.sprite(*found, s.x, s.y, s.flip);
    }
    for (const SceneText& t : scene.texts) {
        auto font = pack.fonts.find(t.font);
        video.text(
            font == pack.fonts.end() ? nullptr : &font->second, t.text, t.x, t.y, t.align, 0,
            {static_cast<Uint8>(t.color[0]), static_cast<Uint8>(t.color[1]), static_cast<Uint8>(t.color[2]), 255});
    }
}

}
