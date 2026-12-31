// SPDX-License-Identifier: MIT

#include <mugen/document/constants.hpp>

#include <optional>
#include <stdexcept>

#include <mugen/formats/text.hpp>

namespace om {

namespace {

using Kind = IniDocument::Kind;

constexpr std::string_view sections[] = {"data", "size", "velocity", "movement"};

bool isConstants(const IniDocument::Line& line) {
    if (line.kind != Kind::Section) return false;
    std::string title = lower(std::string(line.name()));
    for (std::string_view s : sections)
        if (title == s) return true;
    return false;
}

}

std::string constantSection(std::string_view key) {
    std::string section = lower(std::string(key.substr(0, key.find('.'))));
    for (std::string_view s : sections)
        if (section == s) return section;
    return {};
}

std::vector<ConstantEntry> constantEntries(const IniDocument& doc) {
    std::vector<ConstantEntry> out;
    std::string section;
    const auto& lines = doc.lines();
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].kind == Kind::Section) {
            section = isConstants(lines[i]) ? lower(std::string(lines[i].name())) : std::string();
            continue;
        }
        if (lines[i].kind != Kind::Entry || section.empty()) continue;
        out.push_back({i, section + "." + lower(std::string(lines[i].name())), std::string(lines[i].value())});
    }
    return out;
}

size_t setConstant(IniDocument& doc, std::string_view key, std::string_view value) {
    std::string section = constantSection(key);
    size_t dot = key.find('.');
    if (section.empty() || dot == std::string_view::npos || trim(std::string(key.substr(dot + 1))).empty())
        throw std::invalid_argument("not a [Data], [Size], [Velocity] or [Movement] key: " + std::string(key));
    if (value.empty() || value.find(';') != std::string_view::npos || value.find('\n') != std::string_view::npos ||
        value.find('\r') != std::string_view::npos)
        throw std::invalid_argument("a constant's value can't be empty, nor hold ';' or a line end");
    std::string wanted = lower(std::string(key));
    for (const ConstantEntry& entry : constantEntries(doc))
        if (entry.key == wanted) {
            doc.setValue(entry.line, value);
            return entry.line;
        }

    const auto& lines = doc.lines();
    std::string name(key.substr(dot + 1));
    std::optional<size_t> first, last;  // the first section of its kind; the last constants section
    for (size_t i = 0; i < lines.size(); ++i) {
        if (!isConstants(lines[i])) continue;
        if (!first && lower(std::string(lines[i].name())) == section) first = i;
        last = i;
    }
    auto lastContent = [&](size_t header) {
        size_t end = header;
        for (size_t i = header + 1; i < lines.size() && lines[i].kind != Kind::Section; ++i)
            if (lines[i].kind != Kind::Blank && lines[i].kind != Kind::Comment) end = i;
        return end;
    };
    if (first) return doc.insert(lastContent(*first) + 1, name + " = " + std::string(value));

    // A section of its own, as the game's own files write it: "[Data]" with a capital.
    std::string title(section);
    title[0] = static_cast<char>(title[0] - 'a' + 'A');
    size_t at = 0;
    if (last) {
        at = lastContent(*last) + 1;
        doc.insert(at++, "");
    } else {
        while (at < lines.size() && lines[at].kind != Kind::Section) ++at;
        // Before the blank lines and comments right above that section, which belong to it.
        while (at > 0 && (lines[at - 1].kind == Kind::Blank || lines[at - 1].kind == Kind::Comment)) --at;
    }
    size_t header = doc.insert(at, "[" + title + "]");
    size_t line = doc.insert(header + 1, name + " = " + std::string(value));
    if (!last && line + 1 < lines.size()) doc.insert(line + 1, "");
    return line;
}

}
