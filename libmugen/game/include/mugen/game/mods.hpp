// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <vector>

#include <mugen/game/match.hpp>
#include <mugen/game/particles.hpp>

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
    std::vector<Burst> hit(const Hit& hit);
    std::vector<std::string> names() const;
    const std::set<std::string>& errors() const { return errors_; }

private:
    struct Mod {
        std::string name;
        lua_State* lua;
    };

    void report(const std::string& error);

    std::vector<Mod> mods_;
    std::vector<Burst> bursts_;
    std::set<std::string> errors_;
};

}
