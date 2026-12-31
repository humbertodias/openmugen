// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <string>

struct lua_State;

namespace om {

class Fighter;

// A character's states written in Lua (see docs/lua.md). One per character, shared by the fighters using it.
class LuaScript {
public:
    // Runs the file. Throws std::runtime_error if it cannot be read or run.
    explicit LuaScript(const std::filesystem::path& path);
    ~LuaScript();
    LuaScript(const LuaScript&) = delete;
    LuaScript& operator=(const LuaScript&) = delete;

    // The states it has a function for, each with its statedef_N table as CNS text (empty without one).
    const std::map<int, std::map<std::string, std::string>>& states() const { return states_; }
    // Calls the state's function for fighter. Returns the Lua error, or an empty string.
    std::string run(int state, Fighter& fighter);

private:
    lua_State* lua_ = nullptr;
    std::map<int, std::map<std::string, std::string>> states_;
};

}
