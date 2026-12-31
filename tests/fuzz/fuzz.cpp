// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

// libFuzzer targets for the readers of files made by others. Built once per target, with OM_FUZZ_<NAME>
// defined (see CMakeLists.txt and tools/fuzz.sh). An exception is a refused file, which is fine; a crash, a
// sanitizer report, a hang or running out of memory is a bug.

#include <cstddef>
#include <cstdint>
#include <exception>
#include <filesystem>
#include <fstream>
#include <string>

#include <unistd.h>

#include "command.hpp"
#include "expr.hpp"
#include "formats.hpp"
#include "music.hpp"
#include "png.hpp"
#include "screenpack.hpp"

namespace {

// The readers that only take a path get the input through a file of this process's own.
[[maybe_unused]] std::filesystem::path asFile(const std::string& bytes, const char* extension) {
    static const std::filesystem::path path =
        std::filesystem::temp_directory_path() / ("om_fuzz_" + std::to_string(::getpid()) + extension);
    std::ofstream(path, std::ios::binary | std::ios::trunc) << bytes;
    return path;
}

void run(const std::string& bytes) {
#if defined(OM_FUZZ_PNG)
    om::decodePng(bytes);
#elif defined(OM_FUZZ_MUSIC)
    om::decodeMusic(bytes);
#elif defined(OM_FUZZ_EXPR)
    om::compile(bytes);
#elif defined(OM_FUZZ_COMMAND)
    om::parseCommand("fuzz", bytes, 15, 1);
#elif defined(OM_FUZZ_SFF)
    om::SpriteFile sprites;
    sprites.load(asFile(bytes, ".sff"));
#elif defined(OM_FUZZ_AIR)
    om::loadAnimations(asFile(bytes, ".air"));
#elif defined(OM_FUZZ_SND)
    om::SoundFile sounds;
    sounds.load(asFile(bytes, ".snd"));
#elif defined(OM_FUZZ_FNT)
    om::Font font;
    font.load(asFile(bytes, ".fnt"));
#else
#error "define one OM_FUZZ_<target>"
#endif
}

}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
    try {
        run(std::string(reinterpret_cast<const char*>(data), size));
    } catch (const std::exception&) {
    }
    return 0;
}
