// SPDX-License-Identifier: MIT

#include <mugen/formats/music_cue.hpp>

#include <mugen/formats/text.hpp>

namespace om {

std::filesystem::path findMusic(const std::string& name, const std::vector<std::filesystem::path>& bases) {
    std::string clean = unquote(name);
    if (clean.empty()) return {};
    for (const std::filesystem::path& base : bases) {
        if (base.empty() && std::filesystem::path(clean).is_relative()) continue;
        std::filesystem::path found = resolveFile(base, clean);
        if (std::filesystem::is_regular_file(found)) return found;
    }
    return {};
}

}
