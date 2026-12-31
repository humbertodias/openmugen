// SPDX-License-Identifier: MIT

#pragma once

#include <lua.hpp>

namespace om {

constexpr int luaInstructionLimit = 1000000;

inline void stopRunawayLua(lua_State* L, lua_Debug*) { luaL_error(L, "the script ran too long"); }

inline void limitLua(lua_State* L) { lua_sethook(L, stopRunawayLua, LUA_MASKCOUNT, luaInstructionLimit); }

inline lua_State* newLuaSandbox() {
    lua_State* L = luaL_newstate();
    if (!L) return nullptr;
    const luaL_Reg libraries[] = {{LUA_GNAME, luaopen_base},
                                  {LUA_MATHLIBNAME, luaopen_math},
                                  {LUA_STRLIBNAME, luaopen_string},
                                  {LUA_TABLIBNAME, luaopen_table}};
    for (const luaL_Reg& library : libraries) {
        luaL_requiref(L, library.name, library.func, 1);
        lua_pop(L, 1);
    }
    for (const char* gone : {"dofile", "loadfile", "load"}) {
        lua_pushnil(L);
        lua_setglobal(L, gone);
    }
    limitLua(L);
    return L;
}

}
