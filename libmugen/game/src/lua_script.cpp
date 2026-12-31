// SPDX-License-Identifier: MIT

#include <mugen/game/lua_script.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <lua.hpp>
#include <regex>
#include <stdexcept>
#include <vector>

#include <mugen/formats/text.hpp>
#include <mugen/game/character.hpp>
#include <mugen/game/fighter.hpp>

namespace om {

namespace {

// Enough for any state; stops a script that never returns.
constexpr int instructionLimit = 1000000;

void stopRunaway(lua_State* L, lua_Debug*) { luaL_error(L, "the script ran too long"); }

const char* sourcyRuntime = R"lua(
function BaseClass() return {} end
FightActor = { reloadScripts = function(class) om_class = class end }
debug = { getinfo = function() return { source = "" } end }
om_probe = { setStateParams = function(_, params) error(params, 0) end }
Utils = {}
function Utils.inInterval(value, open, low, high, close)
    local above = value > low or (open == "[" and value == low)
    return above and (value < high or (close == "]" and value == high))
end
function Utils.logXOR(a, b) return (a and a ~= 0 or false) ~= (b and b ~= 0 or false) end
)lua";

template <int operation>
int booleanArithmetic(lua_State* L) {
    for (int i = 1; i <= 2; ++i) {
        if (!lua_isboolean(L, i)) continue;
        lua_pushinteger(L, lua_toboolean(L, i));
        lua_replace(L, i);
    }
    lua_settop(L, 2);
    lua_arith(L, operation);
    return 1;
}

void countBooleans(lua_State* L) {
    const std::pair<const char*, lua_CFunction> events[] = {{"__add", booleanArithmetic<LUA_OPADD>},
                                                            {"__sub", booleanArithmetic<LUA_OPSUB>},
                                                            {"__mul", booleanArithmetic<LUA_OPMUL>},
                                                            {"__div", booleanArithmetic<LUA_OPDIV>}};
    lua_pushboolean(L, 0);
    lua_createtable(L, 0, 4);
    for (const auto& [event, function] : events) {
        lua_pushcfunction(L, function);
        lua_setfield(L, -2, event);
    }
    lua_setmetatable(L, -2);
    lua_pop(L, 1);
}

std::string truthTests(std::string source) {
    static const std::regex equals(
        R"re((self:(?:command|alive|ctrl|hitFall|hitOver|hitShakeOver|inGuardDist|isHelper|matchOver|moveHit|moveContact|moveGuarded|selfAnimExist|canRecover|playerIdExist)\([^()]*\)\)?) == ([01])(?![0-9.]))re");
    static const std::regex bare(
        R"re(((?:\bif |\band |\bor |\bnot )\(*)((?:self:get\w+\([^()]*\):)?self(?::(?:time|animTime|numHelper|numExplod|numTarget)\([^()]*\)|\.(?:sys|f)?var\[\d+\]))(?=\)* (?:then|and|or)\b))re");
    std::string out;
    std::sregex_iterator match(source.begin(), source.end(), equals), end;
    size_t done = 0;
    for (; match != end; ++match) {
        out += source.substr(done, match->position() - done);
        out += ((*match)[2] == "0" ? "not " : "") + (*match)[1].str();
        done = match->position() + match->length();
    }
    out += source.substr(done);
    return std::regex_replace(out, bare, "$1($2 ~= 0)");
}

int requireModule(lua_State* L) {
    std::string name = luaL_checkstring(L, 1);
    if (name == "debug") return 0;
    lua_pushvalue(L, 1);
    if (lua_rawget(L, lua_upvalueindex(2)) != LUA_TNIL) return 1;
    lua_pop(L, 1);
    bool loaded = false;
    {
        const char* safe = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-";
        std::filesystem::path file =
            resolveFile(std::filesystem::path(lua_tostring(L, lua_upvalueindex(1))), name + ".lua");
        if (!name.empty() && name.find_first_not_of(safe) == name.npos && std::filesystem::is_regular_file(file)) {
            std::string source = truthTests(readFile(file));
            if (lower(source).find("ignorehitpause") != std::string::npos)
                *static_cast<bool*>(lua_touserdata(L, lua_upvalueindex(3))) = true;
            std::string chunk = "@" + name + ".lua";
            loaded = luaL_loadbufferx(L, source.data(), source.size(), chunk.c_str(), "t") == LUA_OK;
            if (!loaded) lua_error(L);
        }
    }
    if (!loaded) return luaL_error(L, "no module '%s' in the character's folder", lua_tostring(L, 1));
    lua_pushvalue(L, 1);
    lua_pushboolean(L, 1);
    lua_rawset(L, lua_upvalueindex(2));
    lua_call(L, 0, 1);
    if (lua_isnil(L, -1)) return 0;
    lua_pushvalue(L, 1);
    lua_pushvalue(L, -2);
    lua_rawset(L, lua_upvalueindex(2));
    return 1;
}

std::string functionName(const char* prefix, int state) {
    return prefix + (state < 0 ? "m" + std::to_string(-state) : std::to_string(state));
}

// A Lua value as CNS text: a list becomes "a,b".
std::string cnsText(lua_State* L, int index, int depth = 0) {
    index = lua_absindex(L, index);
    switch (lua_type(L, index)) {
        case LUA_TBOOLEAN: return lua_toboolean(L, index) ? "1" : "0";
        case LUA_TSTRING: return lua_tostring(L, index);
        case LUA_TNUMBER: {
            if (lua_isinteger(L, index)) return std::to_string(lua_tointeger(L, index));
            char buffer[32];
            std::snprintf(buffer, sizeof buffer, "%.14g", lua_tonumber(L, index));
            return buffer;
        }
        case LUA_TTABLE: {
            std::string out;
            lua_Integer count = static_cast<lua_Integer>(lua_rawlen(L, index));
            for (lua_Integer i = 1; i <= count && depth < 4; ++i) {
                lua_rawgeti(L, index, i);
                std::string next = cnsText(L, -1, depth + 1);
                lua_pop(L, 1);
                bool prefix =
                    (out == "S" || out == "F") && !next.empty() && std::isdigit(static_cast<unsigned char>(next[0]));
                out += (i > 1 && !prefix ? "," : "") + next;
            }
            return out;
        }
        default: return "";
    }
}

// The named fields of a table: ground_velocity is the CNS's ground.velocity.
std::map<std::string, std::string> fields(lua_State* L, int index) {
    std::map<std::string, std::string> out;
    index = lua_absindex(L, index);
    lua_pushnil(L);
    while (lua_next(L, index)) {
        if (lua_type(L, -2) == LUA_TSTRING) {
            std::string key = lower(lua_tostring(L, -2));
            std::replace(key.begin(), key.end(), '_', '.');
            out[key] = cnsText(L, -1);
        }
        lua_pop(L, 1);
    }
    return out;
}

void pushValue(lua_State* L, const std::string& name, const Value& value) {
    if (name == "teammode") {
        const char* modes[] = {"Single", "Simul", "Turns"};
        lua_pushstring(L, modes[std::clamp(value.toInt(), 0, 2)]);
    } else if (name == "statetype" || name == "movetype" || name == "p2statetype" || name == "p2movetype") {
        char letter = static_cast<char>(value.v);
        lua_pushlstring(L, &letter, 1);
    } else if (value.integer) {
        lua_pushinteger(L, static_cast<lua_Integer>(value.v));
    } else {
        lua_pushnumber(L, value.v);
    }
}

Fighter* targetOf(lua_State* L) {
    Fighter* self = *static_cast<Fighter**>(lua_getextraspace(L));
    if (lua_isnil(L, lua_upvalueindex(2))) return self;
    Value argument = Value::of(static_cast<int>(lua_tointeger(L, lua_upvalueindex(3))));
    const Value* given = lua_isnil(L, lua_upvalueindex(3)) ? nullptr : &argument;
    return dynamic_cast<Fighter*>(self->redirect(lua_tostring(L, lua_upvalueindex(2)), given));
}

int member(lua_State* L);

void pushSelf(lua_State* L) {
    int top = lua_gettop(L);
    lua_newtable(L);
    lua_newtable(L);
    lua_pushvalue(L, top - 1);
    lua_pushvalue(L, top);
    lua_pushcclosure(L, member, 2);
    lua_setfield(L, -2, "__index");
    lua_setmetatable(L, -2);
    lua_replace(L, top - 1);
    lua_settop(L, top - 1);
}

std::string callSite(lua_State* L) {
    lua_Debug where;
    if (!lua_getstack(L, 1, &where) || !lua_getinfo(L, "Sl", &where)) return "";
    return std::string(where.source) + ":" + std::to_string(where.currentline);
}

// self:name{...} is the controller of that name, self:name(...) the trigger. The name is the upvalue.
int call(lua_State* L) {
    std::string name = lower(lua_tostring(L, lua_upvalueindex(1)));
    Fighter* target = targetOf(L);
    if (name == "setstateparams") return 0;
    if (name == "canexecutecontroller") {
        lua_pushboolean(L, 1);
        return 1;
    }
    if (lua_istable(L, 2)) {
        Fighter* self = *static_cast<Fighter**>(lua_getextraspace(L));
        if (target) self->scriptController(*target, name, fields(L, 2), callSite(L));
        return 0;
    }
    for (const char* other : {"parent", "root", "target", "partner", "enemy", "enemynear", "helper", "playerid"}) {
        if (name != std::string("get") + other) continue;
        lua_Integer argument = lua_tointeger(L, 2);
        lua_pushstring(L, other);
        if (lua_gettop(L) > 2) lua_pushinteger(L, argument);
        else lua_pushnil(L);
        pushSelf(L);
        return 1;
    }
    if (!target) {
        lua_pushinteger(L, 0);
        return 1;
    }
    Fighter& fighter = *target;
    if (name == "animelem" && lua_gettop(L) == 2) {
        Value since = fighter.trigger("animelemtime", {Value::of(static_cast<int>(lua_tointeger(L, 2)))});
        lua_pushboolean(L, since.toInt() == 0);
        return 1;
    }
    if (name == "command") {
        const char* command = lua_tostring(L, 2);
        lua_pushboolean(L, command && fighter.command(command));
        return 1;
    }
    if ((name == "_const" || name == "const") && lua_type(L, 2) == LUA_TSTRING) {
        lua_pushnumber(L, fighter.constant(lower(lua_tostring(L, 2))).v);
        return 1;
    }
    if (name == "ifelse") {
        lua_settop(L, 4);
        bool yes = lua_isboolean(L, 2) ? lua_toboolean(L, 2) : lua_tonumber(L, 2) != 0;
        lua_pushvalue(L, yes ? 3 : 4);
        return 1;
    }
    if (name == "floor" || name == "ceil" || name == "abs") {
        double n = lua_isboolean(L, 2) ? lua_toboolean(L, 2) : lua_tonumber(L, 2);
        double result = name == "floor" ? std::floor(n) : name == "ceil" ? std::ceil(n) : std::fabs(n);
        if (name == "abs" && !lua_isinteger(L, 2)) lua_pushnumber(L, result);
        else lua_pushinteger(L, static_cast<lua_Integer>(result));
        return 1;
    }
    std::replace(name.begin(), name.end(), '_', '.');
    if (name == "gethitvar" && lua_type(L, 2) == LUA_TSTRING) name += "." + lower(lua_tostring(L, 2));
    std::vector<Value> args;
    for (int i = 2; i <= lua_gettop(L); ++i) args.push_back(Value::real(lua_tonumber(L, i)));
    bool vector = name == "pos" || name == "vel" || name == "p2dist" || name == "p2bodydist" || name == "parentdist" ||
                  name == "rootdist";
    if (vector && args.empty()) {
        lua_createtable(L, 0, 2);
        for (const char* axis : {"x", "y"}) {
            pushValue(L, name, fighter.trigger(name + "." + axis, args));
            lua_setfield(L, -2, axis);
        }
        return 1;
    }
    Value value = fighter.trigger(name, args);
    Fighter* self = *static_cast<Fighter**>(lua_getextraspace(L));
    bool predicate = false;
    for (const char* other :
         {"alive", "ctrl", "hitfall", "hitover", "hitshakeover", "inguarddist", "ishelper", "matchover", "movehit",
          "movecontact", "moveguarded", "selfanimexist", "canrecover", "playeridexist"})
        predicate = predicate || name == other;
    if (predicate && self->character.script->replacesCns()) lua_pushboolean(L, value.truth());
    else pushValue(L, name, value);
    return 1;
}

std::vector<Value> index(lua_State* L, int at) { return {Value::of(static_cast<int>(lua_tointeger(L, at)))}; }

int readVar(lua_State* L, int at) {
    Fighter* target = targetOf(L);
    std::string name = lua_tostring(L, lua_upvalueindex(1));
    pushValue(L, name, target ? target->trigger(name, index(L, at)) : Value::of(0));
    return 1;
}

int callVar(lua_State* L) { return readVar(L, 3); }

int getVar(lua_State* L) { return readVar(L, 2); }

int setVar(lua_State* L) {
    Fighter* target = targetOf(L);
    Fighter* self = *static_cast<Fighter**>(lua_getextraspace(L));
    if (!target) return 0;
    std::string key =
        std::string(lua_tostring(L, lua_upvalueindex(1))) + "(" + std::to_string(lua_tointeger(L, 2)) + ")";
    self->scriptController(*target, "varset", {{key, cnsText(L, 3)}}, callSite(L));
    return 0;
}

int member(lua_State* L) {
    lua_settop(L, 2);
    std::string name = lua_type(L, 2) == LUA_TSTRING ? lower(lua_tostring(L, 2)) : "";
    if (name == "data") {
        Fighter* target = targetOf(L);
        if (!target) return 0;
        luaL_getsubtable(L, LUA_REGISTRYINDEX, "om.data");
        if (lua_rawgetp(L, -1, target) == LUA_TTABLE) return 1;
        lua_pop(L, 1);
        lua_newtable(L);
        lua_pushvalue(L, -1);
        lua_rawsetp(L, -3, target);
        return 1;
    }
    if (name == "var" || name == "fvar" || name == "sysvar") {
        lua_newtable(L);
        lua_newtable(L);
        const std::pair<const char*, lua_CFunction> events[] = {
            {"__call", callVar}, {"__index", getVar}, {"__newindex", setVar}};
        for (const auto& [event, function] : events) {
            lua_pushstring(L, name.c_str());
            lua_pushvalue(L, lua_upvalueindex(1));
            lua_pushvalue(L, lua_upvalueindex(2));
            lua_pushcclosure(L, function, 3);
            lua_setfield(L, -2, event);
        }
        lua_setmetatable(L, -2);
        return 1;
    }
    lua_pushvalue(L, lua_upvalueindex(1));
    lua_pushvalue(L, lua_upvalueindex(2));
    lua_pushcclosure(L, call, 3);
    return 1;
}

}

LuaScript::LuaScript(const std::filesystem::path& path) {
    std::string source = readFile(path);
    lua_ = luaL_newstate();
    if (!lua_) throw std::runtime_error("cannot start Lua");
    // Characters are downloaded from anywhere: no files, processes or loading of more code.
    const luaL_Reg libraries[] = {{LUA_GNAME, luaopen_base},
                                  {LUA_MATHLIBNAME, luaopen_math},
                                  {LUA_STRLIBNAME, luaopen_string},
                                  {LUA_TABLIBNAME, luaopen_table}};
    for (const luaL_Reg& library : libraries) {
        luaL_requiref(lua_, library.name, library.func, 1);
        lua_pop(lua_, 1);
    }
    for (const char* name : {"dofile", "loadfile", "load", "require"}) {
        lua_pushnil(lua_);
        lua_setglobal(lua_, name);
    }
    // self: every member is made when asked for.
    lua_pushnil(lua_);
    lua_pushnil(lua_);
    pushSelf(lua_);
    lua_setfield(lua_, LUA_REGISTRYINDEX, "om.self");
    countBooleans(lua_);
    lua_pushstring(lua_, path.parent_path().string().c_str());
    lua_newtable(lua_);
    lua_pushlightuserdata(lua_, &hitPause_);
    lua_pushcclosure(lua_, requireModule, 3);
    lua_setglobal(lua_, "require");

    lua_sethook(lua_, stopRunaway, LUA_MASKCOUNT, instructionLimit);
    try {
        exec(sourcyRuntime, "sourcy");
        load(source, path.filename().string());
        lua_pushglobaltable(lua_);
        collect();
        if (lua_getglobal(lua_, "om_class") == LUA_TTABLE) {
            sourcy_ = true;
            loadClass(path.parent_path());
        }
        lua_pop(lua_, 1);
    } catch (...) {
        lua_close(lua_);
        throw;
    }
    for (auto& [state, def] : states_) {
        if (lua_getglobal(lua_, functionName("statedef_", state).c_str()) == LUA_TTABLE) def = fields(lua_, -1);
        lua_pop(lua_, 1);
        if (sourcy_ && def.empty()) def = stateParams(state);
    }
}

std::map<std::string, std::string> LuaScript::stateParams(int state) {
    lua_sethook(lua_, stopRunaway, LUA_MASKCOUNT, instructionLimit);
    lua_rawgeti(lua_, LUA_REGISTRYINDEX, functions_[state]);
    lua_getglobal(lua_, "om_probe");
    std::map<std::string, std::string> out;
    if (lua_pcall(lua_, 1, 0, 0) != LUA_OK) {
        if (lua_istable(lua_, -1)) out = fields(lua_, -1);
        lua_pop(lua_, 1);
    }
    if (auto type = out.extract("statetype")) {
        type.key() = "type";
        out.insert(std::move(type));
    }
    return out;
}

LuaScript::~LuaScript() { lua_close(lua_); }

void LuaScript::load(const std::string& source, const std::string& name) {
    hitPause_ = hitPause_ || lower(source).find("ignorehitpause") != std::string::npos;
    exec(truthTests(source), name);
}

void LuaScript::exec(const std::string& source, const std::string& name) {
    lua_sethook(lua_, stopRunaway, LUA_MASKCOUNT, instructionLimit);
    if (luaL_loadbufferx(lua_, source.data(), source.size(), ("@" + name).c_str(), "t") == LUA_OK &&
        lua_pcall(lua_, 0, 0, 0) == LUA_OK)
        return;
    throw std::runtime_error(lua_tostring(lua_, -1) ? lua_tostring(lua_, -1) : "error");
}

void LuaScript::collect() {
    lua_pushnil(lua_);
    while (lua_next(lua_, -2)) {
        if (lua_type(lua_, -2) == LUA_TSTRING && lua_isfunction(lua_, -1)) {
            std::string name = lua_tostring(lua_, -2);
            if (name.rfind("state_", 0) == 0) {
                std::string number = name.substr(6);
                bool negative = !number.empty() && number[0] == 'm';
                if (negative) number.erase(0, 1);
                if (!number.empty() && number.size() < 10 && number.find_first_not_of("0123456789") == number.npos) {
                    int state = (negative ? -1 : 1) * std::stoi(number);
                    states_[state] = {};
                    lua_pushvalue(lua_, -1);
                    functions_[state] = luaL_ref(lua_, LUA_REGISTRYINDEX);
                }
            }
        }
        lua_pop(lua_, 1);
    }
    lua_pop(lua_, 1);
}

void LuaScript::loadClass(const std::filesystem::path& folder) {
    std::vector<std::string> files;
    if (lua_getfield(lua_, -1, "m_scriptList") == LUA_TTABLE) {
        for (int i = 1; lua_rawgeti(lua_, -1, i) == LUA_TSTRING; ++i) {
            files.push_back(lua_tostring(lua_, -1));
            lua_pop(lua_, 1);
        }
        lua_pop(lua_, 1);
    }
    lua_pop(lua_, 1);
    for (const std::string& file : files) {
        if (std::filesystem::path(file).filename() != file || file == "..")
            throw std::runtime_error("script outside the character's folder: " + file);
        load(readFile(resolveFile(folder, file)), file);
    }
    lua_pushvalue(lua_, -1);
    collect();
}

std::vector<std::map<std::string, std::string>> LuaScript::commands() const {
    std::vector<std::map<std::string, std::string>> out;
    if (lua_getglobal(lua_, "commands") == LUA_TTABLE) {
        for (int i = 1; lua_rawgeti(lua_, -1, i) == LUA_TTABLE; ++i) {
            out.push_back(fields(lua_, -1));
            lua_pop(lua_, 1);
        }
        lua_pop(lua_, 1);
    }
    lua_pop(lua_, 1);
    return out;
}

void LuaScript::forget(const Fighter& fighter) {
    luaL_getsubtable(lua_, LUA_REGISTRYINDEX, "om.data");
    lua_pushnil(lua_);
    lua_rawsetp(lua_, -2, &fighter);
    lua_pop(lua_, 1);
}

std::string LuaScript::run(int state, Fighter& fighter) {
    auto function = functions_.find(state);
    if (function == functions_.end()) return "";
    *static_cast<Fighter**>(lua_getextraspace(lua_)) = &fighter;
    lua_sethook(lua_, stopRunaway, LUA_MASKCOUNT, instructionLimit);  // restarts the count
    lua_rawgeti(lua_, LUA_REGISTRYINDEX, function->second);
    lua_getfield(lua_, LUA_REGISTRYINDEX, "om.self");
    if (lua_pcall(lua_, 1, 0, 0) == LUA_OK) return "";
    std::string error = lua_tostring(lua_, -1) ? lua_tostring(lua_, -1) : "error";
    lua_pop(lua_, 1);
    return error;
}

}
