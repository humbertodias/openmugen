// SPDX-License-Identifier: MIT

#pragma once

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <mugen/formats/integer.hpp>

namespace om {

inline std::string trim(const std::string& s) {
    size_t a = 0;
    size_t b = s.size();
    while (a < b && std::isspace(static_cast<unsigned char>(s[a]))) ++a;
    while (b > a && std::isspace(static_cast<unsigned char>(s[b - 1]))) --b;
    return s.substr(a, b - a);
}

inline std::string lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

inline std::string unquote(const std::string& s) {
    if (s.size() >= 2 && s.front() == '"' && s.back() == '"') return s.substr(1, s.size() - 2);
    return s;
}

inline std::vector<std::string> splitList(const std::string& s) {
    std::vector<std::string> out;
    std::string current;
    int depth = 0;
    bool quoted = false;
    for (char c : s) {
        if (c == '"') quoted = !quoted;
        if (!quoted && (c == '(' || c == '[')) ++depth;
        if (!quoted && (c == ')' || c == ']')) --depth;
        if (c == ',' && depth <= 0 && !quoted) {
            out.push_back(trim(current));
            current.clear();
        } else {
            current += c;
        }
    }
    out.push_back(trim(current));
    return out;
}

inline double numberAt(const std::vector<std::string>& list, size_t index, double fallback) {
    if (index >= list.size() || list[index].empty()) return fallback;
    return std::strtod(list[index].c_str(), nullptr);
}

// Where a section or an entry's value is in its file: 1 for the first line and the first character.
struct Place {
    int line = 0;
    int column = 0;
};

struct Section {
    std::string title;
    std::vector<std::pair<std::string, std::string>> entries;
    std::vector<std::string> lines;
    Place place;               // its [header], or the file's start for the lines before the first header
    std::vector<Place> places;  // each entry's value, as entries
    std::vector<Place> linePlaces;  // each of lines: its first character

    std::string get(const std::string& key, const std::string& fallback = "") const {
        for (const auto& e : entries)
            if (e.first == key) return e.second;
        return fallback;
    }
    bool has(const std::string& key) const {
        for (const auto& e : entries)
            if (e.first == key) return true;
        return false;
    }
};

inline std::string readFile(const std::filesystem::path& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) throw std::runtime_error("cannot open " + path.string());
    std::ostringstream out;
    out << in.rdbuf();
    return out.str();
}

inline std::string stripLine(const std::string& line) {
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"') quoted = !quoted;
        if (line[i] == ';' && !quoted) return trim(line.substr(0, i));
    }
    return trim(line);
}

inline std::vector<Section> parseIniText(const std::string& text) {
    std::istringstream in(text);
    std::vector<Section> sections;
    std::string raw;
    int number = 0;
    while (std::getline(in, raw)) {
        ++number;
        std::string line = stripLine(raw);
        if (line.empty()) continue;
        // Columns count bytes in the line as written: stripLine only takes spaces from its start.
        int indent = static_cast<int>(raw.find_first_not_of(" \t\r\v\f"));
        if (line.front() == '[') {
            size_t end = line.find(']');
            Section section;
            section.title = lower(trim(line.substr(1, end == std::string::npos ? end : end - 1)));
            section.place = {number, indent + 1};
            sections.push_back(std::move(section));
            continue;
        }
        if (sections.empty()) sections.push_back(Section{"", {}, {}, {1, 1}, {}, {}});
        sections.back().lines.push_back(line);
        sections.back().linePlaces.push_back({number, indent + 1});
        size_t eq = line.find('=');
        if (eq != std::string::npos) {
            size_t value = line.find_first_not_of(" \t\r\v\f", eq + 1);
            if (value == std::string::npos) value = line.size();
            sections.back().entries.emplace_back(lower(trim(line.substr(0, eq))), trim(line.substr(eq + 1)));
            sections.back().places.push_back({number, indent + static_cast<int>(value) + 1});
        }
    }
    return sections;
}

inline std::vector<Section> parseIni(const std::filesystem::path& path) { return parseIniText(readFile(path)); }

inline std::filesystem::path resolveFile(const std::filesystem::path& base, std::string name) {
    std::replace(name.begin(), name.end(), '\\', '/');
    std::filesystem::path direct = base / name;
    if (std::filesystem::exists(direct)) return direct;
    std::string wanted = lower(std::filesystem::path(name).filename().string());
    std::filesystem::path folder = direct.parent_path();
    if (std::filesystem::is_directory(folder))
        for (const auto& item : std::filesystem::directory_iterator(folder))
            if (lower(item.path().filename().string()) == wanted) return item.path();
    return direct;
}

}
