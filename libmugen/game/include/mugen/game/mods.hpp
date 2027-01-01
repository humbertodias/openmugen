// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <functional>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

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
    // The events, in every mod that defines them; each gives the particle bursts the mods asked for.
    std::vector<Burst> matchStart();                 // on_match_start(): a fight begins
    std::vector<Burst> tick(int tick);               // on_tick(tick): each tick of the fight, from 0
    std::vector<Burst> hit(const Hit& hit);          // on_hit(hit)
    std::vector<Burst> roundEnd(int winner);         // on_round_end(winner): 1 or 2, 0 for a draw
    // on_draw(), each frame of a fight: what the mods draw with text{}, box{} and sprite{}, over the fight and its
    // lifebars, in the screen's coordinates. A sprite is from the mod's own sprites.sff unless file says "fight" (the
    // lifebars') or "stage"; one from a mod without sprites.sff is left out. Bursts asked for here are in bursts().
    const SceneOutput& draw();
    const std::vector<Burst>& bursts() const { return bursts_; }
    std::vector<std::string> names() const;
    const std::set<std::string>& errors() const { return errors_; }

private:
    struct Mod {
        std::string name;
        lua_State* lua;
        std::shared_ptr<SpriteFile> sprites;  // its sprites.sff, if it has one
    };

    void report(const std::string& error);
    // Calls name in each mod that defines it, with the arguments push leaves on the stack (their count).
    std::vector<Burst> call(const char* name, const std::function<int(lua_State*)>& push,
                            const std::function<void(Mod&)>& after = {});

    std::pair<const Match*, int> fightView_{nullptr, 0};  // what fight() reads: the match and its round

    std::vector<Mod> mods_;
    std::vector<Burst> bursts_;
    SceneOutput drawing_;
    std::set<std::string> errors_;
};

}
