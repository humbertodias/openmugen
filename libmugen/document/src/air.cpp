// SPDX-License-Identifier: MIT

#include <mugen/document/air.hpp>

#include <algorithm>
#include <cctype>
#include <cmath>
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

size_t AirDocument::addAction(int number, std::optional<size_t> before) {
    std::string title = "[Begin Action " + std::to_string(number) + "]";
    if (before) {
        int other = 0;
        if (*before >= ini_.lines().size() || !actionTitle(ini_.lines()[*before], other))
            throw std::invalid_argument("not an action: line " + std::to_string(*before));
        size_t at = *before;
        while (at > 0 && ini_.lines()[at - 1].kind == Kind::Comment) --at;
        ini_.insert(at, "");
        return ini_.insert(at, title);
    }
    if (!ini_.lines().empty() && ini_.lines().back().kind != Kind::Blank) ini_.insert(ini_.lines().size(), "");
    return ini_.insert(ini_.lines().size(), title);
}

void AirDocument::removeAction(size_t line) {
    int number = 0;
    if (line >= ini_.lines().size() || !actionTitle(ini_.lines()[line], number))
        throw std::invalid_argument("not an action: line " + std::to_string(line));
    for (size_t i = lastContent(line) + 1; i-- > line;) ini_.remove(i);
    // No two blank lines, nor a blank line at the end, where the action was: as addAction found the file.
    const auto& lines = ini_.lines();
    if (line > 0 && lines[line - 1].kind == Kind::Blank && (line == lines.size() || lines[line].kind == Kind::Blank))
        ini_.remove(line - 1);
    // Nor one at the start, where an action added before the first one was.
    else if (line == 0 && !lines.empty() && lines[0].kind == Kind::Blank) ini_.remove(0);
}

size_t AirDocument::addElement(size_t actionLine, std::string_view text) {
    int number = 0;
    if (actionLine >= ini_.lines().size() || !actionTitle(ini_.lines()[actionLine], number))
        throw std::invalid_argument("not an action: line " + std::to_string(actionLine));
    return ini_.insert(lastContent(actionLine) + 1, text);
}

size_t AirDocument::insertElement(size_t elementLine, std::string_view text) {
    std::vector<Action> all = actions();
    const Action* action = actionOf(elementLine, all);
    if (!action ||
        std::find(action->elementLines.begin(), action->elementLines.end(), elementLine) == action->elementLines.end())
        throw std::invalid_argument("not an element: line " + std::to_string(elementLine));
    return ini_.insert(elementLine + 1, text);
}

void AirDocument::removeElement(size_t line) {
    bool element = false;
    for (const Action& a : actions())
        element = element || std::find(a.elementLines.begin(), a.elementLines.end(), line) != a.elementLines.end();
    if (!element) throw std::invalid_argument("not an element: line " + std::to_string(line));
    std::vector<size_t> gone = withOwnBoxes(line);
    for (auto it = gone.rbegin(); it != gone.rend(); ++it) ini_.remove(*it);
}

std::vector<size_t> AirDocument::withOwnBoxes(size_t line) const {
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
    return gone;
}

size_t AirDocument::moveElement(size_t line, bool down) {
    std::vector<Action> all = actions();
    const Action* action = actionOf(line, all);
    auto at = action ? std::find(action->elementLines.begin(), action->elementLines.end(), line)
                     : std::vector<size_t>::const_iterator();
    if (!action || at == action->elementLines.end())
        throw std::invalid_argument("not an element: line " + std::to_string(line));
    size_t element = static_cast<size_t>(at - action->elementLines.begin());
    if (down ? element + 1 >= action->elementLines.size() : element == 0)
        throw std::invalid_argument("no element to swap with");
    size_t other = down ? element + 1 : element - 1;
    Animation expected = action->animation;
    std::swap(expected.frames[element], expected.frames[other]);
    size_t actionLine = action->line;

    // Its lines go right after the next element, or right before the previous one's own boxes: past default
    // blocks and other text before that one, which stay where they apply.
    std::vector<size_t> unit = withOwnBoxes(line);
    size_t target = down ? action->elementLines[other] + 1 : withOwnBoxes(action->elementLines[other]).front();
    std::vector<std::string> texts;
    for (size_t i : unit) texts.push_back(ini_.lines()[i].text);
    IniDocument before = ini_;
    for (auto it = unit.rbegin(); it != unit.rend(); ++it) {
        ini_.remove(*it);
        if (*it < target) --target;
    }
    for (size_t i = 0; i < texts.size(); ++i) ini_.insert(target + i, texts[i]);

    for (const Action& a : actions())
        if (a.line == actionLine && a.animation == expected) return target + texts.size() - 1;
    ini_ = std::move(before);
    throw std::invalid_argument("swapping these elements would change which default boxes or loop apply");
}

// The action a line is in, from all its actions.
const AirDocument::Action* AirDocument::actionOf(size_t line, std::vector<Action>& all) const {
    const Action* found = nullptr;
    for (const Action& a : all)
        if (a.line < line) found = &a;
    if (!found) return nullptr;
    for (size_t i = found->line + 1; i < line; ++i)
        if (ini_.lines()[i].kind == Kind::Section) return nullptr;
    return found;
}

// The blocks of an action and which ones each element takes, following parseAction: a header starts a block and
// the box lines after it go to it, a default block stays in effect across elements, and an element's own block,
// written since the element before, is used by that element only (boxes written after it, before another header,
// go nowhere).
AirDocument::Scan AirDocument::scan(const Action& action) const {
    Scan out;
    const auto& lines = ini_.lines();
    int defaults[2] = {-1, -1};  // attack, body
    int own[2] = {-1, -1};
    int target = -1;
    bool deadTarget = false;
    size_t next = 0;  // in action.elementLines
    for (size_t i = action.line + 1; i < lines.size() && lines[i].kind != Kind::Section; ++i) {
        if (next < action.elementLines.size() && action.elementLines[next] == i) {
            out.uses[i] = {own[0] >= 0 ? own[0] : defaults[0], own[1] >= 0 ? own[1] : defaults[1]};
            own[0] = own[1] = -1;
            if (target >= 0 && !out.blocks[target].isDefault) deadTarget = true;
            ++next;
            continue;
        }
        if (!clsn(lines[i])) continue;
        if (lines[i].kind == Kind::Entry) {
            if (target >= 0 && !deadTarget) out.blocks[target].boxes.push_back(i);
            continue;
        }
        std::string key = lower(std::string(lines[i].content()));
        BoxBlock block;
        block.attack = key.size() > 4 && key[4] == '1';
        block.isDefault = key.find("default") != std::string::npos;
        block.header = i;
        out.blocks.push_back(block);
        target = static_cast<int>(out.blocks.size()) - 1;
        deadTarget = false;
        int kind = block.attack ? 0 : 1;
        (block.isDefault ? defaults : own)[kind] = target;
    }
    return out;
}

std::vector<AirDocument::BoxBlock> AirDocument::boxBlocks(size_t elementLine) const {
    std::vector<Action> all = actions();
    const Action* action = actionOf(elementLine, all);
    if (!action) return {};
    Scan found = scan(*action);
    auto it = found.uses.find(elementLine);
    if (it == found.uses.end()) return {};
    std::vector<BoxBlock> out;
    for (int index : {it->second.first, it->second.second}) {
        if (index < 0) continue;
        // The engine copies a block's boxes when it reads the element: those written after it are for later ones.
        BoxBlock block = found.blocks[index];
        std::erase_if(block.boxes, [&](size_t line) { return line > elementLine; });
        out.push_back(std::move(block));
    }
    return out;
}

void AirDocument::setBox(size_t boxLine, const Box& box) {
    if (boxLine >= ini_.lines().size() || ini_.lines()[boxLine].kind != Kind::Entry || !clsn(ini_.lines()[boxLine]))
        throw std::invalid_argument("not a box: line " + std::to_string(boxLine));
    const double corners[] = {box.x1, box.y1, box.x2, box.y2};
    for (size_t i = 0; i < 4; ++i) setField(boxLine, i, std::to_string(std::lround(corners[i])));
}

// Rewrites the number after the colon of a ClsnN: header.
void AirDocument::setCount(size_t header, size_t count) {
    const IniDocument::Line& line = ini_.lines()[header];
    size_t colon = line.text.find(':', line.contentAt);
    size_t end = line.contentAt + line.contentLength;
    if (colon == std::string::npos || colon >= end) return;
    size_t at = colon + 1;
    while (at < end && std::isspace(static_cast<unsigned char>(line.text[at]))) ++at;
    std::string text = line.text;
    text.replace(at, end - at, std::to_string(count));
    if (at == colon + 1) text.insert(at, " ");
    ini_.setText(header, text);
}

size_t AirDocument::addBox(size_t elementLine, bool attack, const Box& box) {
    std::vector<Action> all = actions();
    const Action* action = actionOf(elementLine, all);
    if (!action) throw std::invalid_argument("not an element: line " + std::to_string(elementLine));
    Scan found = scan(*action);
    auto it = found.uses.find(elementLine);
    if (it == found.uses.end()) throw std::invalid_argument("not an element: line " + std::to_string(elementLine));
    char kind = attack ? '1' : '2';
    auto boxText = [&](const std::string& indent, size_t index) {
        return indent + "Clsn" + kind + "[" + std::to_string(index) + "] = " + std::to_string(std::lround(box.x1)) +
               ", " + std::to_string(std::lround(box.y1)) + ", " + std::to_string(std::lround(box.x2)) + ", " +
               std::to_string(std::lround(box.y2));
    };
    int index = attack ? it->second.first : it->second.second;
    if (index < 0) {
        // A block of its own, right before the element.
        ini_.insert(elementLine, std::string("Clsn") + kind + ": 1");
        return ini_.insert(elementLine + 1, boxText(" ", 0));
    }
    const BoxBlock& block = found.blocks[index];
    // After the block's last box written before the element, so that it has it too.
    size_t after = block.header;
    for (size_t line : block.boxes)
        if (line < elementLine) after = line;
    std::string indent =
        after == block.header ? " " : ini_.lines()[after].text.substr(0, ini_.lines()[after].contentAt);
    size_t added = ini_.insert(after + 1, boxText(indent, block.boxes.size()));
    setCount(block.header, block.boxes.size() + 1);
    return added;
}

size_t AirDocument::ownBoxes(size_t elementLine, bool attack) {
    for (const BoxBlock& block : boxBlocks(elementLine)) {
        if (block.attack != attack || !block.isDefault) continue;
        char kind = attack ? '1' : '2';
        // Each box as written, with its indent and value, under a key of the new block.
        std::vector<std::string> boxes;
        for (size_t i = 0; i < block.boxes.size(); ++i) {
            const IniDocument::Line& line = ini_.lines()[block.boxes[i]];
            boxes.push_back(line.text.substr(0, line.contentAt) + "Clsn" + kind + "[" + std::to_string(i) +
                            "] = " + std::string(line.value()));
        }
        size_t header = ini_.insert(elementLine, std::string("Clsn") + kind + ": " + std::to_string(boxes.size()));
        for (size_t i = 0; i < boxes.size(); ++i) ini_.insert(header + 1 + i, boxes[i]);
        return header;
    }
    throw std::invalid_argument("no default boxes of that kind for the element on line " + std::to_string(elementLine));
}

void AirDocument::removeBox(size_t boxLine) {
    std::vector<Action> all = actions();
    const Action* action = actionOf(boxLine, all);
    if (!action) throw std::invalid_argument("not a box: line " + std::to_string(boxLine));
    Scan found = scan(*action);
    for (const BoxBlock& block : found.blocks) {
        auto at = std::find(block.boxes.begin(), block.boxes.end(), boxLine);
        if (at == block.boxes.end()) continue;
        // The boxes after it take the index before theirs: ClsnN[i] keeps its key, with i one less.
        for (auto later = at + 1; later != block.boxes.end(); ++later) {
            const IniDocument::Line& line = ini_.lines()[*later];
            size_t open = line.text.find('[', line.nameAt);
            size_t close = line.text.find(']', line.nameAt);
            if (open == std::string::npos || close == std::string::npos || close > line.nameAt + line.nameLength)
                continue;
            std::string text = line.text;
            text.replace(open + 1, close - open - 1, std::to_string(later - block.boxes.begin() - 1));
            ini_.setText(*later, text);
        }
        ini_.remove(boxLine);
        if (block.boxes.size() == 1) ini_.remove(block.header);
        else setCount(block.header, block.boxes.size() - 1);
        return;
    }
    throw std::invalid_argument("not an element's box: line " + std::to_string(boxLine));
}

}
