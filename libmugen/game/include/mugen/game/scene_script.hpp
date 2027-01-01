// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <filesystem>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include <mugen/game/stage.hpp>

struct lua_State;

namespace om {

struct LayerChange {
    std::optional<double> x;
    std::optional<double> y;
    std::optional<int> alpha;
    std::optional<int> anim;
    bool visible = true;
};

struct SceneText {
    std::string text;
    int x = 0;
    int y = 0;
    int align = 0;
    int font = 0;
    std::array<int, 3> color{255, 255, 255};
};

struct SceneBox {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
    std::array<int, 4> color{255, 255, 255, 255};
};

struct SceneSprite {
    int group = 0;
    int number = 0;
    int x = 0;
    int y = 0;
    bool flip = false;
    bool stage = false;
    std::string file;                   // as given: "fight" (the lifebars'), "stage", or "" (the script's own)
    const SpriteFile* sprites = nullptr;  // where to find it, when its drawer says: a mod's own SFF
};

// A 3D model a mod draws with draw_model{}: a glTF file (.gltf or .glb), its origin at x, y of the screen, scale
// pixels to its unit, turned by yaw (around its up axis), pitch and roll, in degrees. Only the GPU renderer draws it.
struct SceneModel {
    std::string file;  // the file found
    double x = 0;
    double y = 0;
    double scale = 1;
    double yaw = 0;
    double pitch = 0;
    double roll = 0;
};

struct SceneOutput {
    std::map<std::string, LayerChange> layers;
    std::vector<SceneText> texts;
    std::vector<SceneBox> boxes;
    std::vector<SceneSprite> sprites;
    std::vector<SceneModel> models;
};

struct ScenePlayer {
    double x = 0;
    double y = 0;
    int life = 0;
    int lifeMax = 0;
    int state = 0;
    int power = 0;
    int powerMax = 0;
    std::string name;
};

struct SceneView {
    std::string screen;
    int tick = 0;
    int width = 320;
    int height = 240;
    double camera = 0;
    int time = -1;
    std::vector<ScenePlayer> players;
};

std::vector<Layer> changedLayers(std::vector<Layer> layers, const SceneOutput& output);

// text{}, box{} and sprite{} as globals of L, each adding to output (at most 256 of each).
void addDrawing(lua_State* L, SceneOutput* output);

class SceneScript {
public:
    explicit SceneScript(const std::filesystem::path& path);
    ~SceneScript();
    SceneScript(const SceneScript&) = delete;
    SceneScript& operator=(const SceneScript&) = delete;

    const SceneOutput& draw(const SceneView& view);
    const std::set<std::string>& errors() const { return errors_; }

private:
    void report(const std::string& error);

    lua_State* lua_ = nullptr;
    SceneOutput output_;
    std::set<std::string> errors_;
};

}
