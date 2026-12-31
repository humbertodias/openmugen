// SPDX-License-Identifier: MIT

#include <mugen/formats/font.hpp>

#include <mugen/formats/integer.hpp>
#include <mugen/formats/text.hpp>

namespace om {

const Sprite* Font::page(char c) const {
    const Sprite* s = pages->find(0, static_cast<unsigned char>(c));
    if (!s) s = pages->find(0, std::toupper(static_cast<unsigned char>(c)));
    if (!s && plainLetter(c) != c) return page(plainLetter(c));
    return s;
}

void Font::load(const std::filesystem::path& path) {
    if (lower(path.extension().string()) == ".def") {
        for (const Section& s : parseIni(path)) {
            if (s.title != "def" || lower(s.get("type", "bitmap")) != "bitmap") continue;
            auto size = splitList(s.get("size"));
            width = toInt(numberAt(size, 0, width));
            height = toInt(numberAt(size, 1, height));
            spacing = toInt(numberAt(splitList(s.get("spacing")), 0, 0));
            auto offset = splitList(s.get("offset"));
            offsetX = toInt(numberAt(offset, 0, 0));
            offsetY = toInt(numberAt(offset, 1, 0));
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
                width = toInt(numberAt(list, 0, width));
                height = toInt(numberAt(list, 1, height));
            } else if (key == "spacing") {
                spacing = toInt(numberAt(list, 0, 0));
            } else if (key == "offset") {
                offsetX = toInt(numberAt(list, 0, 0));
                offsetY = toInt(numberAt(list, 1, 0));
            } else if (key == "colors") {
                colors = toInt(numberAt(list, 0, 0));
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

const Glyph* Font::glyph(char c) const {
    auto it = glyphs.find(c);
    if (it == glyphs.end()) it = glyphs.find(static_cast<char>(std::toupper(static_cast<unsigned char>(c))));
    if (it != glyphs.end()) return &it->second;
    return plainLetter(c) != c ? glyph(plainLetter(c)) : nullptr;
}

int Font::measure(const std::string& s) const {
    int total = 0;
    for (char c : fontBytes(s)) {
        if (pages) {
            const Sprite* glyph = page(c);
            total += (glyph ? glyph->width : width) + spacing;
            continue;
        }
        const Glyph* found = glyph(c);
        total += (found ? found->width : width) + spacing;
    }
    return total ? total - spacing : 0;
}

}
