// SPDX-License-Identifier: MIT

#include <mugen/game/mod_info.hpp>

#include <algorithm>

#include <mugen/formats/text.hpp>

namespace om {

namespace {

void describe(ModInfo& mod, const std::filesystem::path& file) {
    for (const Section& s : parseIni(file)) {
        if (s.title != "info") continue;
        auto text = [&](const char* key) { return unquote(s.get(key)); };
        if (!text("name").empty()) mod.name = text("name");
        mod.version = text("version");
        mod.author = text("author");
        mod.description = text("description");
        mod.notes = text("notes");
        for (const std::string& need : splitList(text("requires")))
            if (!need.empty()) mod.needs.push_back(need);
    }
}

bool met(const std::string& need, const std::vector<ModInfo>& all, const std::set<std::string>& disabled, bool gpu,
         std::set<std::string>& seen) {
    if (lower(need) == "gpu") return gpu;
    auto it = std::find_if(all.begin(), all.end(), [&](const ModInfo& m) { return lower(m.folder) == lower(need); });
    if (it == all.end() || disabled.count(it->folder)) return false;
    if (!seen.insert(it->folder).second) return true;
    return std::all_of(it->needs.begin(), it->needs.end(),
                       [&](const std::string& next) { return met(next, all, disabled, gpu, seen); });
}

}

std::vector<ModInfo> findMods(const std::filesystem::path& folder) {
    std::vector<ModInfo> found;
    std::error_code ignored;
    for (const auto& entry : std::filesystem::directory_iterator(folder, ignored)) {
        if (!std::filesystem::is_regular_file(entry.path() / "mod.lua")) continue;
        ModInfo mod;
        mod.folder = mod.name = entry.path().filename().string();
        std::filesystem::path file = entry.path() / "mod.def";
        try {
            if (std::filesystem::is_regular_file(file)) describe(mod, file);
        } catch (const std::exception&) {
        }
        found.push_back(mod);
    }
    std::sort(found.begin(), found.end(), [](const ModInfo& a, const ModInfo& b) { return a.folder < b.folder; });
    return found;
}

std::vector<std::string> missingNeeds(const ModInfo& mod, const std::vector<ModInfo>& all,
                                      const std::set<std::string>& disabled, bool gpu) {
    std::vector<std::string> missing;
    for (const std::string& need : mod.needs) {
        std::set<std::string> seen{mod.folder};
        if (!met(need, all, disabled, gpu, seen)) missing.push_back(need);
    }
    return missing;
}

}
