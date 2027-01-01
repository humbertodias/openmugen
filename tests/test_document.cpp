// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <map>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <mugen/document/air.hpp>
#include <mugen/document/commands.hpp>
#include <mugen/document/constants.hpp>
#include <mugen/document/ini.hpp>
#include <mugen/document/stage.hpp>
#include <mugen/document/states.hpp>
#include <mugen/formats/formats.hpp>
#include <mugen/formats/text.hpp>
#include <mugen/game/character.hpp>
#include <mugen/game/stage.hpp>
#include "char_sheet.hpp"
#include "harness.hpp"

namespace {

using Kind = om::IniDocument::Kind;

bool throws(auto&& f) {
    try {
        f();
    } catch (const std::invalid_argument&) {
        return true;
    }
    return false;
}

// Whether the document finds the sections, entries and lines parseIni finds.
bool sameAsEngine(const om::IniDocument& doc, const std::vector<om::Section>& sections) {
    std::vector<om::Section> found;
    // Where the engine says each header and value is: the document's own line and offset, from 1.
    auto place = [&](size_t index, size_t at) {
        return om::Place{static_cast<int>(index) + 1, static_cast<int>(at) + 1};
    };
    for (size_t index = 0; index < doc.lines().size(); ++index) {
        const auto& line = doc.lines()[index];
        if (line.kind == Kind::Section) {
            found.push_back({om::lower(std::string(line.name())), {}, {}, place(index, line.contentAt), {}, {}});
            continue;
        }
        if (line.kind != Kind::Entry && line.kind != Kind::Other) continue;
        if (found.empty()) found.push_back({"", {}, {}, {1, 1}, {}, {}});
        found.back().lines.push_back(std::string(line.content()));
        found.back().linePlaces.push_back(place(index, line.contentAt));
        if (line.kind == Kind::Entry) {
            found.back().entries.emplace_back(om::lower(std::string(line.name())), std::string(line.value()));
            found.back().places.push_back(place(index, line.valueAt));
        }
    }
    auto same = [](const std::vector<om::Place>& a, const std::vector<om::Place>& b) {
        return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const om::Place& x, const om::Place& y) {
            return x.line == y.line && x.column == y.column;
        });
    };
    if (found.size() != sections.size()) return false;
    for (size_t i = 0; i < found.size(); ++i)
        if (found[i].title != sections[i].title || found[i].entries != sections[i].entries ||
            found[i].lines != sections[i].lines || found[i].place.line != sections[i].place.line ||
            found[i].place.column != sections[i].place.column || !same(found[i].places, sections[i].places) ||
            !same(found[i].linePlaces, sections[i].linePlaces))
            return false;
    return true;
}

// The boxes written on a block's lines, as the engine reads a box line.
std::vector<om::Box> boxesOf(const om::AirDocument& doc, const om::AirDocument::BoxBlock& block) {
    std::vector<om::Box> out;
    for (size_t line : block.boxes) {
        auto f = doc.fields(line);
        auto at = [&](size_t i) { return i < f.size() && !f[i].empty() ? std::strtod(f[i].c_str(), nullptr) : 0.0; };
        double a = at(0), b = at(1), c = at(2), d = at(3);
        out.push_back({std::min(a, c), std::min(b, d), std::max(a, c), std::max(b, d)});
    }
    return out;
}

// Whether every element's box blocks hold the boxes the engine gives it.
bool blocksAgree(const om::AirDocument& doc) {
    for (const auto& action : doc.actions())
        for (size_t e = 0; e < action.elementLines.size(); ++e) {
            std::vector<om::Box> attack, body;
            for (const auto& block : doc.boxBlocks(action.elementLines[e]))
                (block.attack ? attack : body) = boxesOf(doc, block);
            if (attack != action.animation.frames[e].attack || body != action.animation.frames[e].body) return false;
        }
    return true;
}

}

// The INI document: files given back byte for byte, read as the engine reads them, and edits that change only
// what they edit.
OM_TEST(documents) {
    const std::set<std::string> texts = {".def", ".cns", ".cmd", ".air", ".st", ".cfg", ".txt"};
    int files = 0;
    bool same = true;
    bool agree = true;
    for (const char* folder : {"data", "tests"})
        for (const auto& item : std::filesystem::recursive_directory_iterator(folder)) {
            if (!item.is_regular_file() || !texts.count(om::lower(item.path().extension().string()))) continue;
            ++files;
            std::string bytes = om::readFile(item.path());
            om::IniDocument doc = om::IniDocument::parse(bytes);
            if (doc.text() != bytes) {
                same = false;
                std::printf("     changed: %s\n", item.path().generic_string().c_str());
            }
            if (!sameAsEngine(doc, om::parseIni(item.path()))) {
                agree = false;
                std::printf("     read otherwise: %s\n", item.path().generic_string().c_str());
            }
        }
    check(files >= 10, "documents found the data's text files");
    check(same, "documents give back every file byte for byte");
    check(agree, "documents read every file as parseIni does");

    const std::string mixed = "\xEF\xBB\xBF; top\r\n[Info]\r\nname = \"K;F\" ; c\n\n  [Data] \r\nlife=1000\r\nlast";
    om::IniDocument doc = om::IniDocument::parse(mixed);
    check(doc.text() == mixed, "documents keep a byte order mark, mixed line ends and no final line end");
    check(doc.lines()[0].kind == Kind::Comment && doc.lines()[1].kind == Kind::Section &&
              doc.lines()[3].kind == Kind::Blank && doc.lines()[6].kind == Kind::Other,
          "documents tell comments, sections, blank lines and other text apart");
    check(doc.get("INFO", "Name") == "\"K;F\"" && doc.get("data", "life") == "1000" && !doc.get("data", "none"),
          "documents find values with sections and keys in any case, a ; in quotes kept");

    doc = om::IniDocument::parse("[Data]\n  Life   =  1000   ; hit points\r\nname =\n");
    doc.setValue(1, "900");
    doc.setValue(2, "KFM");
    check(doc.text() == "[Data]\n  Life   =  900   ; hit points\r\nname = KFM\n",
          "documents change a value only, keeping spacing, comment and line end");
    check(throws([&] { doc.setValue(0, "x"); }) && throws([&] { doc.setValue(1, "a\nb"); }),
          "documents refuse a value for a line that isn't an entry, or with a line end");

    doc = om::IniDocument::parse("[Size]\nxscale = 1\n\n; Velocity\n[Velocity]\nwalk.fwd = 2.4\n[Other]\nx = 1");
    check(doc.set("size", "Yscale", "1") == 2, "documents add an entry after the section's last one");
    doc.set("velocity", "walk.fwd", "3");
    doc.set("Movement", "yaccel", ".44");
    check(doc.text() ==
              "[Size]\nxscale = 1\nYscale = 1\n\n; Velocity\n[Velocity]\nwalk.fwd = 3\n[Other]\nx = 1\n"
              "\n[Movement]\nyaccel = .44",
          "documents set entries and add sections, keeping the file's ending");
    doc.remove(doc.lines().size() - 1);
    check(doc.text() ==
              "[Size]\nxscale = 1\nYscale = 1\n\n; Velocity\n[Velocity]\nwalk.fwd = 3\n[Other]\nx = 1\n"
              "\n[Movement]",
          "documents remove a line, keeping the file's ending");

    // What a tool saves, the engine reads.
    std::filesystem::path file = std::filesystem::temp_directory_path() / "om_document.def";
    doc = om::IniDocument::load("data/chars/kfm/kfm.def");
    doc.set("Info", "displayname", "\"Kung Fu Woman\"");
    doc.save(file);
    bool read = false;
    for (const om::Section& s : om::parseIni(file))
        if (s.title == "info") read = s.get("displayname") == "\"Kung Fu Woman\"";
    check(read, "documents save a file the engine reads");
    std::filesystem::remove(file);
}

// The AIR document: actions read as the engine reads them, and element and box edits.
OM_TEST(air_documents) {
    int files = 0;
    bool same = true;
    bool blocks = true;
    bool moves = true;
    bool inserts = true;
    int swapped = 0, refusedMoves = 0;
    for (const char* folder : {"data", "tests"})
        for (const auto& item : std::filesystem::recursive_directory_iterator(folder)) {
            std::string extension = om::lower(item.path().extension().string());
            if (!item.is_regular_file() || (extension != ".air" && extension != ".def")) continue;
            ++files;
            om::AirDocument doc = om::AirDocument::load(item.path());
            if (!blocksAgree(doc)) {
                blocks = false;
                std::printf("     boxes otherwise: %s\n", item.path().generic_string().c_str());
            }
            // Every element moved down: the engine then plays the two frames the other way round, or the document
            // refuses and stays as it was.
            for (const auto& action : doc.actions())
                for (size_t e = 0; e + 1 < action.elementLines.size(); ++e) {
                    om::AirDocument moved = doc;
                    om::Animation expected = action.animation;
                    std::swap(expected.frames[e], expected.frames[e + 1]);
                    bool refused = throws([&] { moved.moveElement(action.elementLines[e], true); });
                    refused ? ++refusedMoves : ++swapped;
                    // The frames hold their boxes: the same frames, swapped, are the same boxes on each.
                    bool fine = refused ? moved.text() == doc.text() : [&] {
                        for (const auto& a : moved.actions())
                            if (a.line == action.line) return a.animation == expected;
                        return false;
                    }();
                    if (!fine) {
                        moves = false;
                        std::printf("     moved otherwise: %s action %d element %zu\n",
                                    item.path().generic_string().c_str(), action.number, e);
                    }
                }
            // A new action before each one: the others read the same, and removing it gives back the file.
            const auto read = doc.animations();
            for (const auto& action : doc.actions()) {
                om::AirDocument added = doc;
                size_t line = added.addAction(987654321, action.line);
                added.addElement(line, "0,0, 0,0, -1");
                auto now = added.animations();
                bool fine = line < action.line + 2 && now.erase(987654321) == 1 && now == read &&
                            added.action(action.number)->line > line;
                added.removeAction(line);
                if (!fine || added.text() != doc.text()) {
                    inserts = false;
                    std::printf("     added otherwise before: %s action %d\n", item.path().generic_string().c_str(),
                                action.number);
                }
            }
            if (doc.animations() != om::loadAnimations(item.path())) {
                same = false;
                std::printf("     read otherwise: %s\n", item.path().generic_string().c_str());
            }
        }
    check(files >= 5, "air documents found the data's AIR and DEF files");
    check(same, "air documents read every action as loadAnimations does");
    check(blocks, "air documents give every element the box blocks the engine reads its boxes from");
    check(moves && swapped > 100,
          "air documents swap elements with their own boxes as the engine reads them, or refuse and change nothing");
    std::printf("     %d swaps, %d refused\n", swapped, refusedMoves);
    check(inserts, "air documents add an action before each one, leaving the others as they were read");
    {
        const std::string text = "; Characters\n\n; Walk\n; forwards\n[Begin Action 20]\n20,0, 0,0, 1\n";
        om::AirDocument doc = om::AirDocument::parse(text);
        size_t line = doc.addAction(5, 4);
        doc.addElement(line, "5,0, 0,0, 1");
        check(line == 2 && doc.text() ==
                               "; Characters\n\n[Begin Action 5]\n5,0, 0,0, 1\n\n; Walk\n; forwards\n"
                               "[Begin Action 20]\n20,0, 0,0, 1\n",
              "air documents add an action above the comments over the next one's header");
        check(throws([&] { doc.addAction(6, 3); }) && throws([&] { doc.addAction(6, 99); }),
              "air documents refuse to add an action before a line that isn't an action's header");
    }

    {
        const std::string text =
            "[Begin Action 1]\nClsn2Default: 1\n Clsn2[0] = 0,0, 1,1\n1,0, 0,0, 1\n"
            "Clsn1: 1\n Clsn1[0] = 4,4, 5,5 ; fist\n1,1, 0,0, 2 ; punch\n1,2, 0,0, 3\n";
        om::AirDocument swap = om::AirDocument::parse(text);
        size_t up = swap.moveElement(6, false);
        check(up == 5 && swap.text() ==
                             "[Begin Action 1]\nClsn2Default: 1\n Clsn2[0] = 0,0, 1,1\nClsn1: 1\n"
                             " Clsn1[0] = 4,4, 5,5 ; fist\n1,1, 0,0, 2 ; punch\n1,0, 0,0, 1\n1,2, 0,0, 3\n",
              "air documents move an element up with its own boxes and comments, past the default ones");
        swap.moveElement(up, true);
        check(swap.text() == text, "air documents give back the file when an element is moved back");
        check(throws([&] { swap.moveElement(3, false); }) && throws([&] { swap.moveElement(7, true); }) &&
                  throws([&] { swap.moveElement(1, true); }) && swap.text() == text,
              "air documents refuse to move the first element up, the last down, or a line that isn't an element");
        om::AirDocument past =
            om::AirDocument::parse("[Begin Action 1]\nClsn1: 1\n Clsn1[0] = 4,4, 5,5\n1,0, 0,0, 1\n1,1, 0,0, 1\n");
        size_t pastLine = 0;
        bool pastMoved = !throws([&] { pastLine = past.moveElement(4, false); });
        check(pastMoved && pastLine == 1 &&
                  past.text() == "[Begin Action 1]\n1,1, 0,0, 1\nClsn1: 1\n Clsn1[0] = 4,4, 5,5\n1,0, 0,0, 1\n",
              "air documents move an element up past the one before and its own boxes");
        const std::string fenced =
            "[Begin Action 1]\n1,0, 0,0, 1\nClsn2Default: 1\n Clsn2[0] = 0,0, 1,1\n"
            "1,1, 0,0, 1\nLoopstart\n1,2, 0,0, 1\n";
        om::AirDocument fence = om::AirDocument::parse(fenced);
        check(throws([&] { fence.moveElement(1, true); }) && fence.text() == fenced,
              "air documents refuse a swap that would give an element other default boxes, and change nothing");
        check(throws([&] { fence.moveElement(4, true); }) && fence.text() == fenced,
              "air documents refuse a swap across a Loopstart, which would make the loop start elsewhere");
    }

    // Box blocks: defaults shared, an element's own ones, boxes after an element that go nowhere, a header twice.
    om::AirDocument odd = om::AirDocument::parse(
        "[Begin Action 1]\nClsn2Default: 1\n Clsn2[0] = 0,0, 1,1\n1,0, 0,0, 1\nClsn2[1] = 2,2, 3,3\n1,1, 0,0, 1\n"
        "Clsn1: 1\n Clsn1[0] = 4,4, 5,5\n1,2, 0,0, 1\nClsn1[1] = 6,6, 7,7\n1,3, 0,0, 1\n"
        "Clsn2: 1\n Clsn2[0] = 8,8, 9,9\nClsn2: 1\n Clsn2[0] = 10,10, 11,11\n1,4, 0,0, 1\n");
    check(blocksAgree(odd) && odd.boxBlocks(3).size() == 1 && odd.boxBlocks(3)[0].isDefault &&
              odd.boxBlocks(5)[0].boxes.size() == 2 && odd.boxBlocks(8).size() == 2 && odd.boxBlocks(10).size() == 1 &&
              odd.boxBlocks(15)[0].header == 13 && throws([&] { odd.removeBox(9); }),
          "air documents follow the engine through odd box blocks");

    const std::string text =
        "; Standing\n[Begin Action 0]\nClsn2Default: 1\n Clsn2[0] = -13,  0, 16,-79\n0,0, 0,0, 10\n"
        "Clsn1: 1\n  Clsn1[0] = 10,-60, 40,-50\n0,1, 0,0, 7 ; hit\nLoopstart\n0,2,  0,0,   7\n\n"
        "; Empty\n[Begin Action 5]\n\n; Walk\n[Begin Action 20]\n20,0, 0,0, 5\n";
    om::AirDocument doc = om::AirDocument::parse(text);
    auto actions = doc.actions();
    check(doc.text() == text && actions.size() == 3 && actions[1].animation.frames.empty(),
          "air documents list every action, those without elements included");
    check(actions[0].elementLines == std::vector<size_t>{4, 7, 9} && actions[0].animation.loopStart == 2 &&
              actions[0].animation.frames[1].attack.size() == 1 && actions[0].animation.frames[2].attack.empty(),
          "air documents know each element's line, loop start and boxes");
    check(doc.fields(9) == std::vector<std::string>{"0", "2", "0", "0", "7"} &&
              doc.fields(3) == std::vector<std::string>{"-13", "0", "16", "-79"} && doc.fields(2).size() == 1 &&
              doc.fields(0).empty(),
          "air documents split elements and boxes into fields");

    doc.setField(9, om::AirDocument::Time, "12");
    doc.setField(9, om::AirDocument::X, "-3");
    doc.setField(7, om::AirDocument::Flip, "H");
    doc.setField(4, om::AirDocument::ScaleX, "2");
    doc.setField(3, 2, "20");
    check(doc.ini().lines()[9].text == "0,2,  -3,0,   12" && doc.ini().lines()[7].text == "0,1, 0,0, 7, H ; hit" &&
              doc.ini().lines()[4].text == "0,0, 0,0, 10, , , 2" &&
              doc.ini().lines()[3].text == " Clsn2[0] = -13,  0, 20,-79",
          "air documents set fields in place, adding missing ones empty");
    om::Animation stand = doc.action(0)->animation;
    check(stand.frames[2].time == 12 && stand.frames[2].x == -3 && stand.frames[1].flipH &&
              stand.frames[0].scaleX == 2 && stand.frames[0].scaleY == 1 && stand.frames[0].body[0].x2 == 20,
          "air documents' edits read back as the engine reads them");
    check(throws([&] { doc.setField(9, 0, "1,2"); }) && throws([&] { doc.setField(1, 0, "1"); }),
          "air documents refuse a field with a comma, or a line without fields");

    doc.removeElement(7);
    actions = doc.actions();
    check(actions[0].elementLines.size() == 2 && actions[0].animation.frames[1].attack.empty() &&
              doc.ini().lines()[2].text == "Clsn2Default: 1" && doc.ini().lines()[5].text == "Loopstart",
          "air documents remove an element with its own boxes, keeping the default ones");
    om::AirDocument boxes = om::AirDocument::parse(
        "[Begin Action 1]\nClsn2Default: 1\n Clsn2[0] = 0,0, 1,1\nClsn1: 1\n Clsn1[0] = 2,2, 3,3\n1,0, 0,0, 5\n"
        "1,1, 0,0, 5\n");
    boxes.removeElement(5);
    om::Animation left = boxes.action(1)->animation;
    check(boxes.text() == "[Begin Action 1]\nClsn2Default: 1\n Clsn2[0] = 0,0, 1,1\n1,1, 0,0, 5\n" &&
              left.frames.size() == 1 && left.frames[0].body.size() == 1 && left.frames[0].attack.empty(),
          "air documents tell an element's own boxes from the default ones written just before them");
    size_t element = doc.addElement(actions[1].line, "5,0, 0,0, 3");
    check(doc.action(5)->elementLines == std::vector<size_t>{element} &&
              doc.ini().lines()[element - 1].kind == om::IniDocument::Kind::Section,
          "air documents add an element to an empty action");
    doc.removeAction(doc.action(20)->line);
    size_t added = doc.addAction(30);
    doc.addElement(added, "30,0, 0,0, -1");
    check(doc.text().ends_with("; Walk\n\n[Begin Action 30]\n30,0, 0,0, -1\n") && !doc.action(20),
          "air documents remove an action, keeping the comments around it, and add one at the end");

    // Box edits.
    om::AirDocument punch = om::AirDocument::parse(
        "[Begin Action 200]\nClsn2Default: 1\n  Clsn2[0] = -10, 0, 10,-80\n200,0, 0,0, 2\n"
        "Clsn1: 1\n  Clsn1[0] =  20,-70, 50,-60\n200,1, 0,0, 3\n200,2, 0,0, 2\n");
    punch.setBox(2, {-12.4, -81, 12, 0});
    check(punch.ini().lines()[2].text == "  Clsn2[0] = -12, -81, 12,0", "air documents set a box's corners in place");
    size_t body = punch.addBox(3, false, {-5, -95, 5, -80});
    check(body == 3 && punch.ini().lines()[1].text == "Clsn2Default: 2" &&
              punch.ini().lines()[3].text == "  Clsn2[1] = -5, -95, 5, -80" &&
              punch.action(200)->animation.frames[2].body.size() == 2,
          "air documents add a box to the default block, for every element sharing it");
    size_t hit = punch.addBox(punch.action(200)->elementLines[1], true, {50, -70, 60, -62});
    check(punch.ini().lines()[5].text == "Clsn1: 2" &&
              punch.ini().lines()[hit].text == "  Clsn1[1] = 50, -70, 60, -62" &&
              punch.action(200)->animation.frames[1].attack.size() == 2 &&
              punch.action(200)->animation.frames[2].attack.empty(),
          "air documents add a box to an element's own block");
    size_t last = punch.action(200)->elementLines[2];
    size_t own = punch.addBox(last, true, {0, 0, 1, 1});
    check(punch.ini().lines()[own - 1].text == "Clsn1: 1" && punch.action(200)->animation.frames[2].attack.size() == 1,
          "air documents give an element without boxes of a kind a block of its own");
    punch.removeBox(own);
    punch.removeBox(punch.boxBlocks(punch.action(200)->elementLines[1])[0].boxes[0]);
    check(punch.ini().lines()[5].text == "Clsn1: 1" && punch.ini().lines()[6].text == "  Clsn1[0] = 50, -70, 60, -62" &&
              punch.action(200)->animation.frames[2].attack.empty() &&
              punch.action(200)->animation.frames[1].attack.size() == 1,
          "air documents remove boxes, renumbering the rest and dropping an emptied block");
    check(blocksAgree(punch) && throws([&] { punch.removeBox(0); }) && throws([&] { punch.setBox(4, {}); }),
          "air documents' box edits keep the engine's reading, and refuse lines that aren't boxes");
    {
        om::AirDocument shared = om::AirDocument::parse(
            "[Begin Action 1]\nClsn2Default: 2\n  Clsn2[0] = -10, 0, 10,-80\n  Clsn2[1] = 0,-90,5,-80 ; head\n"
            "1,0, 0,0, 2\n1,1, 0,0, 2\n");
        auto before = shared.action(1)->animation;
        size_t header = shared.ownBoxes(5, false);
        auto after = shared.action(1)->animation;
        check(header == 5 && shared.ini().lines()[5].text == "Clsn2: 2" &&
                  shared.ini().lines()[6].text == "  Clsn2[0] = -10, 0, 10,-80" &&
                  shared.ini().lines()[7].text == "  Clsn2[1] = 0,-90,5,-80" && after == before && blocksAgree(shared),
              "air documents copy the default boxes an element shares into a block of its own, unchanged");
        auto own = shared.boxBlocks(8);
        if (!own.empty() && !own[0].boxes.empty()) shared.setBox(own[0].boxes[0], {-20, 0, 20, -80});
        check(own.size() == 1 && !own[0].isDefault && shared.action(1)->animation.frames[1].body[0].x1 == -20 &&
                  shared.action(1)->animation.frames[0].body[0].x1 == -10 &&
                  throws([&] { shared.ownBoxes(8, false); }) && throws([&] { shared.ownBoxes(8, true); }),
              "air documents edit an element's own copy apart, and refuse one without default boxes to copy");
    }
    size_t inserted = punch.insertElement(punch.action(200)->elementLines[0], "200,9, 1,2, 3");
    check(punch.action(200)->elementLines[1] == inserted && punch.action(200)->animation.frames[1].number == 9 &&
              punch.action(200)->animation.frames[1].body.size() == 2,
          "air documents insert an element after another, with the default boxes");

    for (const std::string before : {"[Begin Action 1]\n1,0, 0,0, 1\n", "[Begin Action 1]\n1,0, 0,0, 1",
                                     "[Begin Action 1]\n1,0, 0,0, 1\n\n; Next\n[Begin Action 2]\n2,0, 0,0, 1\n"}) {
        om::AirDocument round = om::AirDocument::parse(before);
        round.addElement(round.addAction(9), "9,0, 0,0, 1");
        round.removeAction(round.action(9)->line);
        if (round.text() != before) std::printf("     changed: %s\n", before.c_str());
        check(round.text() == before, "air documents give back the file after adding an action and removing it");
    }

    std::filesystem::path file = std::filesystem::temp_directory_path() / "om_document.air";
    doc.save(file);
    auto loaded = om::loadAnimations(file);
    check(loaded == doc.animations() && loaded.count(30) && loaded.count(5) && loaded.at(0).frames.size() == 2,
          "air documents save a file the engine reads");
    std::filesystem::remove(file);
}

OM_TEST(char_sheet) {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_char_sheet";
    std::filesystem::remove_all(folder);
    std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
    om::CharSheet sheet = om::loadSheet(folder / "kfm.def");
    check(sheet.texts[0] == "Kung Fu Man" && sheet.numbers[0] == 1000 && sheet.numbers[4] == 100, "reads a character");
    sheet.texts[2] = "A fighter";
    sheet.numbers[0] = 1200;
    sheet.numbers[4] = 82;
    om::saveSheet(sheet);
    const om::CharSheet again = om::loadSheet(folder / "kfm.def");
    check(again.texts == sheet.texts && again.numbers == sheet.numbers, "and writes it back");
    check(om::readFile(folder / "kfm.cns").find(";Amount of life to start with") != std::string::npos,
          "keeping its comments");
    check(std::filesystem::exists(folder / "kfm.cns.bak"), "and a backup");
    std::filesystem::remove_all(folder);
}

// The states documents: every state's controllers as Character::loadStates reads them, and edits that change only
// what they edit.
namespace {

// What the engine keeps of a file's states: each number's controllers, by type, with their trigger counts.
using StateShape = std::map<int, std::vector<std::string>>;

std::string shapeOf(const std::string& type, size_t all, const std::map<int, size_t>& groups) {
    std::string out = type + " all" + std::to_string(all);
    for (const auto& [number, count] : groups) out += " t" + std::to_string(number) + "x" + std::to_string(count);
    return out;
}

StateShape engineShape(const std::filesystem::path& file) {
    om::Character character;
    character.loadStates(file);
    StateShape out;
    for (const auto& [number, state] : character.states) {
        auto& list = out[number];
        for (const auto& c : state.controllers) {
            std::map<int, size_t> groups;
            for (const auto& [n, group] : c.groups) groups[n] = group.size();
            list.push_back(shapeOf(c.name, c.all.size(), groups));
        }
    }
    return out;
}

StateShape documentShape(const om::StatesDocument& doc) {
    StateShape out;
    const auto& lines = doc.ini().lines();
    for (const auto& state : doc.states()) {
        auto& list = out[state.number];  // a number written twice adds to the first, as the engine merges them
        for (const auto& c : state.controllers) {
            if (c.type.empty()) continue;  // the engine skips a controller without a type
            size_t all = 0;
            std::map<int, size_t> groups;
            for (size_t line : c.entries) {
                std::string key = om::lower(std::string(lines[line].name()));
                if (key == "triggerall") ++all;
                else if (key.rfind("trigger", 0) == 0) ++groups[std::atoi(key.c_str() + 7)];
            }
            list.push_back(shapeOf(c.type, all, groups));
        }
    }
    return out;
}

StateShape shapeOfText(const std::string& text) {
    std::filesystem::path file = std::filesystem::temp_directory_path() / "om_states_document.cns";
    om::StatesDocument::parse(text).save(file);
    StateShape out = engineShape(file);
    std::filesystem::remove(file);
    return out;
}

}

OM_TEST(states_documents) {
    int files = 0;
    bool same = true, kept = true, moves = true, added = true;
    int swapped = 0;
    for (const char* folder : {"data", "tests"})
        for (const auto& item : std::filesystem::recursive_directory_iterator(folder)) {
            std::string extension = om::lower(item.path().extension().string());
            if (!item.is_regular_file() || (extension != ".cns" && extension != ".cmd" && extension != ".st")) continue;
            ++files;
            const std::string name = item.path().generic_string();
            om::StatesDocument doc = om::StatesDocument::load(item.path());
            kept = kept && doc.text() == om::readFile(item.path());
            StateShape engine = engineShape(item.path());
            if (documentShape(doc) != engine) {
                same = false;
                std::printf("     read otherwise: %s\n", name.c_str());
            }
            // Every controller moved down: the engine then reads the two the other way round, and moving it back up
            // gives back the file.
            for (const auto& state : doc.states())
                for (size_t i = 0; i + 1 < state.controllers.size(); ++i) {
                    om::StatesDocument moved = doc;
                    size_t line = moved.moveController(state.controllers[i].line, true);
                    auto after = moved.states();
                    bool fine = false;
                    for (const auto& s : after)
                        if (s.line == state.line)
                            fine = s.controllers.size() == state.controllers.size() &&
                                   s.controllers[i + 1].line == line &&
                                   s.controllers[i + 1].type == state.controllers[i].type &&
                                   s.controllers[i].type == state.controllers[i + 1].type;
                    moved.moveController(line, false);
                    fine = fine && moved.text() == doc.text();
                    ++swapped;
                    if (!fine) {
                        moves = false;
                        std::printf("     moved otherwise: %s state %d controller %zu\n", name.c_str(), state.number,
                                    i);
                    }
                }
            // A controller added after each statedef and controller, and removed: the file comes back.
            for (const auto& state : doc.states()) {
                std::vector<size_t> headers{state.line};
                for (const auto& c : state.controllers) headers.push_back(c.line);
                for (size_t header : headers) {
                    om::StatesDocument more = doc;
                    size_t line = more.addController(header, "Null", "added");
                    more.removeController(line);
                    if (more.text() != doc.text()) {
                        added = false;
                        std::printf("     added otherwise: %s line %zu\n", name.c_str(), header);
                    }
                }
            }
        }
    std::printf("     %d files, %d swaps\n", files, swapped);
    check(files >= 4, "states documents found the data's CNS and CMD files");
    check(kept, "states documents give back every file byte for byte");
    check(same, "states documents give every state the controllers Character::loadStates reads, in order");
    check(moves && swapped > 100, "states documents swap controllers, and give back the file when swapped back");
    check(added, "states documents give back the file after adding a controller and removing it");

    // Odd files, read by the engine itself: a title without the space after State, a controller before any
    // statedef, one without a type, a statedef written twice, and other sections between a statedef and its
    // controllers.
    bool odd = true;
    for (const std::string& odds :
         {std::string("[Statedef 1]\n[State1]\ntype = Null\ntrigger1 = 1\n[State 1, a]\ntype = VelSet\ntrigger1 = 1\n"),
          std::string("[State 1, early]\ntype = Null\ntrigger1 = 1\n[Statedef 1]\n[State 1, b]\ntype = Null\n"
                      "triggerall = 1\ntrigger2 = 1\ntrigger2 = 0\n"),
          std::string("[Statedef 2]\n[State 2, none]\ntrigger1 = 1\n[State 2, c]\ntype = PosAdd\ntrigger1 = 1\n"),
          std::string("[Statedef 3]\n[State 3, d]\ntype = Null\ntrigger1 = 1\n[Statedef 3]\n[State 3, e]\n"
                      "type = Turn\ntrigger1 = 1\n"),
          std::string("[Statedef 4]\n[Data]\nlife = 1000\n[State 4, f]\ntype = Null\ntrigger1 = 1\n")}) {
        if (documentShape(om::StatesDocument::parse(odds)) != shapeOfText(odds)) {
            odd = false;
            std::printf("     read otherwise:\n%s\n", odds.c_str());
        }
    }
    check(odd, "states documents read odd files as the engine does");

    const std::string text =
        "[Statedef 200]\ntype = S\n\n; Punch\n[State 200, sound]\ntype = PlaySnd\n"
        "trigger1 = Time = 1\nvalue = 0, 0\n\n[State 200, end]\ntype = ChangeState\n"
        "trigger1 = AnimTime = 0\nvalue = 0\n";
    om::StatesDocument doc = om::StatesDocument::parse(text);
    size_t up = doc.moveController(9, false);
    check(up == 3 &&
              doc.text() ==
                  "[Statedef 200]\ntype = S\n\n[State 200, end]\ntype = ChangeState\n"
                  "trigger1 = AnimTime = 0\nvalue = 0\n\n; Punch\n[State 200, sound]\ntype = PlaySnd\n"
                  "trigger1 = Time = 1\nvalue = 0, 0\n" &&
              shapeOfText(doc.text()).at(200) == std::vector<std::string>{"changestate all0 t1x1", "playsnd all0 t1x1"},
          "states documents move a controller up with the comment over it, and the engine reads the new order");
    doc.moveController(up, true);
    size_t first = doc.addController(0, "VelSet", "stop");
    check(first == 3 &&
              doc.text().rfind("[Statedef 200]\ntype = S\n\n[State 200, stop]\ntype = VelSet\ntrigger1 = 1\n\n; Punch",
                               0) == 0 &&
              shapeOfText(doc.text()).at(200).front() == "velset all0 t1x1",
          "states documents add a controller at the start of a state, which the engine reads first");
    doc.removeController(first);
    size_t entry = doc.addEntry(4, "triggerall", "Var(1) = 0");
    check(entry == 8 && doc.ini().lines()[entry].text == "triggerall = Var(1) = 0" &&
              shapeOfText(doc.text()).at(200).front() == "playsnd all1 t1x1",
          "states documents add an entry after a controller's last one");
    doc.removeEntry(entry);
    check(doc.text() == text, "states documents give back the file after the edits are undone by hand");
    check(throws([&] { doc.removeController(0); }) && throws([&] { doc.moveController(4, false); }) &&
              throws([&] { doc.moveController(9, true); }) && throws([&] { doc.removeEntry(3); }) &&
              throws([&] { doc.addController(2, "Null", ""); }) && doc.text() == text,
          "states documents refuse edits on lines that aren't what they take, and change nothing");
}

// The commands documents: every [Command] as loadCommands reads it, and edits that change only what they edit.
namespace {

// What the engine keeps of a command: its name, time, buffer time and steps.
std::string commandShape(const om::Command& c) {
    std::string out = c.name + " t" + std::to_string(c.time) + " b" + std::to_string(c.buffer) + ":";
    for (const auto& step : c.steps)
        out += " " + std::to_string(step.keys) + (step.hold ? "/" : "") + (step.release ? "~" : "") +
               (step.fourWay ? "$" : "") + (step.strict ? ">" : "") + std::to_string(step.charge);
    return out;
}

std::vector<std::string> engineCommands(const std::filesystem::path& file) {
    std::vector<std::string> out;
    for (const auto& c : om::loadCommands(file)) out.push_back(commandShape(c));
    return out;
}

std::vector<std::string> documentCommands(const om::CommandsDocument& doc) {
    std::vector<std::string> out;
    for (const auto& c : doc.commands())
        out.push_back(commandShape(om::parseCommand(c.name, c.command, c.time, c.buffer)));
    return out;
}

std::vector<std::string> engineCommandsOf(const std::string& text) {
    std::filesystem::path file = std::filesystem::temp_directory_path() / "om_commands_document.cmd";
    om::CommandsDocument::parse(text).save(file);
    auto out = engineCommands(file);
    std::filesystem::remove(file);
    return out;
}

}

OM_TEST(commands_documents) {
    int files = 0, commands = 0;
    bool same = true, added = true;
    for (const char* folder : {"data", "tests"})
        for (const auto& item : std::filesystem::recursive_directory_iterator(folder)) {
            if (!item.is_regular_file() || om::lower(item.path().extension().string()) != ".cmd") continue;
            ++files;
            const std::string name = item.path().generic_string();
            om::CommandsDocument doc = om::CommandsDocument::load(item.path());
            commands += static_cast<int>(doc.commands().size());
            if (documentCommands(doc) != engineCommands(item.path())) {
                same = false;
                std::printf("     read otherwise: %s\n", name.c_str());
            }
            om::CommandsDocument more = doc;
            more.removeCommand(more.addCommand("added", "a"));
            if (more.text() != doc.text()) {
                added = false;
                std::printf("     added otherwise: %s\n", name.c_str());
            }
        }
    std::printf("     %d files, %d commands\n", files, commands);
    check(files >= 1 && commands > 20, "commands documents found the data's CMD files and their commands");
    check(same, "commands documents read every command as loadCommands does");
    check(added, "commands documents give back the file after adding a command and removing it");

    // Odd files, read by the engine itself.
    bool odd = true;
    for (const std::string& text :
         {std::string("[Command]\nname = \"early\"\ncommand = a\n[Defaults]\ncommand.time = 30\n"
                      "command.buffer.time = 3\n[Command]\nname = late\ncommand = ~D, F, x\n"),
          std::string("[Defaults]\ncommand.time = 30\n[Command]\nname = \"a\"\ncommand = a\n[Defaults]\n"
                      "command.buffer.time = 4\n[Command]\nname = \"b\"\ncommand = b\ntime = 9\n"
                      "[Command]\nname = \"c\"\ncommand = c\n"),
          std::string("[Command]\nname = \"twice\"\nname = \"other\"\ncommand = /F, a+b\ncommand = c\n"
                      "Time = 12\nBuffer.Time = 2\n"),
          std::string("[Command]\nname = \"bad\"\ncommand = Q, a\n[command]\nname = \"$\"\ncommand = $D, ~30a\n"),
          std::string("[Statedef -1]\n[State -1, x]\ntype = Null\n[Command]\nname = \"after\"\ncommand = >F\n")}) {
        if (documentCommands(om::CommandsDocument::parse(text)) != engineCommandsOf(text)) {
            odd = false;
            std::printf("     read otherwise:\n%s\n", text.c_str());
        }
    }
    check(odd, "commands documents read odd files as the engine does");

    const std::string text =
        "[Defaults]\ncommand.time = 15\ncommand.buffer.time = 1\n\n[Command]\n"
        "name = \"QCF_x\" ; fireball\ncommand = ~D, DF, F, x\n\n[Statedef -1]\n";
    om::CommandsDocument doc = om::CommandsDocument::parse(text);
    size_t header = doc.commands().at(0).line;
    doc.set(header, "time", "20");
    check(doc.ini().lines()[header + 3].text == "time = 20" && doc.commands()[0].time == 20 &&
              doc.commands()[0].ownTime && engineCommandsOf(doc.text())[0].find(" t20 ") != std::string::npos,
          "commands documents give a command its own time, which the engine reads");
    doc.set(header, "time", "");
    doc.set(0, "command.buffer.time", "3");
    check(doc.commands()[0].buffer == 3 && !doc.commands()[0].ownBuffer &&
              engineCommandsOf(doc.text())[0].find(" b3:") != std::string::npos,
          "commands documents change the defaults the commands after them take");
    doc.set(0, "command.buffer.time", "1");
    doc.set(header, "name", "\"QCF_y\"");
    check(doc.ini().lines()[header + 1].text == "name = \"QCF_y\" ; fireball" && doc.commands()[0].name == "QCF_y",
          "commands documents change a value only, keeping its comment");
    doc.set(header, "name", "\"QCF_x\"");
    check(doc.text() == text, "commands documents give back the file after the edits are undone by hand");
    size_t line = doc.addCommand("dash", "F, F");
    check(
        line == 8 && doc.commands().size() == 2 && doc.commands()[1].name == "dash" &&
            doc.text().find("command = ~D, DF, F, x\n\n[Command]\nname = \"dash\"\ncommand = F, F\n\n[Statedef -1]") !=
                std::string::npos,
        "commands documents add a command after the last one, before what follows");
    doc.removeCommand(line);
    check(doc.text() == text, "commands documents give back the file after adding a command and removing it");
    check(throws([&] { doc.set(1, "time", "3"); }) && throws([&] { doc.set(header, "command", "a; b"); }) &&
              throws([&] { doc.removeCommand(0); }) && doc.text() == text,
          "commands documents refuse edits on other lines, and values with ';', changing nothing");
}

OM_TEST(stage_documents) {
    int files = 0;
    bool kept = true, same = true;
    for (const char* folder : {"data", "tests"})
        for (const auto& item : std::filesystem::recursive_directory_iterator(folder)) {
            if (!item.is_regular_file() || om::lower(item.path().extension().string()) != ".def") continue;
            const om::StageDocument doc = om::StageDocument::load(item.path());
            if (!doc.isStage()) continue;
            ++files;
            kept = kept && doc.text() == om::readFile(item.path());
            om::Stage stage;
            stage.load(item.path());
            same = same && doc.layers().size() == stage.layers.size();
        }
    check(files >= 1 && kept, "stage documents give back every stage byte for byte");
    check(same, "stage documents find the layers Stage::load reads");

    const std::string text =
        "[StageInfo]\nzoffset = 200\n\n[BG a]\nspriteno = 0, 0 ; sky\n\n[BG a]\ntype = dummy\n\n"
        "[bg b]\ntype = Parallax\n";
    om::StageDocument doc = om::StageDocument::parse(text);
    auto layers = doc.layers();
    check(layers.size() == 2 && layers[0].name == "a" && layers[1].name == "b" && layers[1].type == "parallax",
          "stage documents leave out the layers the engine skips");
    doc.set(layers[0].line, "spriteno", "1, 2");
    check(doc.ini().lines()[layers[0].line + 1].text == "spriteno = 1, 2 ; sky",
          "stage documents change a value only, keeping its comment");
    size_t added = doc.set(layers[0].line, "start", "0, 5");
    check(added == layers[0].line + 2 && doc.ini().lines()[added].text == "start = 0, 5",
          "stage documents add an entry after the layer's last one");
    doc.ini().remove(added);
    doc.set(layers[0].line, "spriteno", "0, 0");
    check(doc.text() == text, "stage documents give back the file after the edits are undone by hand");
    const size_t fresh = doc.addLayer("new");
    check(doc.layers().size() == 3 && doc.layers()[2].line == fresh && doc.layers()[2].name == "new",
          "stage documents add a layer after the last one");
    doc.removeLayer(fresh);
    check(doc.text() == text, "stage documents give back the file after adding a layer and removing it");
    const size_t moved = doc.moveLayer(doc.layers()[0].line, true);
    check(doc.layers()[0].name == "b" && doc.layers()[1].line == moved,
          "stage documents move a layer down, past the sections between");
    doc.moveLayer(moved, false);
    check(doc.text() == text, "stage documents give back the file after moving a layer back");
}

// The constants: the [Data], [Size], [Velocity] and [Movement] entries as Character::loadStates reads them.
namespace {

// The constants the game keeps from a file: the first of each key.
std::map<std::string, std::string> keptConstants(const om::IniDocument& doc) {
    std::map<std::string, std::string> out;
    for (const auto& entry : om::constantEntries(doc)) out.emplace(entry.key, entry.value);
    return out;
}

std::map<std::string, std::string> engineConstantsOf(const std::filesystem::path& file) {
    om::Character character;
    character.loadStates(file);
    return character.constants;
}

std::map<std::string, std::string> engineConstantsOfText(const std::string& text) {
    std::filesystem::path file = std::filesystem::temp_directory_path() / "om_constants_document.cns";
    om::IniDocument::parse(text).save(file);
    auto out = engineConstantsOf(file);
    std::filesystem::remove(file);
    return out;
}

}

OM_TEST(air_and_def_diagnostics) {
    om::SpriteFile sprites;
    sprites.load("data/chars/kfm/kfm.sff");
    std::string air =
        "[Begin Action 0]\n"
        "0,0, 0,0, 5\n"
        "9999,9, 0,0, 5\n"      // 3: a sprite that isn't there
        "-1,0, 0,0, 5\n"        // no sprite: fine
        "0,1, 0,0\n"            // 5: four values
        "\n[Begin Action 1]\n"
        "  Clsn2[0] = -10,0,10,-60\n"  // 8: a box before any Clsn line
        "Clsn2: 1\n Clsn2[0] = -10,0,10,-60\n0,0, 0,0, 5\n"
        "[Begin Action 2]\n"    // 12: no elements
        "[Begin Action 0]\n"    // 13: again
        "0,2, 0,0, 5\n";
    std::vector<om::Diagnostic> found = om::checkAnimations(om::parseIniText(air), "x.air", &sprites);
    for (const om::Diagnostic& d : found) std::printf("     %s\n", om::formatDiagnostic(d).c_str());
    std::vector<std::pair<om::Place, std::string>> expected = {
        {{3, 1}, "sprite 9999,9 isn't in the SFF: the element shows nothing"},
        {{5, 1}, "not an element the game reads (group, number, x, y, time): it skips the line"},
        {{8, 3}, "a box before any Clsn1 or Clsn2 line: the game skips it"},
        {{12, 1}, "action 2 has no elements: the game leaves it out"},
        {{13, 1}, "action 0 again: the game keeps the first one"},
    };
    bool same = found.size() == expected.size();
    for (size_t i = 0; same && i < found.size(); ++i)
        same = found[i].place.line == expected[i].first.line && found[i].place.column == expected[i].first.column &&
               found[i].message == expected[i].second;
    check(same, "AIR: what the game skips or can't find, where it is");
    check(om::checkAnimations(om::parseIniText(air), "x.air").size() == 4, "AIR: sprites checked only when given");

    // A DEF naming files that aren't there, which the game goes on without.
    std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_def_diagnostics";
    std::filesystem::remove_all(folder);
    std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
    std::string def = om::readFile(folder / "kfm.def");
    auto replace = [&](const std::string& from, const std::string& to) {
        size_t at = def.find(from);
        if (at != std::string::npos) def.replace(at, from.size(), to);
    };
    replace("kfm2.act", "gone.act");
    replace("stcommon = common1.cns", "stcommon = nowhere.cns");
    replace("intro.storyboard = intro.def", "intro.storyboard = \"no intro.def\"");
    om::IniDocument::parse(def).save(folder / "kfm.def");
    om::Character character;
    character.load(folder / "kfm.def", {"data"}, 1);
    std::vector<std::string> messages;
    for (const om::Diagnostic& d : character.diagnostics) {
        std::printf("     %s\n", om::formatDiagnostic(d).c_str());
        if (d.file == folder / "kfm.def" && d.place.line > 0) messages.push_back(d.message);
    }
    auto has = [&](const std::string& text) {
        return std::find(messages.begin(), messages.end(), text) != messages.end();
    };
    check(messages.size() == 3 && has("pal3 gone.act isn't there: palette 3 shows the SFF's own colors") &&
              has("stcommon nowhere.cns isn't there: it isn't in the character's folder or a data folder, and the "
                  "game goes on without it") &&
              has("intro.storyboard no intro.def isn't there: the game skips it"),
          "DEF: palettes, stcommon and storyboards that aren't there, where they are named");
    std::filesystem::remove_all(folder);
}

OM_TEST(constant_uses) {
    // Each once, in its section's order, with what the game does with it.
    std::set<std::string> keys;
    bool unique = true, described = true, ordered = true;
    int rank = 0;
    for (const om::ConstantUse& use : om::constantUses()) {
        unique = keys.insert(use.key).second && unique;
        described = !use.use.empty() && use.use.back() == '.' && described;
        std::string section = om::constantSection(use.key);
        int now = section == "data"       ? 0
                  : section == "size"     ? 1
                  : section == "velocity" ? 2
                  : section == "movement" ? 3
                                          : -1;
        ordered = now >= rank && ordered;
        rank = std::max(rank, now);
    }
    check(unique && described && ordered && om::findConstantUse("data.life") && !om::findConstantUse("data.nothing"),
          "constant uses: each key once, in the sections' order, each described");

    // What common1.cns reads with const() is there, by its key or by the key before .x or .y.
    std::string common = om::lower(om::readFile("data/common1.cns"));
    std::set<std::string> missing;
    for (size_t at = common.find("const("); at != std::string::npos; at = common.find("const(", at + 1)) {
        size_t end = common.find(')', at);
        std::string key = common.substr(at + 6, end - at - 6);
        if (om::constantSection(key).empty()) continue;
        std::string base = key.substr(0, key.rfind('.'));
        if (key == "velocity.jump.y") base = "velocity.jump.neu";
        if (!om::findConstantUse(key) && !om::findConstantUse(base)) missing.insert(key);
    }
    check(missing.empty(), "constant uses: every constant common1.cns reads");
    for (const std::string& key : missing) std::printf("     not listed: %s\n", key.c_str());

    // Without files setting them, the game reads the built-in values; a file's value comes first.
    om::Character bare;
    check(bare.constant("data.life") == 1000 && bare.constant("data.power") == 3000 &&
              bare.constant("size.ground.front") == 16 && bare.constant("movement.yaccel") == 0.44 &&
              bare.constant("size.head.pos.y") == 0 && bare.constant("velocity.air.gethit.groundrecover.y") == -3.5 &&
              bare.constant("velocity.air.gethit.airrecover.add.y") == -4.5 &&
              bare.constant("velocity.walk.fwd.x") == 0 && bare.constant("data.life", 7) == 7,
          "constants: the built-in values without a file");
    bare.constants["data.life"] = "900";
    bare.constants["velocity.jump.neu"] = "0,-8";
    check(bare.constant("data.life") == 900 && bare.constant("velocity.jump.y") == -8,
          "constants: a file's value before the built-in one");
    std::map<std::string, std::string> given(om::engineConstants().begin(), om::engineConstants().end());
    bool same = true;
    for (const om::ConstantUse& use : om::constantUses())
        same = same && (use.builtIn.empty() ? !given.contains(use.key) : given[use.key] == use.builtIn);
    check(same, "constants: load gives each built-in value");
}

OM_TEST(constants_documents) {
    int files = 0, constants = 0;
    bool same = true;
    for (const char* folder : {"data", "tests"})
        for (const auto& item : std::filesystem::recursive_directory_iterator(folder)) {
            std::string extension = om::lower(item.path().extension().string());
            if (!item.is_regular_file() || (extension != ".cns" && extension != ".st" && extension != ".cmd")) continue;
            ++files;
            auto kept = keptConstants(om::IniDocument::load(item.path()));
            constants += static_cast<int>(kept.size());
            if (kept != engineConstantsOf(item.path())) {
                same = false;
                std::printf("     read otherwise: %s\n", item.path().generic_string().c_str());
            }
        }
    std::printf("     %d files, %d constants\n", files, constants);
    check(files >= 4 && constants > 40, "constants documents found the data's CNS, ST and CMD files and constants");
    check(same, "constants documents read every file's constants as Character::loadStates does");

    // Odd files, read by the engine itself.
    bool odd = true;
    for (const std::string& text :
         {std::string("[data]\nLife = 900\nlife = 800\n[Data]\nlife = 700\nattack = 90\n"),
          std::string("[Statedef 0]\ntype = S\n[Size] ; size\nxscale = 1 ; a comment\n[State 0, x]\ntype = Null\n"
                      "[Velocity]\nwalk.fwd = 2.4, 0\nrun.back = -4.5,-3.8\n"),
          std::string("life = 5\n[Movement]\nyaccel = .44\nnovalue\nempty =\n[Datas]\nlife = 1\n[Data2]\n")}) {
        if (keptConstants(om::IniDocument::parse(text)) != engineConstantsOfText(text)) {
            odd = false;
            std::printf("     read otherwise:\n%s\n", text.c_str());
        }
    }
    check(odd, "constants documents read odd files as the engine does");

    const std::string text =
        "; kfm\n[Data]\nlife = 1000 ; life\nattack = 100\n\n; sizes\n[Size]\nxscale = 1\n\n"
        "[Statedef 0]\ntype = S\n";
    om::IniDocument doc = om::IniDocument::parse(text);
    size_t line = om::setConstant(doc, "Data.Life", "900");
    check(line == 2 && doc.lines()[2].text == "life = 900 ; life" &&
              engineConstantsOfText(doc.text())["data.life"] == "900",
          "constants documents change a constant in place, keeping its comment");
    line = om::setConstant(doc, "data.defence", "120");
    check(line == 4 && doc.lines()[4].text == "defence = 120" &&
              engineConstantsOfText(doc.text())["data.defence"] == "120",
          "constants documents add a constant after its section's last entry");
    line = om::setConstant(doc, "velocity.walk.fwd", "2.4,0");
    check(doc.text().find("xscale = 1\n\n[Velocity]\nwalk.fwd = 2.4,0\n\n[Statedef 0]") != std::string::npos &&
              doc.lines()[line].text == "walk.fwd = 2.4,0" &&
              engineConstantsOfText(doc.text())["velocity.walk.fwd"] == "2.4,0",
          "constants documents add a section after the last constants section");
    om::IniDocument bare = om::IniDocument::parse("; states\n[Statedef 0]\ntype = S\n");
    om::setConstant(bare, "movement.yaccel", ".5");
    check(bare.text() == "[Movement]\nyaccel = .5\n\n; states\n[Statedef 0]\ntype = S\n" &&
              engineConstantsOfText(bare.text())["movement.yaccel"] == ".5",
          "constants documents add a section before the first one, and its comments, in a file without constants");
    om::IniDocument empty = om::IniDocument::parse("");
    om::setConstant(empty, "size.xscale", "2");
    check(engineConstantsOfText(empty.text()) == std::map<std::string, std::string>{{"size.xscale", "2"}},
          "constants documents add a section to an empty file");
    std::string before = doc.text();
    check(throws([&] { om::setConstant(doc, "states.life", "1"); }) &&
              throws([&] { om::setConstant(doc, "data.", "1"); }) &&
              throws([&] { om::setConstant(doc, "data", "1"); }) &&
              throws([&] { om::setConstant(doc, "data.life", "1;2"); }) &&
              throws([&] { om::setConstant(doc, "data.life", ""); }) && doc.text() == before,
          "constants documents refuse other keys and values with ';', changing nothing");
    om::IniDocument twice = om::IniDocument::parse("[Data]\nlife = 900\n[Data]\nlife = 800\n");
    om::setConstant(twice, "data.life", "1");
    check(twice.text() == "[Data]\nlife = 1\n[Data]\nlife = 800\n" &&
              engineConstantsOfText(twice.text())["data.life"] == "1",
          "constants documents set the entry the game keeps, the first of its key");
    check(om::constantSection("Velocity.walk.fwd") == "velocity" && om::constantSection("statedef.x").empty(),
          "constants documents name a key's section");
}
