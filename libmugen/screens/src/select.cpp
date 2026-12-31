// SPDX-License-Identifier: MIT

#include <mugen/screens/select.hpp>

#include <mugen/formats/text.hpp>

namespace om {

SelectDef loadSelect(const std::filesystem::path& file, const std::filesystem::path& mugen) {
    SelectDef select;
    for (const Section& s : parseIni(file)) {
        for (const std::string& line : s.lines) {
            auto parts = splitList(line);
            if (s.title == "characters" && !parts[0].empty()) {
                std::string name = parts[0];
                std::filesystem::path def = name.find('.') != std::string::npos
                                                ? resolveFile(mugen / "chars", name)
                                                : mugen / "chars" / name / (name + ".def");
                std::string stage = parts.size() > 1 ? parts[1] : "";
                select.characters.push_back({name, def, stage});
                if (!stage.empty()) select.stages.push_back(resolveFile(mugen, stage));
            } else if (s.title == "extrastages") {
                select.stages.push_back(resolveFile(mugen, parts[0]));
            }
        }
    }
    return select;
}

}
