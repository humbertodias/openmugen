// SPDX-License-Identifier: MIT

#include "character_files.hpp"

#include <stdexcept>
#include <string>

#include <mugen/document/ini.hpp>
#include <mugen/formats/integer.hpp>
#include <mugen/formats/text.hpp>

namespace om::editor {

CharacterFiles findCharacterFiles(const std::filesystem::path& def) {
    IniDocument doc = IniDocument::load(def);
    std::filesystem::path base = def.parent_path();
    auto file = [&](const std::string& key) {
        auto value = doc.get("files", key);
        return value && !value->empty() ? resolveFile(base, *value) : std::filesystem::path();
    };
    CharacterFiles files;
    files.def = def;
    files.sprite = file("sprite");
    files.anim = file("anim");
    if (files.sprite.empty() || files.anim.empty()) {
        // In UTF-8, as the window shows the message: string() could fail on Windows for a name in another script.
        std::u8string name = def.u8string();
        throw std::runtime_error(std::string(name.begin(), name.end()) + " names no sprite or anim file in [Files]");
    }
    // As Character::load picks palette 1.
    files.palette = toInt(numberAt(splitList(doc.get("info", "pal.defaults").value_or("")), 0, 1));
    for (int number = 1; number <= 12; ++number) {
        std::filesystem::path act = file("pal" + std::to_string(number));
        if (!act.empty() && std::filesystem::exists(act)) files.acts[number] = act;
    }
    if (files.acts.count(files.palette)) files.act = files.acts[files.palette];
    return files;
}

}
