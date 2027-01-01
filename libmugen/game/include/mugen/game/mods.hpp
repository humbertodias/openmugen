// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <mugen/formats/music_cue.hpp>
#include <mugen/game/match.hpp>
#include <mugen/game/particles.hpp>
#include <mugen/game/scene_script.hpp>

struct lua_State;

namespace om {

class Mods {
public:
    Mods() = default;
    ~Mods() { clear(); }
    Mods(const Mods&) = delete;
    Mods& operator=(const Mods&) = delete;

    void load(const std::filesystem::path& folder, const std::set<std::string>& skip = {});
    void clear();
    // The fight the events see through fight(): the match and its round, from 1. Null: none (fight() gives nil).
    void setFight(const Match* match, int round);
    // The lifebars' sounds, for sound{file = "fight"}; null: none.
    void setFightSounds(const SoundFile* sounds) { fightSounds_ = sounds; }
    // The events, in every mod that defines them; each gives the particle bursts the mods asked for.
    std::vector<Burst> matchStart();                 // on_match_start(): a fight begins
    std::vector<Burst> tick(int tick);               // on_tick(tick): each tick of the fight, from 0
    std::vector<Burst> hit(const Hit& hit);          // on_hit(hit)
    std::vector<Burst> roundEnd(int winner);         // on_round_end(winner): 1 or 2, 0 for a draw
    // on_draw(), each frame of a fight: what the mods draw with text{}, box{}, sprite{} and draw_model{}, over the
    // fight and its lifebars, in the screen's coordinates. A sprite is from the mod's own sprites.sff unless file says
    // "fight" (the lifebars') or "stage"; one from a mod without sprites.sff is left out. A model is a glTF file of
    // the mod's folder. Bursts asked for here are in bursts().
    const SceneOutput& draw();
    const std::vector<Burst>& bursts() const { return bursts_; }
    // The sounds the events asked for with sound{}, since the last call: from a mod's own sounds.snd, or the
    // lifebars' with file = "fight".
    std::vector<Sound> takeSounds();
    // The music a mod asked for with music{file = ...}, instead of the stage's, until music{} gives it back or the
    // fight ends (setFight(nullptr)); nothing when none did.
    const std::optional<MusicCue>& music() const { return music_; }
    // The storyboard a mod asked for with cinematic{file = ...} since the last call, the last one asked if several: a
    // DEF of its folder, for the game to play with the fight paused. Empty when none was.
    std::filesystem::path takeCinematic();
    std::vector<std::string> names() const;
    const std::set<std::string>& errors() const { return errors_; }

private:
    struct Mod {
        std::string name;
        lua_State* lua;
        std::shared_ptr<SpriteFile> sprites;  // its sprites.sff, if it has one
        std::shared_ptr<SoundFile> sounds;  // its sounds.snd, if it has one
        std::filesystem::path folder;
        std::map<std::string, std::filesystem::path> models;  // draw_model{}'s files as given, and as found
    };

    static int luaSound(lua_State* L);
    static int luaMusic(lua_State* L);
    static int luaCinematic(lua_State* L);
    static int luaDrawModel(lua_State* L);
    static constexpr size_t modelLimit = 32;
    // file, of the mod's folder, as found there (its case loosely). When it is outside the folder or isn't there:
    // empty, and error (of size bytes) says so, naming what; the caller raises it once no C++ object is left.
    static std::filesystem::path modFile(const Mod& mod, const char* file, const char* what, char* error, size_t size);
    static Mods& self(lua_State* L);
    static Mod& owner(lua_State* L);

    void report(const std::string& error);
    // Calls name in each mod that defines it, with the arguments push leaves on the stack (their count).
    std::vector<Burst> call(const char* name, const std::function<int(lua_State*)>& push,
                            const std::function<void(Mod&)>& after = {});

    std::pair<const Match*, int> fightView_{nullptr, 0};  // what fight() reads: the match and its round

    std::vector<Mod> mods_;
    std::vector<Burst> bursts_;
    SceneOutput drawing_;
    std::vector<Sound> sounds_;
    std::optional<MusicCue> music_;
    std::filesystem::path cinematic_;
    const SoundFile* fightSounds_ = nullptr;
    std::set<std::string> errors_;
};

}
