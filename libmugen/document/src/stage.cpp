// SPDX-License-Identifier: MIT

#include <mugen/document/stage.hpp>

#include <stdexcept>

#include <mugen/formats/text.hpp>

namespace om {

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
    size_t last = header;
    for (size_t i = header + 1; i < lines.size() && lines[i].kind != IniDocument::Kind::Section; ++i)
        if (lines[i].kind == IniDocument::Kind::Entry || lines[i].kind == IniDocument::Kind::Other) last = i;
    return ini_.insert(last + 1, std::string(key) + " = " + std::string(value));
}

}
