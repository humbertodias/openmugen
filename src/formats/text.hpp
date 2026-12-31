// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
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

#include "integer.hpp"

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

struct Section {
    std::string title;
    std::vector<std::pair<std::string, std::string>> entries;
    std::vector<std::string> lines;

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

inline std::vector<Section> parseIni(const std::filesystem::path& path) {
    std::istringstream in(readFile(path));
    std::vector<Section> sections;
    std::string raw;
    while (std::getline(in, raw)) {
        std::string line = stripLine(raw);
        if (line.empty()) continue;
        if (line.front() == '[') {
            size_t end = line.find(']');
            sections.push_back({lower(trim(line.substr(1, end == std::string::npos ? end : end - 1))), {}, {}});
            continue;
        }
        if (sections.empty()) sections.push_back({"", {}, {}});
        sections.back().lines.push_back(line);
        size_t eq = line.find('=');
        if (eq != std::string::npos)
            sections.back().entries.emplace_back(lower(trim(line.substr(0, eq))), trim(line.substr(eq + 1)));
    }
    return sections;
}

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
