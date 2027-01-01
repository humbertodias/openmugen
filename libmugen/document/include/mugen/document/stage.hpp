// SPDX-License-Identifier: MIT

#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

#include <mugen/document/ini.hpp>

namespace om {

class StageDocument {
public:
    struct Layer {
        size_t line = 0;
        std::string name;
        std::string type;
        std::vector<size_t> entries;
    };

    static StageDocument parse(std::string_view text);
    // A new stage, in the game's 320x240: named name, with sff's sprite 0,0 as its one layer, width pixels wide and
    // drawn centered from the top of the screen (its axis at its top middle). The camera goes as far as it reaches,
    // the fighters start at -70 and 70 and stand at 200, the game's values without the keys.
    static StageDocument create(std::string_view name, std::string_view sff, int width);
    static StageDocument load(const std::filesystem::path& file);
    std::string text() const { return ini_.text(); }
    void save(const std::filesystem::path& file) const { ini_.save(file); }
    const IniDocument& ini() const { return ini_; }
    IniDocument& ini() { return ini_; }

    bool isStage() const;
    std::vector<Layer> layers() const;
    size_t set(size_t header, std::string_view key, std::string_view value);
    size_t addLayer(std::string_view name);
    void removeLayer(size_t header);
    size_t moveLayer(size_t header, bool down);

private:
    IniDocument ini_;

    size_t lastContent(size_t header) const;
    size_t blockStart(size_t header) const;
    size_t layerAt(size_t header) const;
};

}
