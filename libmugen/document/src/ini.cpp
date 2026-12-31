// SPDX-License-Identifier: MIT

#include <mugen/document/ini.hpp>

#include <cctype>
#include <fstream>
#include <stdexcept>

#include <mugen/formats/text.hpp>

namespace om {

namespace {

bool space(char c) { return std::isspace(static_cast<unsigned char>(c)); }

// The span [a, b) without the spaces at its ends.
void trimSpan(const std::string& s, size_t& a, size_t& b) {
    while (a < b && space(s[a])) ++a;
    while (b > a && space(s[b - 1])) --b;
}

}

IniDocument::Line IniDocument::parseLine(std::string text, std::string end) {
    Line line;
    line.text = std::move(text);
    line.end = std::move(end);
    const std::string& s = line.text;
    // A comment starts at a ; outside quotes, as in stripLine.
    size_t comment = s.size();
    bool quoted = false;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '"') quoted = !quoted;
        if (s[i] == ';' && !quoted) {
            comment = i;
            break;
        }
    }
    size_t a = 0;
    size_t b = comment;
    trimSpan(s, a, b);
    line.contentAt = a;
    line.contentLength = b - a;
    if (a == b) {
        line.kind = comment == s.size() ? Kind::Blank : Kind::Comment;
        return line;
    }
    if (s[a] == '[') {
        line.kind = Kind::Section;
        size_t close = s.find(']', a);
        size_t titleA = a + 1;
        size_t titleB = close == std::string::npos || close >= b ? b : close;
        trimSpan(s, titleA, titleB);
        line.nameAt = titleA;
        line.nameLength = titleB - titleA;
        return line;
    }
    size_t eq = s.find('=', a);
    if (eq == std::string::npos || eq >= b) {
        line.kind = Kind::Other;
        return line;
    }
    line.kind = Kind::Entry;
    size_t keyA = a;
    size_t keyB = eq;
    trimSpan(s, keyA, keyB);
    line.nameAt = keyA;
    line.nameLength = keyB - keyA;
    size_t valueA = eq + 1;
    size_t valueB = b;
    trimSpan(s, valueA, valueB);
    line.valueAt = valueA;
    line.valueLength = valueB - valueA;
    return line;
}

IniDocument IniDocument::parse(std::string_view text) {
    IniDocument doc;
    if (text.substr(0, 3) == "\xEF\xBB\xBF") {
        doc.bom_ = text.substr(0, 3);
        text.remove_prefix(3);
    }
    bool newlineFound = false;
    size_t at = 0;
    while (at < text.size()) {
        size_t nl = text.find('\n', at);
        std::string_view raw = text.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at);
        std::string end;
        if (nl != std::string_view::npos) {
            end = "\n";
            if (!raw.empty() && raw.back() == '\r') {
                raw.remove_suffix(1);
                end = "\r\n";
            }
            if (!newlineFound) doc.newline_ = end;
            newlineFound = true;
        }
        doc.lines_.push_back(parseLine(std::string(raw), end));
        if (nl == std::string_view::npos) break;
        at = nl + 1;
    }
    return doc;
}

IniDocument IniDocument::load(const std::filesystem::path& file) { return parse(readFile(file)); }

std::string IniDocument::text() const {
    std::string out = bom_;
    for (const Line& line : lines_) out += line.text + line.end;
    return out;
}

void IniDocument::save(const std::filesystem::path& file) const {
    std::ofstream out(file, std::ios::binary);
    if (!out) throw std::runtime_error("cannot write " + file.string());
    out << text();
    if (!out) throw std::runtime_error("cannot write " + file.string());
}

std::optional<size_t> IniDocument::findSection(std::string_view title, size_t from) const {
    std::string wanted = lower(std::string(title));
    for (size_t i = from; i < lines_.size(); ++i)
        if (lines_[i].kind == Kind::Section && lower(std::string(lines_[i].name())) == wanted) return i;
    return std::nullopt;
}

std::optional<size_t> IniDocument::findEntry(size_t section, std::string_view key) const {
    std::string wanted = lower(std::string(key));
    for (size_t i = section + 1; i < lines_.size() && lines_[i].kind != Kind::Section; ++i)
        if (lines_[i].kind == Kind::Entry && lower(std::string(lines_[i].name())) == wanted) return i;
    return std::nullopt;
}

std::optional<std::string> IniDocument::get(std::string_view section, std::string_view key) const {
    auto s = findSection(section);
    if (!s) return std::nullopt;
    auto e = findEntry(*s, key);
    if (!e) return std::nullopt;
    return std::string(lines_[*e].value());
}

void IniDocument::setValue(size_t index, std::string_view value) {
    if (index >= lines_.size() || lines_[index].kind != Kind::Entry)
        throw std::invalid_argument("not an entry: line " + std::to_string(index));
    if (value.find_first_of("\r\n") != std::string_view::npos)
        throw std::invalid_argument("a value can't hold a line end");
    Line& line = lines_[index];
    std::string written(value);
    // "key =" with no value yet gets "key = value".
    if (line.valueLength == 0 && !written.empty() && line.valueAt > 0 && line.text[line.valueAt - 1] == '=')
        written.insert(0, " ");
    line = parseLine(line.text.substr(0, line.valueAt) + written + line.text.substr(line.valueAt + line.valueLength),
                     line.end);
}

size_t IniDocument::set(std::string_view section, std::string_view key, std::string_view value) {
    if (value.find_first_of("\r\n") != std::string_view::npos)
        throw std::invalid_argument("a value can't hold a line end");
    std::string entry = std::string(key) + " = " + std::string(value);
    auto s = findSection(section);
    if (!s) {
        if (!lines_.empty() && lines_.back().kind != Kind::Blank) insert(lines_.size(), "");
        insert(lines_.size(), "[" + std::string(section) + "]");
        return insert(lines_.size(), entry);
    }
    if (auto e = findEntry(*s, key)) {
        setValue(*e, value);
        return *e;
    }
    size_t last = *s;
    for (size_t i = *s + 1; i < lines_.size() && lines_[i].kind != Kind::Section; ++i)
        if (lines_[i].kind == Kind::Entry || lines_[i].kind == Kind::Other) last = i;
    return insert(last + 1, entry);
}

void IniDocument::setText(size_t index, std::string_view text) {
    if (index >= lines_.size()) throw std::invalid_argument("no line " + std::to_string(index));
    if (text.find_first_of("\r\n") != std::string_view::npos)
        throw std::invalid_argument("a line can't hold a line end");
    lines_[index] = parseLine(std::string(text), lines_[index].end);
}

size_t IniDocument::insert(size_t at, std::string_view text) {
    if (at > lines_.size()) at = lines_.size();
    if (text.find_first_of("\r\n") != std::string_view::npos)
        throw std::invalid_argument("a line can't hold a line end");
    // The line before the new last one needs a line end of its own.
    if (at == lines_.size() && !lines_.empty() && lines_.back().end.empty()) {
        lines_.back().end = newline_;
        lines_.insert(lines_.begin() + static_cast<long>(at), parseLine(std::string(text), ""));
    } else {
        lines_.insert(lines_.begin() + static_cast<long>(at), parseLine(std::string(text), newline_));
    }
    return at;
}

void IniDocument::remove(size_t index) {
    if (index >= lines_.size()) return;
    // Removing the last line keeps the file's ending: without a line end, the new last line has none either.
    if (index + 1 == lines_.size() && index > 0 && lines_[index].end.empty()) lines_[index - 1].end.clear();
    lines_.erase(lines_.begin() + static_cast<long>(index));
}

}
