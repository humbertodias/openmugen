// SPDX-License-Identifier: MIT

#include "character_files.hpp"

#include <set>
#include <stdexcept>
#include <string>

#include <mugen/document/ini.hpp>
#include <mugen/formats/integer.hpp>
#include <mugen/formats/text.hpp>

namespace om::editor {

namespace {

std::filesystem::path fileOf(const std::filesystem::path& def, const IniDocument& doc, const std::string& key) {
    auto value = doc.get("files", key);
    return value && !value->empty() ? resolveFile(def.parent_path(), *value) : std::filesystem::path();
}

}

CharacterFiles findCharacterFiles(const std::filesystem::path& def) {
    return characterFiles(def, IniDocument::load(def));
}

void readPalettes(CharacterFiles& files, const IniDocument& doc) {
    // As Character::load picks palette 1.
    files.palette = toInt(numberAt(splitList(doc.get("info", "pal.defaults").value_or("")), 0, 1));
    files.acts.clear();
    for (int number = 1; number <= 12; ++number) {
        std::filesystem::path act = fileOf(files.def, doc, "pal" + std::to_string(number));
        if (!act.empty() && std::filesystem::exists(act)) files.acts[number] = act;
    }
    files.act = files.acts.count(files.palette) ? files.acts[files.palette] : std::filesystem::path();
}

std::vector<std::filesystem::path> stateFiles(const std::filesystem::path& def, const IniDocument& doc) {
    // As Character::load: by the name as written, in lower case, so that cns and st naming one file read it once.
    std::vector<std::string> keys{"cns", "st"};
    for (int i = 0; i < 10; ++i) keys.push_back("st" + std::to_string(i));
    keys.push_back("cmd");
    std::set<std::string> seen;
    std::vector<std::filesystem::path> out;
    for (const auto& key : keys) {
        auto value = doc.get("files", key);
        if (!value || value->empty() || !seen.insert(lower(*value)).second) continue;
        std::filesystem::path file = resolveFile(def.parent_path(), *value);
        if (std::filesystem::exists(file)) out.push_back(file);
    }
    return out;
}

CharacterFiles characterFiles(const std::filesystem::path& def, const IniDocument& doc) {
    auto file = [&](const std::string& key) { return fileOf(def, doc, key); };
    CharacterFiles files;
    files.def = def;
    files.sprite = file("sprite");
    files.anim = file("anim");
    files.cmd = file("cmd");
    if (files.sprite.empty() || files.anim.empty()) {
        // In UTF-8, as the window shows the message: string() could fail on Windows for a name in another script.
        std::u8string name = def.u8string();
        throw std::runtime_error(std::string(name.begin(), name.end()) + " names no sprite or anim file in [Files]");
    }
    readPalettes(files, doc);
    return files;
}

}
