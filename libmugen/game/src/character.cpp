// SPDX-License-Identifier: MIT

#include <mugen/game/character.hpp>

#include <iterator>

#include <mugen/game/controllers.hpp>
#include <mugen/game/triggers.hpp>
#ifdef OM_LUA
#include <mugen/game/lua_script.hpp>
#endif
#include <mugen/formats/text.hpp>

namespace om {

namespace {

ExprPtr tryCompile(const std::string& source, std::set<std::string>* problems) {
    try {
        return compile(source);
    } catch (const std::exception&) {
        if (problems) problems->insert("expression: " + source);
        return nullptr;
    }
}

// Only trigger lines: many parameters are words rather than expressions (attr = SA, NA; postype = p1), which
// would read as unknown triggers.
void reportTriggers(const std::vector<ExprPtr>& exprs, std::set<std::string>& problems) {
    for (const ExprPtr& e : exprs)
        if (e) reportUnknownTriggers(*e, problems);
}

// "parent", "root", "helper(5)"... alone: the start of a redirect, whose trigger follows the comma.
bool redirectHead(const std::string& part) {
    std::string s = lower(trim(part));
    size_t open = s.find('(');
    std::string name = trim(s.substr(0, open));
    if (name == "parent" || name == "root" || name == "partner") return open == std::string::npos;
    bool numbered =
        name == "helper" || name == "target" || name == "enemy" || name == "enemynear" || name == "playerid";
    return numbered && (open == std::string::npos || s.back() == ')');
}

}

Param makeParam(const std::string& raw) {
    Param p;
    p.raw = raw;
    std::vector<std::string> parts = splitList(raw);
    for (size_t i = 0; i < parts.size(); ++i) {
        std::string part = parts[i];
        while (redirectHead(part) && i + 1 < parts.size()) part += "," + parts[++i];
        p.values.push_back(part.empty() ? nullptr : tryCompile(part, nullptr));
    }
    return p;
}

double Character::constant(const std::string& key, double fallback) const {
    if (key == "velocity.jump.y") return constant("velocity.jump.neu.y", fallback);
    auto direct = constants.find(key);
    if (direct != constants.end()) return numberAt(splitList(direct->second), 0, fallback);
    size_t dot = key.rfind('.');
    if (dot == std::string::npos) return fallback;
    std::string axis = key.substr(dot + 1);
    auto base = constants.find(key.substr(0, dot));
    if (base == constants.end()) return fallback;
    size_t index = axis == "y" ? 1 : 0;
    auto list = splitList(base->second);
    return numberAt(list, index, fallback);
}

void Character::loadStates(const std::filesystem::path& path) {
    std::set<int> fresh;
    int current = 0;
    bool open = false;
    for (const Section& section : parseIni(path)) {
        const std::string& title = section.title;
        if (title == "data" || title == "size" || title == "velocity" || title == "movement") {
            for (const auto& e : section.entries) constants.emplace(title + "." + e.first, e.second);
            continue;
        }
        if (title.rfind("statedef", 0) == 0) {
            current = std::atoi(title.c_str() + 8);
            bool exists = states.count(current) != 0;
            open = !exists || current < 0 || fresh.count(current);
            if (!open) continue;
            fresh.insert(current);
            StateDef& def = states[current];
            def.number = current;
            for (const auto& e : section.entries) def.params.emplace(e.first, makeParam(e.second));
            continue;
        }
        if (title.rfind("state ", 0) != 0 || !open) continue;
        Controller c;
        for (const auto& e : section.entries) {
            if (e.first == "type") {
                c.name = lower(e.second);
            } else if (e.first == "triggerall") {
                hasAI = hasAI || lower(e.second).find("ailevel") != std::string::npos;
                c.all.push_back(tryCompile(e.second, &problems));
            } else if (e.first.rfind("trigger", 0) == 0) {
                hasAI = hasAI || lower(e.second).find("ailevel") != std::string::npos;
                c.groups[std::atoi(e.first.c_str() + 7)].push_back(tryCompile(e.second, &problems));
            } else if (e.first == "persistent") {
                c.persistent = std::atoi(e.second.c_str());
            } else if (e.first == "ignorehitpause") {
                c.ignoreHitPause = std::atoi(e.second.c_str()) != 0;
            } else {
                c.params.emplace(e.first, makeParam(e.second));
            }
        }
        if (c.name.empty()) continue;
        c.type = controllerType(c.name);
        if (c.type == ControllerType::Unknown) problems.insert("controller " + c.name);
        reportTriggers(c.all, problems);
        for (const auto& [number, group] : c.groups) reportTriggers(group, problems);
        states[current].controllers.push_back(std::move(c));
    }
}

void Character::load(const std::filesystem::path& def, const std::vector<std::filesystem::path>& data, int palette) {
    std::filesystem::path base = def.parent_path();
    std::map<std::string, std::string> files;
    std::vector<std::string> preferred;
    for (const Section& section : parseIni(def)) {
        if (section.title == "info") name = unquote(section.get("displayname", section.get("name", "?")));
        if (section.title == "info" && !section.get("localcoord").empty()) {
            // The height decides, so a 16:9 localcoord such as 1280,720 keeps its size next to a 4:3 one.
            auto size = splitList(section.get("localcoord"));
            double height = numberAt(size, 1, numberAt(size, 0, 320) * 3 / 4);
            double width = numberAt(size, 0, 320);
            if (!fitHeight && width > 0) unit = 320 / width;
            else if (fitHeight && height > 0) unit = 240 / height;
        }
        if (section.title == "info" && !section.get("pal.defaults").empty())
            preferred = splitList(section.get("pal.defaults"));
        if (section.title == "files")
            for (const auto& e : section.entries) files.emplace(e.first, e.second);
        if (section.title == "arcade") {
            std::string introName = unquote(section.get("intro.storyboard"));
            std::string endingName = unquote(section.get("ending.storyboard"));
            if (!introName.empty()) intro = resolveFile(base, introName);
            if (!endingName.empty()) ending = resolveFile(base, endingName);
        }
    }
    for (const char* required : {"sprite", "anim", "cmd", "cns"})
        if (files[required].empty()) throw std::runtime_error(def.string() + " has no '" + required + "' file");

    sprites.load(resolveFile(base, files["sprite"]));
    palette = toInt(numberAt(preferred, palette - 1, palette));
    std::string act = files["pal" + std::to_string(palette)];
    if (!act.empty() && std::filesystem::exists(resolveFile(base, act))) sprites.applyPalette(resolveFile(base, act));
    else sprites.selectPalette(palette);
    animations = loadAnimations(resolveFile(base, files["anim"]));
    if (!files["sound"].empty()) sounds.load(resolveFile(base, files["sound"]));

    std::set<std::string> seen;
    auto addStates = [&](const std::string& file) {
        if (file.empty() || !seen.insert(lower(file)).second) return;
        loadStates(resolveFile(base, file));
    };
    addStates(files["cns"]);
    addStates(files["st"]);
    for (int i = 0; i < 10; ++i) addStates(files["st" + std::to_string(i)]);
    addStates(files["cmd"]);
    if (!files["stcommon"].empty()) {
        std::filesystem::path common = resolveFile(base, files["stcommon"]);
        for (const auto& folder : data)
            if (!std::filesystem::exists(common)) common = resolveFile(folder, files["stcommon"]);
        if (std::filesystem::exists(common)) loadStates(common);
    }
    loadStates(resolveFile(data.back(), "common1.cns"));
    if (!states.count(-1)) loadStates(resolveFile(data.back(), "default.cmd"));

    if (useLua && !files["lua"].empty()) {
#ifdef OM_LUA
        // A state only written in Lua gets its statedef from the script; one in the CNS keeps the CNS's.
        script = std::make_shared<LuaScript>(resolveFile(base, files["lua"]));
        for (auto& command : script->commands()) {
            int time = command.count("time") ? std::atoi(command["time"].c_str()) : 15;
            int buffer = command.count("buffer.time") ? std::atoi(command["buffer.time"].c_str()) : 1;
            commands.push_back(parseCommand(command["name"], command["command"], time, buffer));
        }
        for (const auto& [number, statedef] : script->states()) {
            if (states.count(number) && !script->replacesCns()) continue;
            StateDef& def = states[number];
            def = {};
            def.number = number;
            for (const auto& e : statedef) def.params.emplace(e.first, makeParam(e.second));
        }
#else
        problems.insert("Lua states ignored: built without OM_LUA");
#endif
    }

    for (const auto& [key, value] : engineConstants()) constants.emplace(key, value);

    // After the commands a Lua script gave, if any.
    for (Command& command : loadCommands(resolveFile(base, files["cmd"]))) commands.push_back(std::move(command));
}

const std::vector<std::pair<std::string, std::string>>& engineConstants() {
    static const std::vector<std::pair<std::string, std::string>> all = {
        {"movement.down.bounce.offset", "0,20"},
        {"movement.down.bounce.yaccel", ".4"},
        {"movement.down.bounce.groundlevel", "12"},
        {"movement.down.friction.threshold", ".05"},
        {"movement.stand.friction.threshold", "2"},
        {"data.liedown.time", "60"},
        {"velocity.air.gethit.groundrecover", "-.15,-3.5"},
        {"velocity.air.gethit.airrecover.mul", ".5,.2"},
        {"velocity.air.gethit.airrecover.add", "0,-4.5"},
    };
    return all;
}

std::vector<Command> loadCommands(const std::filesystem::path& cmd) {
    std::vector<Command> out;
    int time = 15;
    int buffer = 1;
    for (const Section& section : parseIni(cmd)) {
        if (section.title == "defaults") {
            time = std::atoi(section.get("command.time", "15").c_str());
            buffer = std::atoi(section.get("command.buffer.time", "1").c_str());
        }
        if (section.title != "command") continue;
        out.push_back(parseCommand(unquote(section.get("name")), section.get("command"),
                                   std::atoi(section.get("time", std::to_string(time)).c_str()),
                                   std::atoi(section.get("buffer.time", std::to_string(buffer)).c_str())));
    }
    return out;
}

}
