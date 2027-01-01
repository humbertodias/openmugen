// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <filesystem>
#include <set>
#include <string>

namespace om {

// The keys a player binds, in the order the key configuration screen lists them.
constexpr std::array<const char*, 11> keyActions = {"Up", "Down", "Left", "Right", "A",    "B",
                                                    "C",  "X",    "Y",    "Z",     "Start"};
using KeyNames = std::array<std::string, keyActions.size()>;  // SDL scancode names; empty: the default

constexpr int maxSelectColumns = 12;
constexpr int maxSelectRows = 6;

struct Settings {
    std::filesystem::path mugen;
    std::filesystem::path motif;
    std::filesystem::path engineData = "data";
    std::filesystem::path games = "data";
    std::filesystem::path config;  // openmugen.cfg, where the options are saved; empty: not saved
    std::filesystem::path inspect;  // --inspect: each fight's ticks are logged there, fighter by fighter; not saved
    int roundSeconds = 99;
    int rounds = 2;
    int difficulty = 4;
    int volume = 80;
    int musicVolume = 80;  // 0 to 100, on top of volume
    int selectColumns = 0;  // the select screen's grid; 0: the motif's own
    int selectRows = 0;
    bool hdMod = false;  // HD art at full resolution and 16:9 stages on a wide screen
    bool lua = false;    // characters run their Lua states, in builds with OM_LUA
    bool gpu = false;
    std::set<std::string> disabledMods;
    std::string language = "en";
    std::array<KeyNames, 2> keys;
};

// Reads the [Options] and [Keys] sections of a config file into settings.
void loadOptions(Settings& settings, const std::filesystem::path& config);
// Writes them back, keeping the rest of the file as it was.
void saveOptions(const Settings& settings, const std::filesystem::path& config);

}
