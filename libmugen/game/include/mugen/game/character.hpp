// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <mugen/formats/formats.hpp>
#include <mugen/game/command.hpp>
#include <mugen/game/controllers.hpp>
#include <mugen/game/expr.hpp>

namespace om {

struct Param {
    std::string raw;
    std::vector<ExprPtr> values;
};

struct Controller {
    std::string name;  // the type as written, in lower case
    ControllerType type = ControllerType::Unknown;
    std::vector<ExprPtr> all;
    std::map<int, std::vector<ExprPtr>> groups;
    std::map<std::string, Param> params;
    int persistent = 1;
    bool ignoreHitPause = false;
};

struct StateDef {
    int number = 0;
    std::map<std::string, Param> params;
    std::vector<Controller> controllers;
};

class LuaScript;

// A CMD file's [Command] sections, in order: each with its own time and buffer.time, or those of the [Defaults]
// before it (15 and 1 without one; a [Defaults] without a key sets it back to those).
std::vector<Command> loadCommands(const std::filesystem::path& cmd);

// The constants load gives a character whose files don't set them, as "section.name" and the value as written.
const std::vector<std::pair<std::string, std::string>>& engineConstants();

// A controller parameter as CNS text, compiled.
Param makeParam(const std::string& raw);

struct Character {
    std::string name;
    std::map<int, Animation> animations;
    std::map<int, StateDef> states;
    std::map<std::string, std::string> constants;
    std::vector<Command> commands;
    SpriteFile sprites;
    SoundFile sounds;
    std::set<std::string> problems;
    std::shared_ptr<LuaScript> script;  // the states in the Lua file named in [Files], if any
    bool hasAI = false;  // some trigger reads AILevel: the character plays as the CPU on its own
    // World pixels per character pixel: 320 over the width of [Info] localcoord, 0.5 for 640x480 characters.
    double unit = 1;
    bool fitHeight = false;  // set before load: a localcoord is fitted by its height, for wide screens
    bool useLua = true;      // set before load: false leaves the Lua file out
    std::filesystem::path intro;   // [Arcade] intro.storyboard, played before the first Arcade match
    std::filesystem::path ending;  // [Arcade] ending.storyboard, played after the last one is won

    void load(const std::filesystem::path& def, const std::vector<std::filesystem::path>& data, int palette);
    double constant(const std::string& key, double fallback = 0) const;
    // Adds one CNS, ST or CMD file's states and constants, as load does for each of its files in turn: a statedef
    // already read from an earlier file is kept, unless its number is negative. Tools and tests read one file with it.
    void loadStates(const std::filesystem::path& path);
};

}
