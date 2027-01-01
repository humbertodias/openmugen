// SPDX-License-Identifier: MIT

#include <mugen/game/scene_script.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <utility>

#include <mugen/formats/text.hpp>
#include "lua_sandbox.hpp"

namespace om {

namespace {

constexpr size_t drawLimit = 256;

double number(lua_State* L, int table, const char* key, double fallback) {
    lua_getfield(L, table, key);
    double value = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : fallback;
    lua_pop(L, 1);
    return std::isfinite(value) ? std::clamp(value, -100000.0, 100000.0) : fallback;
}

int whole(lua_State* L, int table, const char* key, int fallback) {
    return static_cast<int>(number(L, table, key, fallback));
}

int channel(lua_State* L, const char* key, int fallback) { return std::clamp(whole(L, 1, key, fallback), 0, 255); }

SceneOutput& outputOf(lua_State* L) { return *static_cast<SceneOutput*>(lua_touserdata(L, lua_upvalueindex(1))); }

int layer(lua_State* L) {
    std::string name = lower(luaL_checkstring(L, 1));
    luaL_checktype(L, 2, LUA_TTABLE);
    SceneOutput& output = outputOf(L);
    if (output.layers.size() >= drawLimit) return 0;
    LayerChange& change = output.layers[name];
    for (auto [key, field] : {std::pair{"x", &change.x}, std::pair{"y", &change.y}}) {
        lua_getfield(L, 2, key);
        bool given = lua_isnumber(L, -1);
        lua_pop(L, 1);
        if (given) *field = number(L, 2, key, 0);
    }
    for (auto [key, field] : {std::pair{"alpha", &change.alpha}, std::pair{"anim", &change.anim}}) {
        lua_getfield(L, 2, key);
        bool given = lua_isnumber(L, -1);
        lua_pop(L, 1);
        if (given) *field = whole(L, 2, key, 0);
    }
    if (change.alpha) change.alpha = std::clamp(*change.alpha, 0, 255);
    lua_getfield(L, 2, "visible");
    if (lua_isboolean(L, -1)) change.visible = lua_toboolean(L, -1);
    lua_pop(L, 1);
    return 0;
}

int text(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    SceneOutput& output = outputOf(L);
    if (output.texts.size() >= drawLimit) return 0;
    SceneText t;
    lua_getfield(L, 1, "text");
    if (const char* value = lua_tostring(L, -1)) t.text = std::string(value).substr(0, 200);
    lua_pop(L, 1);
    t.x = whole(L, 1, "x", 0);
    t.y = whole(L, 1, "y", 0);
    t.align = std::clamp(whole(L, 1, "align", 0), -1, 1);
    t.font = whole(L, 1, "font", 0);
    t.color = {channel(L, "r", 255), channel(L, "g", 255), channel(L, "b", 255)};
    output.texts.push_back(t);
    return 0;
}

int box(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    SceneOutput& output = outputOf(L);
    if (output.boxes.size() >= drawLimit) return 0;
    output.boxes.push_back({whole(L, 1, "x", 0),
                            whole(L, 1, "y", 0),
                            whole(L, 1, "w", 0),
                            whole(L, 1, "h", 0),
                            {channel(L, "r", 0), channel(L, "g", 0), channel(L, "b", 0), channel(L, "a", 255)}});
    return 0;
}

int sprite(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    SceneOutput& output = outputOf(L);
    if (output.sprites.size() >= drawLimit) return 0;
    lua_getfield(L, 1, "flip");
    bool flip = lua_toboolean(L, -1);
    lua_pop(L, 1);
    SceneSprite s;
    s.group = whole(L, 1, "group", 0);
    s.number = whole(L, 1, "number", 0);
    s.x = whole(L, 1, "x", 0);
    s.y = whole(L, 1, "y", 0);
    s.flip = flip;
    lua_getfield(L, 1, "file");
    if (const char* value = lua_tostring(L, -1)) s.file = lower(value);
    lua_pop(L, 1);
    output.sprites.push_back(s);
    return 0;
}

void field(lua_State* L, const char* key, double value) {
    lua_pushnumber(L, value);
    lua_setfield(L, -2, key);
}

void field(lua_State* L, const char* key, int value) {
    lua_pushinteger(L, value);
    lua_setfield(L, -2, key);
}

void push(lua_State* L, const SceneView& view) {
    lua_newtable(L);
    lua_pushstring(L, view.screen.c_str());
    lua_setfield(L, -2, "screen");
    field(L, "tick", view.tick);
    field(L, "width", view.width);
    field(L, "height", view.height);
    field(L, "camera", view.camera);
    field(L, "time", view.time);
    for (size_t i = 0; i < view.players.size(); ++i) {
        const ScenePlayer& p = view.players[i];
        lua_newtable(L);
        field(L, "x", p.x);
        field(L, "y", p.y);
        field(L, "life", p.life);
        field(L, "lifemax", p.lifeMax);
        field(L, "state", p.state);
        field(L, "power", p.power);
        field(L, "powermax", p.powerMax);
        lua_pushstring(L, p.name.c_str());
        lua_setfield(L, -2, "name");
        lua_setfield(L, -2, ("p" + std::to_string(i + 1)).c_str());
    }
}

}

void addDrawing(lua_State* L, SceneOutput* output) {
    // The pair's types written out: GCC 13.3 (Ubuntu 24.04's) can't deduce them from a function.
    using Global = std::pair<const char*, lua_CFunction>;
    for (auto [name, function] : {Global{"text", text}, Global{"box", box}, Global{"sprite", sprite}}) {
        lua_pushlightuserdata(L, output);
        lua_pushcclosure(L, function, 1);
        lua_setglobal(L, name);
    }
}

SceneScript::SceneScript(const std::filesystem::path& path) {
    std::string source = readFile(path);
    lua_ = newLuaSandbox();
    if (!lua_) throw std::runtime_error("cannot start Lua");
    lua_pushlightuserdata(lua_, &output_);
    lua_pushcclosure(lua_, layer, 1);
    lua_setglobal(lua_, "layer");
    addDrawing(lua_, &output_);
    std::string chunk = "@" + path.filename().string();
    if (luaL_loadbufferx(lua_, source.data(), source.size(), chunk.c_str(), "t") != LUA_OK ||
        lua_pcall(lua_, 0, 0, 0) != LUA_OK) {
        std::string error = lua_tostring(lua_, -1) ? lua_tostring(lua_, -1) : "error";
        lua_close(lua_);
        throw std::runtime_error(error);
    }
}

SceneScript::~SceneScript() { lua_close(lua_); }

void SceneScript::report(const std::string& error) {
    if (errors_.insert(error).second) std::fprintf(stderr, "script: %s\n", error.c_str());
}

const SceneOutput& SceneScript::draw(const SceneView& view) {
    output_ = {};
    limitLua(lua_);
    if (lua_getglobal(lua_, "draw") != LUA_TFUNCTION) {
        lua_pop(lua_, 1);
        return output_;
    }
    push(lua_, view);
    if (lua_pcall(lua_, 1, 0, 0) != LUA_OK) {
        report(lua_tostring(lua_, -1) ? lua_tostring(lua_, -1) : "error");
        lua_pop(lua_, 1);
    }
    return output_;
}

}
