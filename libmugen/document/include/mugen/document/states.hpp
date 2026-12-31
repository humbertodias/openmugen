// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <mugen/document/ini.hpp>

namespace om {

// A CNS, ST or CMD file's states, kept as written for tools that edit and save them (see IniDocument): each
// [Statedef n] and the [State ...] controllers after it, found as Character::loadStates finds them. Values are
// edited through ini().setValue; edits here add, remove and move controllers and entries, changing only those lines.
class StatesDocument {
public:
    struct Controller {
        size_t line = 0;            // its [State ...] header
        std::string type;           // its type entry's value, in lower case; empty without one (the engine skips it)
        std::vector<size_t> entries;  // its key = value lines, in order
    };
    struct State {
        int number = 0;
        size_t line = 0;              // its [Statedef n] header
        std::vector<size_t> entries;  // the statedef's own key = value lines
        std::vector<Controller> controllers;
    };

    static StatesDocument parse(std::string_view text);
    static StatesDocument load(const std::filesystem::path& file);  // throws when the file can't be read
    std::string text() const { return ini_.text(); }
    void save(const std::filesystem::path& file) const { ini_.save(file); }
    const IniDocument& ini() const { return ini_; }
    IniDocument& ini() { return ini_; }

    // In the file's order, one for each [Statedef] section: a number written twice in a file is listed twice, though
    // the engine merges them (the first's parameters, both's controllers).
    std::vector<State> states() const;

    // Adds a controller after the statedef or controller whose header is on line after (at the start of the state,
    // or right after that controller): [State n, label], then type = type and trigger1 = 1. Returns its header line.
    // Throws std::invalid_argument when after isn't such a header.
    size_t addController(size_t after, std::string_view type, std::string_view label);
    // Removes a controller's header and lines, up to its last entry or other text: comments and blank lines after it
    // stay, as they usually belong to the next one.
    void removeController(size_t line);
    // Swaps a controller with the next one (down) or the one before in its state, each with the comments right above
    // its header; what lies between them stays. Returns its new header line. Throws std::invalid_argument when there
    // is none to swap with.
    size_t moveController(size_t line, bool down);
    // Adds key = value after the last entry or other text of the statedef or controller whose header is on line.
    size_t addEntry(size_t header, std::string_view key, std::string_view value);
    // Removes a key = value line of a statedef or controller.
    void removeEntry(size_t line);

private:
    IniDocument ini_;
    size_t lastContent(size_t header) const;
    size_t blockStart(size_t header) const;  // the first of the comments right above it, or itself
    bool isHeader(size_t line) const;
};

}
