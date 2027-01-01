// SPDX-License-Identifier: MIT

#include "character_files.hpp"

#include <algorithm>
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
    files.sound = file("sound");
    if (files.sprite.empty() || files.anim.empty()) {
        // In UTF-8, as the window shows the message: string() could fail on Windows for a name in another script.
        std::u8string name = def.u8string();
        throw std::runtime_error(std::string(name.begin(), name.end()) + " names no sprite or anim file in [Files]");
    }
    readPalettes(files, doc);
    return files;
}

std::vector<MissingFile> missingFiles(const std::filesystem::path& def, const IniDocument& doc) {
    std::vector<std::string> keys{"sprite", "anim", "cmd", "cns", "st"};
    for (int i = 0; i < 10; ++i) keys.push_back("st" + std::to_string(i));
    keys.push_back("sound");
    for (int i = 1; i <= 12; ++i) keys.push_back("pal" + std::to_string(i));
    std::vector<MissingFile> out;
    std::set<std::filesystem::path> seen;
    for (const std::string& key : keys) {
        auto value = doc.get("files", key);
        if (!value || value->empty()) continue;
        const std::filesystem::path path = resolveFile(def.parent_path(), *value).lexically_normal();
        if (std::filesystem::exists(path) || !seen.insert(path).second) continue;
        out.push_back({key, *value, path});
    }
    return out;
}

std::filesystem::path findCharacter(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> found;
    std::error_code error;
    for (auto it = std::filesystem::recursive_directory_iterator(folder, error);
         !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
        if (!it->is_regular_file() || lower(it->path().extension().string()) != ".def") continue;
        try {
            IniDocument doc = IniDocument::load(it->path());
            auto anim = doc.get("files", "anim");
            if (anim && !anim->empty()) found.push_back(it->path());
        } catch (const std::exception&) {
        }
    }
    auto named = [](const std::filesystem::path& def) {
        return lower(def.stem().string()) == lower(def.parent_path().filename().string());
    };
    std::sort(found.begin(), found.end(), [&](const auto& a, const auto& b) {
        if (named(a) != named(b)) return named(a);
        return a.generic_string() < b.generic_string();
    });
    return found.empty() ? std::filesystem::path() : found.front();
}

}
