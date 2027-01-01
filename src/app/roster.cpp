// SPDX-License-Identifier: MIT

// The roster: the characters and stages found in select.def or the data folder.

#include "game.hpp"

#include <ostream>

#include <mugen/formats/text.hpp>
#include <mugen/screens/select.hpp>

namespace om {

void Game::scan() {
    auto addStage = [&](const std::filesystem::path& def) {
        if (std::filesystem::exists(def) && std::find(stages_.begin(), stages_.end(), def) == stages_.end())
            stages_.push_back(def);
    };
    auto addCharacter = [&](const std::string& name, const std::filesystem::path& def, const std::string& stage) {
        if (!std::filesystem::exists(def)) return;
        roster_.push_back({name, def, stage});
    };
    if (!settings.mugen.empty()) {
        SelectDef select = loadSelect(settings.mugen / "data" / "select.def", settings.mugen);
        for (const SelectDef::Character& c : select.characters) addCharacter(c.name, c.def, c.stage);
        for (const std::filesystem::path& stage : select.stages) addStage(stage);
    } else {
        for (const std::filesystem::path& games : {settings.games / "chars", settings.games}) {
            if (!std::filesystem::is_directory(games)) continue;
            for (const auto& folder : std::filesystem::directory_iterator(games)) {
                std::string name = folder.path().filename().string();
                bool listed =
                    std::any_of(roster_.begin(), roster_.end(), [&](const Entry& e) { return e.name == name; });
                if (!listed) addCharacter(name, resolveFile(folder.path(), name + ".def"), "");
            }
        }
        std::filesystem::path scenes = settings.engineData / "stages";
        if (std::filesystem::is_directory(scenes))
            for (const auto& file : std::filesystem::directory_iterator(scenes))
                if (file.path().extension() == ".def") addStage(file.path());
    }
    if (roster_.empty()) throw std::runtime_error("no characters found");
}

int Game::check(const std::vector<std::string>& names, std::ostream& out) {
    int failed = 0;
    auto report = [&](int index) {
        const Entry& entry = roster_[index];
        out << entry.name << " (" << entry.def.generic_string() << "): ";
        const Character* loaded = character(index, 1);
        if (!loaded) {
            out << "not loaded: " << error_ << '\n';
            ++failed;
        } else if (loaded->diagnostics.empty()) {
            out << "ok\n";
        } else {
            size_t count = loaded->diagnostics.size();
            out << count << (count == 1 ? " problem\n" : " problems\n");
            for (const Diagnostic& d : loaded->diagnostics) out << "  " << formatDiagnostic(d) << '\n';
            ++failed;
        }
    };
    for (const std::string& name : names) {
        if (name == "all") {
            for (size_t i = 0; i < roster_.size(); ++i) report(static_cast<int>(i));
            continue;
        }
        // As fightNow: a path to a .def, or a name in the roster.
        if (std::filesystem::exists(name)) {
            roster_.push_back({std::filesystem::path(name).stem().string(), name, ""});
            report(static_cast<int>(roster_.size()) - 1);
            continue;
        }
        auto it = std::find_if(roster_.begin(), roster_.end(), [&](const Entry& e) { return e.name == name; });
        if (it == roster_.end()) {
            out << name << ": not found\n";
            ++failed;
        } else {
            report(static_cast<int>(it - roster_.begin()));
        }
    }
    return failed;
}

const Character* Game::character(int index, int palette) {
    auto key = std::make_pair(index, palette);
    auto it = characters_.find(key);
    if (it != characters_.end()) return it->second.get();
    auto loaded = std::make_unique<Character>();
    loaded->fitHeight = settings.hdMod;
    loaded->useLua = settings.lua;
    std::vector<std::filesystem::path> data;
    if (!settings.mugen.empty()) data.push_back(settings.mugen / "data");
    data.push_back(settings.engineData);
    try {
        loaded->load(roster_[index].def, data, palette);
    } catch (const std::exception& e) {
        error_ = e.what();
        return nullptr;
    }
    return (characters_[key] = std::move(loaded)).get();
}

std::string Game::stageName(int index) const {
    if (index <= 0 || index > static_cast<int>(stages_.size())) return "";
    std::string name = stages_[index - 1].stem().string();
    for (const Section& s : parseIni(stages_[index - 1]))
        if (s.title == "info") name = unquote(s.get("displayname", s.get("name", name)));
    return name;
}

}
