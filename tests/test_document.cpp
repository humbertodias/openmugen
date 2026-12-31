// SPDX-License-Identifier: MIT

#include <cstdio>
#include <filesystem>
#include <set>
#include <stdexcept>
#include <string>
#include <vector>

#include <mugen/document/ini.hpp>
#include <mugen/formats/text.hpp>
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
    for (const auto& line : doc.lines()) {
        if (line.kind == Kind::Section) {
            found.push_back({om::lower(std::string(line.name())), {}, {}});
            continue;
        }
        if (line.kind != Kind::Entry && line.kind != Kind::Other) continue;
        if (found.empty()) found.push_back({"", {}, {}});
        found.back().lines.push_back(om::stripLine(line.text));
        if (line.kind == Kind::Entry)
            found.back().entries.emplace_back(om::lower(std::string(line.name())), std::string(line.value()));
    }
    if (found.size() != sections.size()) return false;
    for (size_t i = 0; i < found.size(); ++i)
        if (found[i].title != sections[i].title || found[i].entries != sections[i].entries ||
            found[i].lines != sections[i].lines)
            return false;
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
    doc = om::IniDocument::load("data/kfm/kfm.def");
    doc.set("Info", "displayname", "\"Kung Fu Woman\"");
    doc.save(file);
    bool read = false;
    for (const om::Section& s : om::parseIni(file))
        if (s.title == "info") read = s.get("displayname") == "\"Kung Fu Woman\"";
    check(read, "documents save a file the engine reads");
    std::filesystem::remove(file);
}
