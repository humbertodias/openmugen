// SPDX-License-Identifier: MIT

#include <mugen/game/mods.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <lua.hpp>

#include <mugen/formats/text.hpp>
#include "lua_sandbox.hpp"

namespace om {

namespace {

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

void setNumber(lua_State* L, const char* key, double value) {
    lua_pushnumber(L, value);
    lua_setfield(L, -2, key);
}

void setInteger(lua_State* L, const char* key, lua_Integer value) {
    lua_pushinteger(L, value);
    lua_setfield(L, -2, key);
}

// fight(): the round, the time left and each player, read when called; nil outside a fight.
int fight(lua_State* L) {
    const auto* f = static_cast<const std::pair<const Match*, int>*>(lua_touserdata(L, lua_upvalueindex(1)));
    if (!f || !f->first) {
        lua_pushnil(L);
        return 1;
    }
    const Match& match = *f->first;
    lua_createtable(L, 0, 4);
    setInteger(L, "round", f->second);
    // In ticks, 60 a second; -1 without a time limit.
    setInteger(L, "timer", match.timeLimit > 0 ? match.timer : -1);
    setInteger(L, "winner", match.winner < 0 ? -1 : match.winner == 2 ? 0 : match.winner + 1);
    lua_createtable(L, match.players(), 0);
    for (int i = 0; i < match.players(); ++i) {
        const Fighter& p = match.fighter(i);
        lua_createtable(L, 0, 9);
        lua_pushstring(L, p.character.name.c_str());
        lua_setfield(L, -2, "name");
        setInteger(L, "side", p.side + 1);
        setInteger(L, "life", p.life);
        setInteger(L, "lifemax", static_cast<lua_Integer>(p.character.constant("data.life")));
        setInteger(L, "power", p.power);
        setNumber(L, "x", p.x);
        setNumber(L, "y", p.y);
        setInteger(L, "state", p.stateNo);
        setInteger(L, "facing", p.facing);
        lua_rawseti(L, -2, i + 1);
    }
    lua_setfield(L, -2, "players");
    return 1;
}

std::string message(lua_State* L) { return lua_tostring(L, -1) ? lua_tostring(L, -1) : "error"; }

}

void Mods::report(const std::string& error) {
    if (errors_.insert(error).second) std::fprintf(stderr, "mod: %s\n", error.c_str());
}

void Mods::clear() {
    sounds_.clear();
    cinematic_.clear();
    music_.reset();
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
        lua_State* L = newLuaSandbox();
        if (!L) continue;
        lua_pushlightuserdata(L, &bursts_);
        lua_pushcclosure(L, particles, 1);
        lua_setglobal(L, "particles");
        lua_pushlightuserdata(L, &fightView_);
        lua_pushcclosure(L, om::fight, 1);
        lua_setglobal(L, "fight");
        addDrawing(L, &drawing_);
        // sound{} and music{}: this object and the mod's place in mods_ (it isn't there yet: pushed below).
        for (auto [global, function] :
             {std::pair{"sound", &Mods::luaSound}, std::pair{"music", &Mods::luaMusic},
              std::pair{"cinematic", &Mods::luaCinematic}, std::pair{"draw_model", &Mods::luaDrawModel}}) {
            lua_pushlightuserdata(L, this);
            lua_pushinteger(L, static_cast<lua_Integer>(mods_.size()));
            lua_pushcclosure(L, function, 2);
            lua_setglobal(L, global);
        }
        std::shared_ptr<SoundFile> sounds;
        if (std::filesystem::is_regular_file(path / "sounds.snd")) {
            try {
                sounds = std::make_shared<SoundFile>();
                sounds->load(path / "sounds.snd");
            } catch (const std::exception& e) {
                report(name + "/sounds.snd: " + e.what());
                sounds.reset();
            }
        }
        std::shared_ptr<SpriteFile> sprites;
        if (std::filesystem::is_regular_file(path / "sprites.sff")) {
            try {
                sprites = std::make_shared<SpriteFile>();
                sprites->load(path / "sprites.sff");
            } catch (const std::exception& e) {
                report(name + "/sprites.sff: " + e.what());
                sprites.reset();
            }
        }
        std::string source = readFile(path / "mod.lua");
        std::string chunk = "@" + name + "/mod.lua";
        if (luaL_loadbufferx(L, source.data(), source.size(), chunk.c_str(), "t") != LUA_OK ||
            lua_pcall(L, 0, 0, 0) != LUA_OK) {
            report(message(L));
            lua_close(L);
            continue;
        }
        mods_.push_back({name, L, sprites, sounds, path, {}});
    }
}

void Mods::setFight(const Match* match, int round) {
    fightView_ = {match, round};
    if (!match) music_.reset();
}

Mods& Mods::self(lua_State* L) { return *static_cast<Mods*>(lua_touserdata(L, lua_upvalueindex(1))); }

Mods::Mod& Mods::owner(lua_State* L) {
    return self(L).mods_.at(static_cast<size_t>(lua_tointeger(L, lua_upvalueindex(2))));
}

// sound{group, number, volume, pan, channel, file}: from the mod's sounds.snd, or the lifebars' with file = "fight".
int Mods::luaSound(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    Mods& mods = self(L);
    const Mod& mod = owner(L);
    if (mods.sounds_.size() >= 32) return 0;
    lua_getfield(L, 1, "file");
    const char* file = lua_tostring(L, -1);
    const bool fight = file && lower(file) == "fight";  // no C++ object left while Lua may raise an error
    lua_pop(L, 1);
    const SoundFile* from = fight ? mods.fightSounds_ : mod.sounds.get();
    if (!from) return 0;
    Sound s{from, static_cast<int>(number(L, "group", 0, -1000000, 1000000)),
            static_cast<int>(number(L, "number", 0, -1000000, 1000000))};
    s.player = &mod;  // its channels are the mod's own
    s.channel = static_cast<int>(number(L, "channel", -1, -1, 64));
    s.volume = number(L, "volume", 1, 0, 2);
    s.pan = number(L, "pan", 0, -1, 1);
    mods.sounds_.push_back(s);
    return 0;
}

// music{file, loop, volume}: a file in the mod's folder instead of the stage's music; music{} gives that back.
int Mods::luaMusic(lua_State* L) {
    Mods& mods = self(L);
    const Mod& mod = owner(L);
    // Every field read first: reading one can raise a Lua error, which must not jump over C++ objects.
    const char* file = nullptr;  // stays on the stack while it is used
    bool loop = true;
    double volume = 1;
    if (lua_istable(L, 1)) {
        lua_getfield(L, 1, "file");
        file = lua_tostring(L, -1);
        lua_getfield(L, 1, "loop");
        if (lua_isboolean(L, -1)) loop = lua_toboolean(L, -1);
        lua_pop(L, 1);
        volume = number(L, "volume", 1, 0, 2);
    }
    if (!file || !*file) {
        mods.music_.reset();
        return 0;
    }
    char error[512] = "";
    {
        std::filesystem::path found = modFile(mod, file, "music", error, sizeof error);
        if (!*error) {
            MusicCue cue;
            cue.file = found;
            cue.loop = loop;
            cue.volume = volume;
            mods.music_ = cue;
        }
    }
    if (*error) return luaL_error(L, "%s", error);
    return 0;
}

std::filesystem::path Mods::modFile(const Mod& mod, const char* file, const char* what, char* error, size_t size) {
    // Only a file of the mod's own folder: no absolute path, and nothing above it.
    const std::filesystem::path given = std::filesystem::path(file).lexically_normal();
    if (given.is_absolute() || given.has_root_name() || given.empty() || *given.begin() == "..") {
        std::snprintf(error, size, "%s: %s is not in the mod's folder", what, file);
        return {};
    }
    std::filesystem::path found = findMusic(given.generic_string(), {mod.folder});  // any file, as music is
    if (found.empty()) std::snprintf(error, size, "%s: %s not found in the mod's folder", what, file);
    return found;
}

// cinematic{file}: a storyboard DEF of the mod's folder, played by the game with the fight paused.
int Mods::luaCinematic(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    Mods& mods = self(L);
    const Mod& mod = owner(L);
    lua_getfield(L, 1, "file");
    const char* file = lua_tostring(L, -1);  // stays on the stack while it is used
    char error[512] = "";
    {
        std::filesystem::path found = modFile(mod, file ? file : "", "cinematic", error, sizeof error);
        if (!*error) mods.cinematic_ = found;
    }
    if (*error) return luaL_error(L, "%s", error);
    return 0;
}

// draw_model{file, x, y, scale, yaw, pitch, roll}: a glTF model of the mod's folder, for the GPU renderer to draw. At
// most modelLimit in a frame, all mods together.
int Mods::luaDrawModel(lua_State* L) {
    luaL_checktype(L, 1, LUA_TTABLE);
    Mods& mods = self(L);
    Mod& mod = owner(L);
    if (mods.drawing_.models.size() >= modelLimit) return 0;
    double values[6] = {0, 0, 1, 0, 0, 0};
    const char* names[6] = {"x", "y", "scale", "yaw", "pitch", "roll"};
    for (int i = 0; i < 6; ++i) {
        lua_getfield(L, 1, names[i]);
        if (lua_isnumber(L, -1)) values[i] = lua_tonumber(L, -1);
        lua_pop(L, 1);
    }
    lua_getfield(L, 1, "file");
    const char* file = lua_tostring(L, -1);  // stays on the stack while it is used
    char error[512] = "";
    {
        // Found once, as it is asked for each frame.
        const std::string given = file ? file : "";
        auto known = mod.models.find(given);
        std::filesystem::path found =
            known != mod.models.end() ? known->second : modFile(mod, given.c_str(), "draw_model", error, sizeof error);
        if (!*error) {
            mod.models[given] = found;
            SceneModel model;
            model.file = found.string();
            model.x = values[0];
            model.y = values[1];
            model.scale = values[2];
            model.yaw = values[3];
            model.pitch = values[4];
            model.roll = values[5];
            mods.drawing_.models.push_back(std::move(model));
        }
    }
    if (*error) return luaL_error(L, "%s", error);
    return 0;
}

std::filesystem::path Mods::takeCinematic() {
    std::filesystem::path out;
    out.swap(cinematic_);
    return out;
}

std::vector<Sound> Mods::takeSounds() {
    std::vector<Sound> out;
    out.swap(sounds_);
    return out;
}

std::vector<Burst> Mods::call(const char* name, const std::function<int(lua_State*)>& push,
                              const std::function<void(Mod&)>& after) {
    bursts_.clear();
    for (Mod& mod : mods_) {
        lua_State* L = mod.lua;
        limitLua(L);
        if (lua_getglobal(L, name) != LUA_TFUNCTION) {
            lua_pop(L, 1);
            continue;
        }
        if (lua_pcall(L, push(L), 0, 0) != LUA_OK) {
            report(message(L));
            lua_pop(L, 1);
        }
        if (after) after(mod);
    }
    return bursts_;
}

const SceneOutput& Mods::draw() {
    drawing_ = {};
    const std::filesystem::path asked = cinematic_;  // a cinematic{} from on_draw is left out
    size_t seen = 0;
    call(
        "on_draw", [](lua_State*) { return 0; },
        [&](Mod& mod) {
            // The sprites this mod asked for: its own SFF's, unless named from the fight's or the stage's.
            auto& sprites = drawing_.sprites;
            for (size_t i = seen; i < sprites.size();) {
                SceneSprite& s = sprites[i];
                if (s.file == "fight" || s.file == "stage") {
                    s.stage = s.file == "stage";
                    ++i;
                } else if (mod.sprites) {
                    s.sprites = mod.sprites.get();
                    ++i;
                } else {
                    sprites.erase(sprites.begin() + static_cast<std::ptrdiff_t>(i));
                }
            }
            seen = sprites.size();
        });
    cinematic_ = asked;
    return drawing_;
}

std::vector<Burst> Mods::matchStart() {
    return call("on_match_start", [](lua_State*) { return 0; });
}

std::vector<Burst> Mods::tick(int tick) {
    return call("on_tick", [tick](lua_State* L) {
        lua_pushinteger(L, tick);
        return 1;
    });
}

std::vector<Burst> Mods::roundEnd(int winner) {
    return call("on_round_end", [winner](lua_State* L) {
        lua_pushinteger(L, winner);
        return 1;
    });
}

std::vector<Burst> Mods::hit(const Hit& hit) {
    return call("on_hit", [&hit](lua_State* L) {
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
        return 1;
    });
}

std::vector<std::string> Mods::names() const {
    std::vector<std::string> out;
    for (const Mod& mod : mods_) out.push_back(mod.name);
    return out;
}

}
