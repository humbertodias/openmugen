// SPDX-License-Identifier: MIT

#include <mugen/document/states.hpp>

#include <algorithm>
#include <cstdlib>
#include <stdexcept>

#include <mugen/formats/text.hpp>

namespace om {

namespace {

using Kind = IniDocument::Kind;

// Section titles as parseIni gives them: trimmed, in lower case.
std::string title(const IniDocument::Line& line) { return lower(std::string(line.name())); }
bool statedef(const IniDocument::Line& line) {
    return line.kind == Kind::Section && title(line).rfind("statedef", 0) == 0;
}
bool controller(const IniDocument::Line& line) {
    return line.kind == Kind::Section && title(line).rfind("state ", 0) == 0;
}
bool content(const IniDocument::Line& line) { return line.kind != Kind::Blank && line.kind != Kind::Comment; }

}

StatesDocument StatesDocument::parse(std::string_view text) {
    StatesDocument doc;
    doc.ini_ = IniDocument::parse(text);
    return doc;
}

StatesDocument StatesDocument::load(const std::filesystem::path& file) {
    StatesDocument doc;
    doc.ini_ = IniDocument::load(file);
    return doc;
}

std::vector<StatesDocument::State> StatesDocument::states() const {
    const auto& lines = ini_.lines();
    std::vector<State> out;
    // A controller counts only after a statedef, and until a section that is neither ends the state's run.
    bool open = false;
    for (size_t i = 0; i < lines.size(); ++i) {
        if (lines[i].kind != Kind::Section) continue;
        if (statedef(lines[i])) {
            State state;
            state.number = std::atoi(title(lines[i]).c_str() + 8);
            state.line = i;
            for (size_t j = i + 1; j < lines.size() && lines[j].kind != Kind::Section; ++j)
                if (lines[j].kind == Kind::Entry) state.entries.push_back(j);
            out.push_back(std::move(state));
            open = true;
            continue;
        }
        if (!controller(lines[i]) || !open) continue;
        Controller c;
        c.line = i;
        for (size_t j = i + 1; j < lines.size() && lines[j].kind != Kind::Section; ++j) {
            if (lines[j].kind != Kind::Entry) continue;
            c.entries.push_back(j);
            if (lower(std::string(lines[j].name())) == "type") c.type = lower(std::string(lines[j].value()));
        }
        out.back().controllers.push_back(std::move(c));
    }
    return out;
}

bool StatesDocument::isHeader(size_t line) const {
    if (line >= ini_.lines().size()) return false;
    const auto& l = ini_.lines()[line];
    if (statedef(l)) return true;
    if (!controller(l)) return false;
    for (const State& s : states())
        for (const Controller& c : s.controllers)
            if (c.line == line) return true;
    return false;
}

size_t StatesDocument::lastContent(size_t header) const {
    const auto& lines = ini_.lines();
    size_t last = header;
    for (size_t i = header + 1; i < lines.size() && lines[i].kind != Kind::Section; ++i)
        if (content(lines[i])) last = i;
    return last;
}

size_t StatesDocument::blockStart(size_t header) const {
    size_t at = header;
    while (at > 0 && ini_.lines()[at - 1].kind == Kind::Comment) --at;
    return at;
}

size_t StatesDocument::addController(size_t after, std::string_view type, std::string_view label) {
    if (!isHeader(after)) throw std::invalid_argument("not a statedef or controller: line " + std::to_string(after));
    int number = 0;
    for (const State& s : states())
        if (s.line == after || std::any_of(s.controllers.begin(), s.controllers.end(),
                                           [&](const Controller& c) { return c.line == after; }))
            number = s.number;
    size_t at = lastContent(after) + 1;
    // A blank line between it and what came before, as controllers are usually written.
    ini_.insert(at, "");
    std::string header = "[State " + std::to_string(number) + (label.empty() ? "" : ", " + std::string(label)) + "]";
    size_t line = ini_.insert(at + 1, header);
    ini_.insert(line + 1, "type = " + std::string(type));
    ini_.insert(line + 2, "trigger1 = 1");
    return line;
}

void StatesDocument::removeController(size_t line) {
    if (!isHeader(line) || statedef(ini_.lines()[line]))
        throw std::invalid_argument("not a controller: line " + std::to_string(line));
    for (size_t i = lastContent(line) + 1; i-- > line;) ini_.remove(i);
    // No two blank lines in a row, nor one at the end, where it was: as addController found the file.
    const auto& lines = ini_.lines();
    if (line > 0 && lines[line - 1].kind == Kind::Blank && (line == lines.size() || lines[line].kind == Kind::Blank))
        ini_.remove(line - 1);
}

size_t StatesDocument::moveController(size_t line, bool down) {
    for (const State& s : states())
        for (size_t i = 0; i < s.controllers.size(); ++i) {
            if (s.controllers[i].line != line) continue;
            if (down ? i + 1 >= s.controllers.size() : i == 0)
                throw std::invalid_argument("no controller to swap with");
            const Controller& first = s.controllers[down ? i : i - 1];
            const Controller& second = s.controllers[down ? i + 1 : i];
            // Each block: the comments right above its header, the header, and its lines up to its last content.
            size_t aStart = blockStart(first.line), aEnd = lastContent(first.line);
            size_t bStart = blockStart(second.line), bEnd = lastContent(second.line);
            const auto& lines = ini_.lines();
            auto texts = [&](size_t from, size_t to) {
                std::vector<std::string> out;
                for (size_t k = from; k <= to; ++k) out.push_back(lines[k].text);
                return out;
            };
            std::vector<std::string> a = texts(aStart, aEnd), b = texts(bStart, bEnd);
            // The later block first, so that the earlier one's lines keep their numbers.
            for (size_t k = bEnd + 1; k-- > bStart;) ini_.remove(k);
            for (size_t k = 0; k < a.size(); ++k) ini_.insert(bStart + k, a[k]);
            for (size_t k = aEnd + 1; k-- > aStart;) ini_.remove(k);
            for (size_t k = 0; k < b.size(); ++k) ini_.insert(aStart + k, b[k]);
            // The moved controller's header: in the earlier place when it went up, the later one when it went down.
            size_t comments = first.line - aStart;
            size_t shift = b.size() - a.size();  // the later block now starts this much further on
            return down ? bStart + shift + comments : aStart + (second.line - bStart);
        }
    throw std::invalid_argument("not a controller: line " + std::to_string(line));
}

size_t StatesDocument::addEntry(size_t header, std::string_view key, std::string_view value) {
    if (!isHeader(header)) throw std::invalid_argument("not a statedef or controller: line " + std::to_string(header));
    return ini_.insert(lastContent(header) + 1, std::string(key) + " = " + std::string(value));
}

void StatesDocument::removeEntry(size_t line) {
    for (const State& s : states()) {
        bool found = std::find(s.entries.begin(), s.entries.end(), line) != s.entries.end();
        for (const Controller& c : s.controllers)
            found = found || std::find(c.entries.begin(), c.entries.end(), line) != c.entries.end();
        if (found) {
            ini_.remove(line);
            return;
        }
    }
    throw std::invalid_argument("not an entry of a statedef or controller: line " + std::to_string(line));
}

}
