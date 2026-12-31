// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace om {

struct ModInfo {
    std::string folder;
    std::string name;
    std::string version;
    std::string author;
    std::string description;
    std::string notes;
    std::vector<std::string> needs;
};

std::vector<ModInfo> findMods(const std::filesystem::path& folder);
std::vector<std::string> missingNeeds(const ModInfo& mod, const std::vector<ModInfo>& all,
                                      const std::set<std::string>& disabled, bool gpu);

}
