// SPDX-License-Identifier: MIT

#include <mugen/screens/screenpack.hpp>

#include <mugen/formats/text.hpp>

namespace om {

std::string Screenpack::text(const std::string& key, const std::string& fallback) const {
    auto it = values.find(key);
    return it == values.end() || it->second.empty() ? fallback : unquote(it->second);
}

double Screenpack::number(const std::string& key, size_t index, double fallback) const {
    auto it = values.find(key);
    if (it == values.end()) return fallback;
    return numberAt(splitList(it->second), index, fallback);
}

std::vector<Layer> Screenpack::layers(const std::string& prefix) const {
    std::vector<Layer> out;
    for (const Section& s : parseIni(def))
        if (s.title.rfind(prefix + " ", 0) == 0) out.push_back(parseLayer(s));
    return out;
}

void Screenpack::load(const std::filesystem::path& file) {
    def = file;
    std::filesystem::path base = file.parent_path();
    auto locate = [&](const std::string& name) {
        for (const auto& folder :
             {base, base.parent_path() / "font", base.parent_path(), base.parent_path().parent_path() / "font"}) {
            std::filesystem::path found = resolveFile(folder, name);
            if (std::filesystem::exists(found)) return found;
        }
        return std::filesystem::path();
    };
    for (const Section& s : parseIni(file)) {
        for (const auto& e : s.entries) values.emplace(s.title + "." + e.first, e.second);
        if (s.title != "files") continue;
        for (const auto& e : s.entries) {
            if (e.second.empty()) continue;
            std::filesystem::path found = locate(e.second);
            if (found.empty()) continue;
            if (e.first == "sff" || e.first == "spr") sprites.load(found);
            else if (e.first == "fightfx.sff") fxSprites.load(found);
            else if (e.first == "fightfx.air") fxAnimations = loadAnimations(found);
            else if (e.first == "common.snd") common.load(found);
            else if (e.first == "snd") sounds.load(found);
            else if (e.first == "lua") script = found;
            else if (e.first.rfind("font", 0) == 0) fonts[std::atoi(e.first.c_str() + 4)].load(found);
        }
    }
    animations = loadAnimations(file);
}

}
