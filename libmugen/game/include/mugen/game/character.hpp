// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include <mugen/formats/diagnostic.hpp>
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
    std::filesystem::path file;  // where it is written, for inspection
    Place place;                 // its type entry, or its [State] header without one
};

struct StateDef {
    int number = 0;
    std::map<std::string, Param> params;
    std::vector<Controller> controllers;
};

class LuaScript;

// A CMD file's [Command] sections, in order: each with its own time and buffer.time, or those of the [Defaults]
// before it (15 and 1 without one; a [Defaults] without a key sets it back to those). A command whose keys the game
// can't read never fires: each adds a diagnostic to diagnostics, if given.
std::vector<Command> loadCommands(const std::filesystem::path& cmd, std::vector<Diagnostic>* diagnostics = nullptr);

// What Character::loadStates finds wrong in one CNS, ST or CMD file's text, where it is: controllers the game doesn't
// run or that have no type, expressions it can't read and triggers it doesn't know. For editors, as the text changes.
std::vector<Diagnostic> checkStates(const std::string& text, const std::filesystem::path& file);

// A constant the game reads: its key as a CNS writes it ("data.life"; a key with x and y values, such as
// velocity.walk.fwd, is read as key.x and key.y), the value the game takes when no file sets it (empty: none, so 0),
// and what the game does with it, as its code and its common1.cns use it.
struct ConstantUse {
    std::string key;
    std::string builtIn;
    std::string use;
};
// Every constant the engine or its common1.cns reads, in the sections' order: data, size, velocity, movement.
const std::vector<ConstantUse>& constantUses();
const ConstantUse* findConstantUse(const std::string& key);  // null for one the game doesn't read

// The constants load gives a character whose files don't set them, as "section.name" and the value as written: those
// of constantUses with a built-in value.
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
    std::set<std::string> problems;  // what the game doesn't run or read, once each ("controller madeup")
    // The problems load found in the character's files, one for each place, in the order found; with the commands
    // that never fire and the controllers without a type too.
    std::vector<Diagnostic> diagnostics;
    std::shared_ptr<LuaScript> script;  // the states in the Lua file named in [Files], if any
    bool hasAI = false;  // some trigger reads AILevel: the character plays as the CPU on its own
    // World pixels per character pixel: 320 over the width of [Info] localcoord, 0.5 for 640x480 characters.
    double unit = 1;
    bool fitHeight = false;  // set before load: a localcoord is fitted by its height, for wide screens
    bool useLua = true;      // set before load: false leaves the Lua file out
    std::filesystem::path intro;   // [Arcade] intro.storyboard, played before the first Arcade match
    std::filesystem::path ending;  // [Arcade] ending.storyboard, played after the last one is won

    void load(const std::filesystem::path& def, const std::vector<std::filesystem::path>& data, int palette);
    // The constant as the files set it, otherwise its built-in value (constantUses), otherwise 0. key.x and key.y
    // read the first and the second value of key.
    double constant(const std::string& key) const;
    double constant(const std::string& key, double fallback) const;  // fallback in place of the built-in value
    // Adds one CNS, ST or CMD file's states and constants, as load does for each of its files in turn: a statedef
    // already read from an earlier file is kept, unless its number is negative. Tools and tests read one file with it.
    void loadStates(const std::filesystem::path& path);
    // The same from the file's text; file names it in the diagnostics.
    void loadStatesText(const std::string& text, const std::filesystem::path& file);
};

}
