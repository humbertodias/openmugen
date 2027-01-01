// SPDX-License-Identifier: MIT

#include <mugen/document/stage.hpp>

#include <stdexcept>

#include <mugen/formats/text.hpp>

namespace om {

StageDocument StageDocument::create(std::string_view name, std::string_view sff, int width) {
    // The camera's bound is how far its center goes: the image's edge meets the screen's at half of what is left.
    const int bound = width > 320 ? (width - 320) / 2 : 0;
    std::string text;
    text += "[Info]\nname = \"" + std::string(name) + "\"\n\n";
    text += "[Camera]\nboundleft = " + std::to_string(-bound) + "\nboundright = " + std::to_string(bound) + "\n\n";
    text += "[PlayerInfo]\np1startx = -70\np2startx = 70\n\n";
    text += "[StageInfo]\nzoffset = 200\nlocalcoord = 320, 240\n\n";
    text += "[BGdef]\nspr = " + std::string(sff) + "\n\n";
    text += "[BG 0]\ntype = normal\nspriteno = 0, 0\nstart = 0, 0\ndelta = 1, 1\n";
    return parse(text);
}

StageDocument StageDocument::parse(std::string_view text) {
    StageDocument doc;
    doc.ini_ = IniDocument::parse(text);
    return doc;
}

StageDocument StageDocument::load(const std::filesystem::path& file) {
    StageDocument doc;
    doc.ini_ = IniDocument::load(file);
    return doc;
}

bool StageDocument::isStage() const { return ini_.findSection("stageinfo") || ini_.findSection("bgdef"); }

std::vector<StageDocument::Layer> StageDocument::layers() const {
    std::vector<Layer> out;
    const auto& lines = ini_.lines();
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].kind != IniDocument::Kind::Section) continue;
        const std::string title = lower(std::string(lines[i].name()));
        if (title.rfind("bg ", 0) != 0) continue;
        Layer layer{i, std::string(lines[i].name().substr(3)), "normal", {}};
        for (size_t j = i + 1; j < lines.size() && lines[j].kind != IniDocument::Kind::Section; ++j)
            if (lines[j].kind == IniDocument::Kind::Entry) layer.entries.push_back(j);
        if (auto type = ini_.findEntry(i, "type")) layer.type = lower(std::string(lines[*type].value()));
        if (layer.type == "normal" || layer.type == "parallax" || layer.type == "anim") out.push_back(layer);
    }
    return out;
}

size_t StageDocument::set(size_t header, std::string_view key, std::string_view value) {
    const auto& lines = ini_.lines();
    if (header >= lines.size() || lines[header].kind != IniDocument::Kind::Section)
        throw std::invalid_argument("not a section: line " + std::to_string(header));
    if (value.find_first_of(";\r\n") != std::string_view::npos)
        throw std::invalid_argument("a value can't hold ';' or a line end");
    if (auto entry = ini_.findEntry(header, key)) {
        ini_.setValue(*entry, value);
        return *entry;
    }
    return ini_.insert(lastContent(header) + 1, std::string(key) + " = " + std::string(value));
}

size_t StageDocument::lastContent(size_t header) const {
    const auto& lines = ini_.lines();
    size_t last = header;
    for (size_t i = header + 1; i < lines.size() && lines[i].kind != IniDocument::Kind::Section; ++i)
        if (lines[i].kind == IniDocument::Kind::Entry || lines[i].kind == IniDocument::Kind::Other) last = i;
    return last;
}

size_t StageDocument::blockStart(size_t header) const {
    while (header > 0 && ini_.lines()[header - 1].kind == IniDocument::Kind::Comment) --header;
    return header;
}

size_t StageDocument::layerAt(size_t header) const {
    const auto all = layers();
    for (size_t i = 0; i < all.size(); ++i)
        if (all[i].line == header) return i;
    throw std::invalid_argument("not a layer: line " + std::to_string(header));
}

size_t StageDocument::addLayer(std::string_view name) {
    if (name.empty() || name.find_first_of("];\r\n") != std::string_view::npos)
        throw std::invalid_argument("not a layer name");
    const auto all = layers();
    size_t after = ini_.lines().size();
    if (!all.empty()) after = lastContent(all.back().line) + 1;
    else if (auto bgdef = ini_.findSection("bgdef")) after = lastContent(*bgdef) + 1;
    const bool blank = after > 0 && ini_.lines()[after - 1].kind != IniDocument::Kind::Blank;
    if (blank) ini_.insert(after++, "");
    const size_t header = ini_.insert(after++, "[BG " + std::string(name) + "]");
    ini_.insert(after++, "type = normal");
    ini_.insert(after, "spriteno = 0, 0");
    return header;
}

void StageDocument::removeLayer(size_t header) {
    layerAt(header);
    for (size_t i = lastContent(header) + 1; i-- > header;) ini_.remove(i);
    const auto& lines = ini_.lines();
    if (header > 0 && lines[header - 1].kind == IniDocument::Kind::Blank &&
        (header == lines.size() || lines[header].kind == IniDocument::Kind::Blank))
        ini_.remove(header - 1);
}

size_t StageDocument::moveLayer(size_t header, bool down) {
    const auto all = layers();
    const size_t index = layerAt(header);
    if (down ? index + 1 >= all.size() : index == 0) throw std::invalid_argument("no layer to swap with");
    const size_t first = all[down ? index : index - 1].line;
    const size_t second = all[down ? index + 1 : index].line;
    const size_t aStart = blockStart(first), aEnd = lastContent(first);
    const size_t bStart = blockStart(second), bEnd = lastContent(second);
    auto texts = [&](size_t from, size_t to) {
        std::vector<std::string> out;
        for (size_t k = from; k <= to; ++k) out.push_back(ini_.lines()[k].text);
        return out;
    };
    const std::vector<std::string> a = texts(aStart, aEnd), b = texts(bStart, bEnd);
    for (size_t k = bEnd + 1; k-- > bStart;) ini_.remove(k);
    for (size_t k = 0; k < a.size(); ++k) ini_.insert(bStart + k, a[k]);
    for (size_t k = aEnd + 1; k-- > aStart;) ini_.remove(k);
    for (size_t k = 0; k < b.size(); ++k) ini_.insert(aStart + k, b[k]);
    if (down) return bStart + b.size() - a.size() + (first - aStart);
    return aStart + (second - bStart);
}

}
