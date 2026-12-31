// SPDX-License-Identifier: MIT

#include <mugen/game/mods.hpp>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <lua.hpp>

#include <mugen/formats/text.hpp>

namespace om {

namespace {

constexpr int instructionLimit = 1000000;

void stopRunaway(lua_State* L, lua_Debug*) { luaL_error(L, "the mod ran too long"); }

double number(lua_State* L, const char* key, double fallback, double low, double high) {
    lua_getfield(L, 1, key);
    double value = lua_isnumber(L, -1) ? lua_tonumber(L, -1) : fallback;
    lua_pop(L, 1);
    return std::isfinite(value) ? std::clamp(value, low, high) : fallback;
}

int particles(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    auto& bursts = *static_cast<std::vector<Burst>*>(lua_touserdata(L, lua_upvalueindex(1)));
    if (bursts.size() >= 64) return 0;
    Burst b;
    b.x = number(L, "x", 0, -100000, 100000);
    b.y = number(L, "y", 0, -100000, 100000);
    b.count = static_cast<int>(number(L, "count", b.count, 0, 200));
    b.speed = number(L, "speed", b.speed, 0, 50);
    b.gravity = number(L, "gravity", b.gravity, -5, 5);
    b.size = number(L, "size", b.size, 0.5, 40);
    b.life = static_cast<int>(number(L, "life", b.life, 1, 600));
    b.red = static_cast<int>(number(L, "red", b.red, 0, 255));
    b.green = static_cast<int>(number(L, "green", b.green, 0, 255));
    b.blue = static_cast<int>(number(L, "blue", b.blue, 0, 255));
    bursts.push_back(b);
    return 0;
}

std::string message(lua_State* L) { return lua_tostring(L, -1) ? lua_tostring(L, -1) : "error"; }

}

void Mods::report(const std::string& error) {
    if (errors_.insert(error).second) std::fprintf(stderr, "mod: %s\n", error.c_str());
}

void Mods::clear() {
    for (Mod& mod : mods_) lua_close(mod.lua);
    mods_.clear();
    errors_.clear();
}

void Mods::load(const std::filesystem::path& folder, const std::set<std::string>& skip) {
    clear();
    std::error_code ignored;
    std::vector<std::filesystem::path> found;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ignored))
        if (std::filesystem::is_regular_file(entry.path() / "mod.lua")) found.push_back(entry.path());
    std::sort(found.begin(), found.end());
    for (const std::filesystem::path& path : found) {
        std::string name = path.filename().string();
        if (skip.count(name)) continue;
        lua_State* L = luaL_newstate();
        if (!L) continue;
        const luaL_Reg libraries[] = {{LUA_GNAME, luaopen_base},
                                      {LUA_MATHLIBNAME, luaopen_math},
                                      {LUA_STRLIBNAME, luaopen_string},
                                      {LUA_TABLIBNAME, luaopen_table}};
        for (const luaL_Reg& library : libraries) {
            luaL_requiref(L, library.name, library.func, 1);
            lua_pop(L, 1);
        }
        for (const char* gone : {"dofile", "loadfile", "load"}) {
            lua_pushnil(L);
            lua_setglobal(L, gone);
        }
        lua_pushlightuserdata(L, &bursts_);
        lua_pushcclosure(L, particles, 1);
        lua_setglobal(L, "particles");
        lua_sethook(L, stopRunaway, LUA_MASKCOUNT, instructionLimit);
        std::string source = readFile(path / "mod.lua");
        std::string chunk = "@" + name + "/mod.lua";
        if (luaL_loadbufferx(L, source.data(), source.size(), chunk.c_str(), "t") != LUA_OK ||
            lua_pcall(L, 0, 0, 0) != LUA_OK) {
            report(message(L));
            lua_close(L);
            continue;
        }
        mods_.push_back({name, L});
    }
}

std::vector<Burst> Mods::hit(const Hit& hit) {
    bursts_.clear();
    for (Mod& mod : mods_) {
        lua_State* L = mod.lua;
        lua_sethook(L, stopRunaway, LUA_MASKCOUNT, instructionLimit);
        if (lua_getglobal(L, "on_hit") != LUA_TFUNCTION) {
            lua_pop(L, 1);
            continue;
        }
        lua_createtable(L, 0, 5);
        const std::pair<const char*, double> fields[] = {{"x", hit.x}, {"y", hit.y}};
        for (const auto& [key, value] : fields) {
            lua_pushnumber(L, value);
            lua_setfield(L, -2, key);
        }
        lua_pushinteger(L, hit.damage);
        lua_setfield(L, -2, "damage");
        lua_pushinteger(L, hit.player);
        lua_setfield(L, -2, "player");
        lua_pushboolean(L, hit.guarded);
        lua_setfield(L, -2, "guarded");
        if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
            report(message(L));
            lua_pop(L, 1);
        }
    }
    return bursts_;
}

std::vector<std::string> Mods::names() const {
    std::vector<std::string> out;
    for (const Mod& mod : mods_) out.push_back(mod.name);
    return out;
}

}
