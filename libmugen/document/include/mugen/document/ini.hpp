// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace om {

// A DEF, CNS, CMD, AIR or other INI-like MUGEN file kept as written, for tools that edit and save it: text()
// gives back the file byte for byte, and an edit changes only what it edits, keeping comments, blank lines,
// spacing, case, line ends and order. Comments, sections and entries are found as parseIni finds them.
class IniDocument {
public:
    enum class Kind {
        Blank,    // nothing but spaces
        Comment,  // only a comment
        Section,  // [Title]
        Entry,    // key = value
        Other,    // any other text, such as an AIR element (0,0, 0,0, 5) or a CMD's command lines without =
    };

    struct Line {
        Kind kind = Kind::Blank;
        std::string text;     // as written, without its line end
        std::string end;      // "\n", "\r\n", or "" for a last line without one
        size_t nameAt = 0;    // a Section's title or an Entry's key, trimmed, in text
        size_t nameLength = 0;
        size_t valueAt = 0;  // an Entry's value, trimmed, without its comment
        size_t valueLength = 0;
        size_t contentAt = 0;  // the line without its comment, trimmed: what parseIni keeps of it
        size_t contentLength = 0;

        std::string_view content() const { return std::string_view(text).substr(contentAt, contentLength); }
        std::string_view name() const { return std::string_view(text).substr(nameAt, nameLength); }
        std::string_view value() const { return std::string_view(text).substr(valueAt, valueLength); }
    };

    static IniDocument parse(std::string_view text);
    static IniDocument load(const std::filesystem::path& file);  // throws when the file can't be read
    std::string text() const;
    void save(const std::filesystem::path& file) const;  // throws when the file can't be written

    const std::vector<Line>& lines() const { return lines_; }

    // Lookups compare titles and keys in lower case, as the engine does. Line numbers count from 0, and change
    // when lines are added or removed.
    std::optional<size_t> findSection(std::string_view title, size_t from = 0) const;
    std::optional<size_t> findEntry(size_t section, std::string_view key) const;  // up to the next section
    std::optional<std::string> get(std::string_view section, std::string_view key) const;  // first such section

    // Rewrites an entry's value only. Throws std::invalid_argument for a line that isn't an entry, or a value with
    // a line end in it.
    void setValue(size_t line, std::string_view value);
    // Sets the entry in the first section of that title. A new entry goes after the section's last entry or other
    // text, and a new section at the end of the file, after a blank line. Returns the entry's line.
    size_t set(std::string_view section, std::string_view key, std::string_view value);
    // Replaces a line's text, keeping its line end. Throws std::invalid_argument for text with a line end in it.
    void setText(size_t line, std::string_view text);
    // Adds a line of text before line at (lines().size() for the end), with the file's line end. Returns its line.
    size_t insert(size_t at, std::string_view text);
    void remove(size_t line);

private:
    std::string bom_;               // a UTF-8 byte order mark, kept but not part of the first line
    std::string newline_ = "\n";    // the first line end found, for added lines
    std::vector<Line> lines_;

    static Line parseLine(std::string text, std::string end);
};

}
