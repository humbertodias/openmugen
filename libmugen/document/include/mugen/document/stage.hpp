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
    static StageDocument load(const std::filesystem::path& file);
    std::string text() const { return ini_.text(); }
    void save(const std::filesystem::path& file) const { ini_.save(file); }
    const IniDocument& ini() const { return ini_; }
    IniDocument& ini() { return ini_; }

    bool isStage() const;
    std::vector<Layer> layers() const;
    size_t set(size_t header, std::string_view key, std::string_view value);

private:
    IniDocument ini_;
};

}
