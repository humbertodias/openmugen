// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <mugen/document/ini.hpp>

namespace om {

// A CMD file's [Command] sections, kept as written for tools that edit and save them (see IniDocument), read as
// loadCommands reads them: name unquoted, and time and buffer.time the command's own or those of the [Defaults]
// before it. Edits change only the lines they edit.
class CommandsDocument {
public:
    struct Command {
        size_t line = 0;  // its [Command] header
        std::string name;
        std::string command;
        int time = 15;
        int buffer = 1;
        bool ownTime = false;  // time written in the command, not taken from [Defaults]
        bool ownBuffer = false;
    };
    struct Defaults {
        size_t line = 0;  // a [Defaults] header
        int time = 15;
        int buffer = 1;
    };

    static CommandsDocument parse(std::string_view text);
    static CommandsDocument load(const std::filesystem::path& file);  // throws when the file can't be read
    std::string text() const { return ini_.text(); }
    void save(const std::filesystem::path& file) const { ini_.save(file); }
    const IniDocument& ini() const { return ini_; }

    std::vector<Command> commands() const;
    std::vector<Defaults> defaults() const;

    // Sets a key of the [Command] or [Defaults] whose header is on line: the first such entry's value, or a new
    // entry after the section's last one. An empty value removes the entry, so that time and buffer.time go back to
    // the defaults. Throws std::invalid_argument for another line, or a value the game would read otherwise (with ';'
    // or a line end).
    void set(size_t header, std::string_view key, std::string_view value);
    // Adds [Command] with name (quoted) and command after the last command, or at the end of the file without one.
    // Returns its header line.
    size_t addCommand(std::string_view name, std::string_view command);
    // Removes a [Command] and its lines, up to its last entry or other text: comments and blank lines after it stay.
    void removeCommand(size_t line);

private:
    IniDocument ini_;
    size_t lastContent(size_t header) const;
    std::optional<size_t> entry(size_t header, std::string_view key) const;
    bool isSection(size_t line, std::string_view title) const;
};

}
