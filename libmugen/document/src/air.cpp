// SPDX-License-Identifier: MIT

#include <mugen/document/air.hpp>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <stdexcept>

#include <mugen/formats/text.hpp>

namespace om {

namespace {

using Kind = IniDocument::Kind;

bool content(const IniDocument::Line& line) { return line.kind == Kind::Entry || line.kind == Kind::Other; }

bool actionTitle(const IniDocument::Line& line, int& number) {
    if (line.kind != Kind::Section) return false;
    std::string title = lower(std::string(line.name()));
    if (title.rfind("begin action", 0) != 0) return false;
    number = std::atoi(title.c_str() + 12);
    return true;
}

bool clsn(const IniDocument::Line& line) {
    return content(line) && lower(std::string(line.content())).rfind("clsn", 0) == 0;
}

}

AirDocument AirDocument::parse(std::string_view text) {
    AirDocument doc;
    doc.ini_ = IniDocument::parse(text);
    return doc;
}

AirDocument AirDocument::load(const std::filesystem::path& file) {
    AirDocument doc;
    doc.ini_ = IniDocument::load(file);
    return doc;
}

std::vector<AirDocument::Action> AirDocument::actions() const {
    std::vector<Action> out;
    const auto& lines = ini_.lines();
    for (size_t i = 0; i < lines.size(); ++i) {
        Action action;
        if (!actionTitle(lines[i], action.number)) continue;
        action.line = i;
        std::vector<std::string> texts;
        std::vector<size_t> at;
        for (size_t j = i + 1; j < lines.size() && lines[j].kind != Kind::Section; ++j) {
            if (!content(lines[j])) continue;
            texts.emplace_back(lines[j].content());
            at.push_back(j);
        }
        std::vector<size_t> frames;
        action.animation = parseAction(texts, &frames);
        for (size_t f : frames) action.elementLines.push_back(at[f]);
        out.push_back(std::move(action));
    }
    return out;
}

std::optional<AirDocument::Action> AirDocument::action(int number) const {
    for (Action& a : actions())
        if (a.number == number) return std::move(a);
    return std::nullopt;
}

std::map<int, Animation> AirDocument::animations() const {
    std::map<int, Animation> out;
    for (Action& a : actions())
        if (!a.animation.frames.empty()) out.emplace(a.number, std::move(a.animation));
    return out;
}

bool AirDocument::region(size_t index, size_t& at, size_t& length) const {
    if (index >= ini_.lines().size()) return false;
    const IniDocument::Line& line = ini_.lines()[index];
    if (line.kind == Kind::Entry) {
        at = line.valueAt;
        length = line.valueLength;
        return true;
    }
    if (line.kind == Kind::Other) {
        at = line.contentAt;
        length = line.contentLength;
        return true;
    }
    return false;
}

// The fields as splitList splits them: at commas outside quotes and brackets, each trimmed.
std::vector<std::pair<size_t, size_t>> AirDocument::spans(size_t index) const {
    std::vector<std::pair<size_t, size_t>> out;
    size_t at = 0;
    size_t length = 0;
    if (!region(index, at, length)) return out;
    const std::string& s = ini_.lines()[index].text;
    auto add = [&](size_t a, size_t b) {
        while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
        while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
        out.emplace_back(a, b - a);
    };
    int depth = 0;
    bool quoted = false;
    size_t start = at;
    for (size_t i = at; i < at + length; ++i) {
        char c = s[i];
        if (c == '"') quoted = !quoted;
        if (!quoted && (c == '(' || c == '[')) ++depth;
        if (!quoted && (c == ')' || c == ']')) --depth;
        if (c == ',' && depth <= 0 && !quoted) {
            add(start, i);
            start = i + 1;
        }
    }
    add(start, at + length);
    return out;
}

std::vector<std::string> AirDocument::fields(size_t index) const {
    std::vector<std::string> out;
    const std::string* s = index < ini_.lines().size() ? &ini_.lines()[index].text : nullptr;
    for (auto [a, n] : spans(index)) out.push_back(s->substr(a, n));
    return out;
}

void AirDocument::setField(size_t index, size_t field, std::string_view text) {
    size_t at = 0;
    size_t length = 0;
    if (!region(index, at, length)) throw std::invalid_argument("no fields on line " + std::to_string(index));
    if (text.find_first_of(",;\"()[]\r\n") != std::string_view::npos)
        throw std::invalid_argument("a field can't hold , ; \" ( ) [ ] or a line end");
    std::string s = ini_.lines()[index].text;
    auto found = spans(index);
    if (field < found.size()) {
        s.replace(found[field].first, found[field].second, text);
    } else {
        std::string added;
        for (size_t k = found.size(); k <= field; ++k) added += k == field ? ", " + std::string(text) : ", ";
        s.insert(at + length, added);
    }
    ini_.setText(index, s);
}

size_t AirDocument::lastContent(size_t actionLine) const {
    const auto& lines = ini_.lines();
    size_t last = actionLine;
    for (size_t i = actionLine + 1; i < lines.size() && lines[i].kind != Kind::Section; ++i)
        if (content(lines[i])) last = i;
    return last;
}

size_t AirDocument::addAction(int number) {
    if (!ini_.lines().empty() && ini_.lines().back().kind != Kind::Blank) ini_.insert(ini_.lines().size(), "");
    return ini_.insert(ini_.lines().size(), "[Begin Action " + std::to_string(number) + "]");
}

void AirDocument::removeAction(size_t line) {
    int number = 0;
    if (line >= ini_.lines().size() || !actionTitle(ini_.lines()[line], number))
        throw std::invalid_argument("not an action: line " + std::to_string(line));
    for (size_t i = lastContent(line) + 1; i-- > line;) ini_.remove(i);
}

size_t AirDocument::addElement(size_t actionLine, std::string_view text) {
    int number = 0;
    if (actionLine >= ini_.lines().size() || !actionTitle(ini_.lines()[actionLine], number))
        throw std::invalid_argument("not an action: line " + std::to_string(actionLine));
    return ini_.insert(lastContent(actionLine) + 1, text);
}

void AirDocument::removeElement(size_t line) {
    bool element = false;
    for (const Action& a : actions())
        element = element || std::find(a.elementLines.begin(), a.elementLines.end(), line) != a.elementLines.end();
    if (!element) throw std::invalid_argument("not an element: line " + std::to_string(line));
    const auto& lines = ini_.lines();
    // The Clsn lines right before it: those after a header without "default" were for this element alone.
    size_t start = line;
    while (start > 0 && clsn(lines[start - 1])) --start;
    std::vector<size_t> gone;
    bool own = false;
    for (size_t i = start; i < line; ++i) {
        if (lines[i].kind == Kind::Other)
            own = lower(std::string(lines[i].content())).find("default") == std::string::npos;
        if (own) gone.push_back(i);
    }
    gone.push_back(line);
    for (auto it = gone.rbegin(); it != gone.rend(); ++it) ini_.remove(*it);
}

}
