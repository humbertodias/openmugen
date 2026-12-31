// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "screenpack.hpp"

#include "text.hpp"

namespace om {

const Sprite* Font::page(char c) const {
    const Sprite* s = pages->find(0, static_cast<unsigned char>(c));
    if (!s) s = pages->find(0, std::toupper(static_cast<unsigned char>(c)));
    return s;
}

void Font::load(const std::filesystem::path& path) {
    if (lower(path.extension().string()) == ".def") {
        for (const Section& s : parseIni(path)) {
            if (s.title != "def" || lower(s.get("type", "bitmap")) != "bitmap") continue;
            auto size = splitList(s.get("size"));
            width = static_cast<int>(numberAt(size, 0, width));
            height = static_cast<int>(numberAt(size, 1, height));
            spacing = static_cast<int>(numberAt(splitList(s.get("spacing")), 0, 0));
            auto offset = splitList(s.get("offset"));
            offsetX = static_cast<int>(numberAt(offset, 0, 0));
            offsetY = static_cast<int>(numberAt(offset, 1, 0));
            std::filesystem::path file = resolveFile(path.parent_path(), s.get("file"));
            if (!std::filesystem::exists(file)) return;
            pages = std::make_shared<SpriteFile>();
            pages->load(file);
        }
        return;
    }
    std::string data = readFile(path);
    if (data.size() < 32 || data.compare(0, 11, "ElecbyteFnt") != 0) return;
    auto u32 = [&](size_t at) {
        uint32_t v = 0;
        for (int i = 3; i >= 0; --i) v = (v << 8) | static_cast<uint8_t>(data.at(at + i));
        return static_cast<size_t>(v);
    };
    size_t imageAt = u32(16);
    size_t imageLength = u32(20);
    size_t textAt = u32(24);
    size_t textLength = u32(28);
    if (imageAt + imageLength > data.size() || textAt > data.size()) return;
    sheet = decodeImage(data.substr(imageAt, imageLength));

    std::istringstream in(data.substr(textAt, textLength));
    std::string raw;
    std::string section;
    bool fixed = false;
    int position = 0;
    while (std::getline(in, raw)) {
        std::string line = trim(raw);
        if (line.empty() || line[0] == ';') continue;
        if (line[0] == '[') {
            section = lower(line);
            continue;
        }
        if (section == "[def]") {
            size_t eq = line.find('=');
            if (eq == std::string::npos) continue;
            std::string key = lower(trim(line.substr(0, eq)));
            auto list = splitList(stripLine(line.substr(eq + 1)));
            if (key == "size") {
                width = static_cast<int>(numberAt(list, 0, width));
                height = static_cast<int>(numberAt(list, 1, height));
            } else if (key == "spacing") {
                spacing = static_cast<int>(numberAt(list, 0, 0));
            } else if (key == "offset") {
                offsetX = static_cast<int>(numberAt(list, 0, 0));
                offsetY = static_cast<int>(numberAt(list, 1, 0));
            } else if (key == "colors") {
                colors = static_cast<int>(numberAt(list, 0, 0));
            } else if (key == "type") {
                fixed = !list.empty() && lower(list[0]) == "fixed";
            }
        } else if (section == "[map]") {
            std::istringstream fields(line);
            std::string name;
            int x = 0;
            int w = 0;
            fields >> name;
            char c = name[0];
            if (name.size() > 2 && lower(name.substr(0, 2)) == "0x")
                c = static_cast<char>(std::strtol(name.c_str(), nullptr, 16));
            if (!fixed && (fields >> x >> w)) glyphs[c] = {x, w};
            else glyphs[c] = {position * width, width};
            ++position;
        }
    }
}

int Font::measure(const std::string& s) const {
    int total = 0;
    for (char c : s) {
        if (pages) {
            const Sprite* glyph = page(c);
            total += (glyph ? glyph->width : width) + spacing;
            continue;
        }
        auto it = glyphs.find(c);
        if (it == glyphs.end()) it = glyphs.find(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
        total += (it == glyphs.end() ? width : it->second.width) + spacing;
    }
    return total ? total - spacing : 0;
}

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
            else if (e.first.rfind("font", 0) == 0) fonts[std::atoi(e.first.c_str() + 4)].load(found);
        }
    }
    animations = loadAnimations(file);
}

}
