// SPDX-License-Identifier: MIT

#include "settings.hpp"

#include <algorithm>
#include <fstream>
#include <sstream>

#include <mugen/formats/text.hpp>

namespace om {

namespace {

std::string keyName(int player, size_t action) {
    return "p" + std::to_string(player + 1) + "." + lower(keyActions[action]);
}

}

void loadOptions(Settings& settings, const std::filesystem::path& config) {
    if (!std::filesystem::exists(config)) return;
    for (const Section& s : parseIni(config)) {
        auto number = [&](const char* key, int& value, int low, int high) {
            std::string text = s.get(key);
            if (!text.empty()) value = std::clamp(std::atoi(text.c_str()), low, high);
        };
        if (s.title == "options") {
            number("difficulty", settings.difficulty, 1, 8);
            number("time", settings.roundSeconds, 0, 99);
            number("rounds", settings.rounds, 1, 5);
            number("volume", settings.volume, 0, 100);
            number("music", settings.musicVolume, 0, 100);
            number("columns", settings.selectColumns, 0, maxSelectColumns);
            number("rows", settings.selectRows, 0, maxSelectRows);
            int hd = settings.hdMod;
            number("hdmod", hd, 0, 1);
            settings.hdMod = hd != 0;
            int lua = settings.lua;
            number("lua", lua, 0, 1);
            settings.lua = lua != 0;
            int gpu = settings.gpu;
            number("gpu", gpu, 0, 1);
            settings.gpu = gpu != 0;
            if (s.get("language") == "es") settings.language = "es";
            for (const std::string& mod : splitList(s.get("disabledmods")))
                if (!mod.empty()) settings.disabledMods.insert(mod);
        } else if (s.title == "keys") {
            for (int player = 0; player < 2; ++player)
                for (size_t action = 0; action < keyActions.size(); ++action)
                    settings.keys[player][action] = unquote(s.get(keyName(player, action)));
        }
    }
}

void saveOptions(const Settings& settings, const std::filesystem::path& config) {
    // Everything but the old [Options] and [Keys] sections stays, comments included.
    std::string kept;
    if (std::filesystem::exists(config)) {
        std::istringstream in(readFile(config));
        std::string raw;
        bool skipping = false;
        while (std::getline(in, raw)) {
            if (!raw.empty() && raw.back() == '\r') raw.pop_back();  // a Windows file is written back with \n
            std::string line = trim(raw);
            if (!line.empty() && line.front() == '[') {
                std::string title = lower(trim(line.substr(1, line.find(']') - 1)));
                skipping = title == "options" || title == "keys";
            }
            if (!skipping) kept += raw + "\n";
        }
    }
    while (kept.size() > 1 && kept.ends_with("\n\n")) kept.pop_back();
    std::ostringstream out;
    out << kept << (kept.empty() ? "" : "\n") << "[Options]\n"
        << "difficulty = " << settings.difficulty << "\n"
        << "time = " << settings.roundSeconds << "\n"
        << "rounds = " << settings.rounds << "\n"
        << "volume = " << settings.volume << "\n"
        << "music = " << settings.musicVolume << "\n"
        << "columns = " << settings.selectColumns << "\n"
        << "rows = " << settings.selectRows << "\n"
        << "hdmod = " << settings.hdMod << "\n"
        << "lua = " << settings.lua << "\n"
        << "gpu = " << settings.gpu << "\n"
        << "language = " << settings.language << "\n";
    std::string disabled;
    for (const std::string& mod : settings.disabledMods) disabled += (disabled.empty() ? "" : ", ") + mod;
    if (!disabled.empty()) out << "disabledmods = " << disabled << "\n";
    bool anyKey = false;
    for (const KeyNames& names : settings.keys)
        for (const std::string& name : names) anyKey = anyKey || !name.empty();
    if (anyKey) {
        out << "\n[Keys]\n";
        for (int player = 0; player < 2; ++player)
            for (size_t action = 0; action < keyActions.size(); ++action)
                if (!settings.keys[player][action].empty())
                    out << keyName(player, action) << " = \"" << settings.keys[player][action] << "\"\n";
    }
    std::ofstream(config, std::ios::binary) << out.str();
}

}
