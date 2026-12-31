// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include <mugen/document/ini.hpp>
#include <mugen/formats/formats.hpp>

namespace om {

// An AIR file, or the [Begin Action n] of a DEF, kept as written for tools that edit and save it (see IniDocument).
// Actions are read by parseAction, as the engine reads them, and edits change only what they edit.
class AirDocument {
public:
    // The fields of an element: group, number, x, y, time, flip, blending, x scale, y scale, angle.
    enum Field : size_t { Group, Number, X, Y, Time, Flip, Blend, ScaleX, ScaleY, Angle };

    struct Action {
        int number = 0;
        size_t line = 0;                   // its [Begin Action n]
        Animation animation;               // as the engine reads it
        std::vector<size_t> elementLines;  // the line of each of animation.frames
    };

    static AirDocument parse(std::string_view text);
    static AirDocument load(const std::filesystem::path& file);  // throws when the file can't be read
    std::string text() const { return ini_.text(); }
    void save(const std::filesystem::path& file) const { ini_.save(file); }

    const IniDocument& ini() const { return ini_; }
    IniDocument& ini() { return ini_; }

    // Every [Begin Action n] in the file's order, those without elements and repeated numbers included.
    std::vector<Action> actions() const;
    std::optional<Action> action(int number) const;  // the first of that number, the one the engine plays
    std::map<int, Animation> animations() const;     // what loadAnimations gives for the same file

    // The comma separated fields of an element, or of a Clsn box's value, trimmed. Empty for other lines.
    std::vector<std::string> fields(size_t line) const;
    // Sets a field, keeping the rest of the line as written; fields missing before it are added empty, which the
    // engine reads as their default. Throws std::invalid_argument for a line without fields, or text holding what
    // would split or end the field: , ; " ( ) [ ] or a line end.
    void setField(size_t line, size_t field, std::string_view text);

    // Adds [Begin Action number] at the end of the file, after a blank line. Returns its line.
    size_t addAction(int number);
    // Removes an action's [Begin Action n] and its lines, up to its last element or other text: comments and blank
    // lines after it stay, as they usually belong to the next action.
    void removeAction(size_t line);
    // Adds an element (such as "0,0, 0,0, 5") after the action's last element or other text. Returns its line.
    size_t addElement(size_t actionLine, std::string_view text);
    // Removes an element and the Clsn boxes written just before it for it alone; default boxes stay.
    void removeElement(size_t line);

private:
    IniDocument ini_;

    // Where a line's fields are in its text: an Entry's value, or an Other line's content.
    bool region(size_t line, size_t& at, size_t& length) const;
    std::vector<std::pair<size_t, size_t>> spans(size_t line) const;
    size_t lastContent(size_t actionLine) const;
};

}
