// SPDX-License-Identifier: MIT

// The roster: the characters and stages found in select.def or the data folder.

#include "game.hpp"

#include <ostream>

#include <mugen/formats/text.hpp>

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
        for (const Section& s : parseIni(settings.mugen / "data" / "select.def")) {
            for (const std::string& line : s.lines) {
                auto parts = splitList(line);
                if (s.title == "characters" && !parts[0].empty()) {
                    std::string name = parts[0];
                    std::filesystem::path def = name.find('.') != std::string::npos
                                                    ? resolveFile(settings.mugen / "chars", name)
                                                    : settings.mugen / "chars" / name / (name + ".def");
                    std::string stage = parts.size() > 1 ? parts[1] : "";
                    addCharacter(name, def, stage);
                    if (!stage.empty()) addStage(resolveFile(settings.mugen, stage));
                } else if (s.title == "extrastages") {
                    addStage(resolveFile(settings.mugen, parts[0]));
                }
            }
        }
    } else {
        if (std::filesystem::is_directory(settings.games))
            for (const auto& folder : std::filesystem::directory_iterator(settings.games)) {
                std::string name = folder.path().filename().string();
                addCharacter(name, folder.path() / (name + ".def"), "");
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
        } else if (loaded->problems.empty()) {
            out << "ok\n";
        } else {
            out << loaded->problems.size() << (loaded->problems.size() == 1 ? " problem\n" : " problems\n");
            for (const std::string& problem : loaded->problems) out << "  " << problem << '\n';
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
