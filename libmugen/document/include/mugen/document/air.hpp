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

    // A ClsnN: or ClsnNDefault: line and the box lines that follow it.
    struct BoxBlock {
        bool attack = false;     // Clsn1; otherwise Clsn2, the body
        bool isDefault = false;  // ClsnNDefault: shared by every later element without boxes of its own
        size_t header = 0;
        std::vector<size_t> boxes;  // in the order the engine reads them, as Frame::attack and Frame::body
    };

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

    // Adds [Begin Action number] at the end of the file, after a blank line, or before the action whose header is
    // on line before: above the comments right over its header, which belong to it, and followed by a blank line.
    // Returns its line. Throws std::invalid_argument when before isn't an action's header.
    size_t addAction(int number, std::optional<size_t> before = std::nullopt);
    // Removes an action's [Begin Action n] and its lines, up to its last element or other text: comments and blank
    // lines after it stay, as they usually belong to the next action, but two blank lines in a row, or one at the
    // start or end of the file, become one and none, so that adding an action and removing it gives back the file.
    void removeAction(size_t line);
    // Adds an element (such as "0,0, 0,0, 5") after the action's last element or other text. Returns its line.
    size_t addElement(size_t actionLine, std::string_view text);
    // Adds an element (such as "0,0, 0,0, 5") right after another one. Returns its line.
    size_t insertElement(size_t elementLine, std::string_view text);
    // Removes an element and the Clsn boxes written just before it for it alone; default boxes stay.
    void removeElement(size_t line);

    // The blocks an element takes its boxes from, as the engine does: for each kind, its own block if one is
    // written since the element before, otherwise the default one in effect, with the boxes written before the
    // element (the engine copies them then). Empty when it has none.
    std::vector<BoxBlock> boxBlocks(size_t elementLine) const;
    // Writes a box's corners, rounded, keeping the line's key and spacing.
    void setBox(size_t boxLine, const Box& box);
    // Adds a box to the block the element takes that kind from (so to every element sharing a default one), or
    // to a new block of its own written just before it, keeping the block's count right. Returns its line.
    size_t addBox(size_t elementLine, bool attack, const Box& box);
    // Copies the default boxes an element takes of that kind into a block of its own, written just before it, so
    // that they can be edited for it alone; the element's boxes stay the same. Returns the new block's header line.
    // Throws std::invalid_argument when the element takes no default block of that kind.
    size_t ownBoxes(size_t elementLine, bool attack);
    // Swaps an element with the next one (down) or the one before, each with its own boxes, so that the game plays
    // the two frames the other way round. Returns the element's new line. Throws std::invalid_argument when there is
    // no element there to swap with, or when the swap would change more than their order: default boxes or a
    // Loopstart between them would then apply to other elements; the document is left as it was.
    size_t moveElement(size_t elementLine, bool down);
    // Removes a box, renumbering the block's other boxes and keeping its count right; a block left empty goes.
    // Throws std::invalid_argument for a line that is no element's box.
    void removeBox(size_t boxLine);

private:
    IniDocument ini_;

    // Where a line's fields are in its text: an Entry's value, or an Other line's content.
    bool region(size_t line, size_t& at, size_t& length) const;
    std::vector<std::pair<size_t, size_t>> spans(size_t line) const;
    size_t lastContent(size_t actionLine) const;
    std::vector<size_t> withOwnBoxes(size_t elementLine) const;  // its own Clsn lines before it, and it
    struct Scan {
        std::vector<BoxBlock> blocks;
        std::map<size_t, std::pair<int, int>> uses;  // element line: its attack and body blocks, or -1
    };
    Scan scan(const Action& action) const;
    const Action* actionOf(size_t line, std::vector<Action>& all) const;
    void setCount(size_t header, size_t count);
};

}
