// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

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
    std::vector<std::map<std::string, std::string>> commands() const;
    bool runsInHitPause() const { return hitPause_; }
    bool replacesCns() const { return sourcy_; }
    void forget(const Fighter& fighter);
    // Calls the state's function for fighter. Returns the Lua error, or an empty string.
    std::string run(int state, Fighter& fighter);

private:
    void load(const std::string& source, const std::string& name);
    void exec(const std::string& source, const std::string& name);
    void collect();
    std::map<std::string, std::string> stateParams(int state);
    void loadClass(const std::filesystem::path& folder);

    lua_State* lua_ = nullptr;
    std::map<int, int> functions_;
    bool sourcy_ = false;
    bool hitPause_ = false;
    std::map<int, std::map<std::string, std::string>> states_;
};

}
