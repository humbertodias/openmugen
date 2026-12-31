// SPDX-License-Identifier: MIT

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>

#include <mugen/formats/formats.hpp>
#include <mugen/formats/integer.hpp>
#include <mugen/formats/png.hpp>
#include <mugen/formats/text.hpp>
#include <mugen/game/command.hpp>
#include <mugen/game/expr.hpp>
#include <mugen/game/mod_info.hpp>
#include <mugen/game/palfx.hpp>
#include <mugen/game/random.hpp>
#include <mugen/music/music.hpp>
#include <mugen/screens/screenpack.hpp>
#include <mugen/screens/select.hpp>
#include "grid.hpp"
#include "harness.hpp"
#include "settings.hpp"

namespace {

struct Fake : om::Context {
    int time = 7;
    Fake* other = nullptr;  // where "parent," and "helper(n)," lead; "root," leads nowhere
    double argument = -1;
    om::Context* redirect(const std::string& name, const om::Value* arg) override {
        argument = arg ? arg->v : -1;
        return name == "parent" || name == "helper" ? other : nullptr;
    }
    om::Value trigger(const std::string& name, const std::vector<om::Value>& args) override {
        if (name == "time") return om::Value::of(time);
        if (name == "statetype") return om::Value::of(static_cast<int>('S'));
        if (name == "animelemtime") return om::Value::of(args[0].toInt() == 3 ? 0 : -5);
        if (name == "vel.x") return om::Value::real(2.5);
        return om::Value::of(0);
    }
    bool command(const std::string& name) override { return name == "holdfwd"; }
    om::Value constant(const std::string&) override { return om::Value::real(1.5); }
};

Fake* lastFake = nullptr;

double eval(const char* source) {
    static Fake other;
    other.time = 99;
    static Fake fake;
    fake = Fake{};
    fake.other = &other;
    lastFake = &fake;
    return om::compile(source)->eval(fake).v;
}

}

// The seeded random numbers behind VarRandom, the CPU and --seed.
OM_TEST(random) {
    om::seedRandom(42);
    int first[3] = {om::randomBelow(1000), om::randomBelow(1000), om::randomBelow(1000)};
    om::seedRandom(42);
    bool same = true;
    for (int n : first) same = same && om::randomBelow(1000) == n;
    check(same, "same seed repeats the random sequence");
    bool inRange = true;
    for (int i = 0; i < 1000; ++i) inRange = inRange && om::randomBelow(4) >= 0 && om::randomBelow(4) < 4;
    check(inRange, "random numbers stay in range");
}

// CNS expressions, evaluated against a fake fighter.
OM_TEST(expressions) {
    check(eval("1 + 2 * 3") == 7, "operator precedence");
    check(eval("7 / 2") == 3, "integer division");
    check(eval("7 / 2.0") == 3.5, "float division");
    check(eval("time = [5,9]") == 1, "inclusive range");
    check(eval("time = (7,9]") == 0, "exclusive range");
    check(eval("(time = 7) && statetype = S") == 1, "state letters");
    check(eval("statetype != A") == 1, "state letter inequality");
    check(eval("command = \"holdfwd\" && command != \"holdback\"") == 1, "command triggers");
    check(eval("animelem = 3") == 1, "animelem");
    check(eval("animelem = 4, >= 0") == 0, "animelem with operator");
    check(eval("vel x > 2 && const(velocity.walk.fwd.x) = 1.5") == 1, "axis selector and const");
    check(eval("ifelse(time < 0, 1, -2)") == -2, "ifelse");
    check(eval("parent, time") == 99, "redirect");
    check(eval("parent, time = 99 && time = 7") == 1, "a redirect covers only the trigger after it");
    check(eval("helper(1200), time + 1") == 100 && lastFake->argument == 1200, "redirect with an argument");
    check(eval("root, time") == 0, "a redirect that leads nowhere gives 0");
    check(eval("ifelse(parent, time = 99, 1, 2)") == 1, "redirect inside a function call");
}

// CMD motions read from the input history.
OM_TEST(commands) {
    om::Command motion = om::parseCommand("qcf", "~D, DF, F, x", 15, 1);
    om::InputHistory history;
    for (uint16_t keys : {om::KeyDown, om::KeyDown, static_cast<om::Key>(om::KeyDown | om::KeyRight), om::KeyRight})
        history.push(keys, 1);
    history.push(om::KeyRight | om::KeyX, 1);
    check(history.matches(motion), "quarter circle forward");
    history.clear();
    for (uint16_t keys : {om::KeyDown, om::KeyRight}) history.push(keys, 1);
    check(!history.matches(motion), "incomplete motion is rejected");
}

// PalFX color arithmetic.
OM_TEST(palfx) {
    om::PalFx tint;
    tint.time = 5;
    tint.add[0] = 32;
    tint.mul[2] = 128;
    check(tint.apply(0xFF102030u) == 0xFF302018u, "palfx adds, then multiplies by mul / 256");
    tint = {};
    tint.color = 0;
    check(tint.apply(0xFFFF0000u) == 0xFF4C4C4Cu, "palfx color 0 grays");
    tint = {};
    tint.invert = true;
    check(tint.apply(0xFF0000FFu) == 0xFFFFFF00u && !tint.active(), "palfx invertall, inactive without time");
}

// Screenpack values read from a DEF.
OM_TEST(screenpack) {
    om::Screenpack pack;
    pack.load(sample("om_fight.def", "[Lifebar]\np1.range.x = 0,-127\n"));
    check(pack.number("lifebar.p1.range.x", 1) == -127, "screenpack values");
}

// A sprite's colors, for tools that draw it without the game: through its palette, another one, or its own colors.
OM_TEST(sprite_colors) {
    om::Sprite indexed;
    indexed.width = 2;
    indexed.height = 1;
    indexed.pixels = {0, 1};
    check(om::spriteColors(indexed).empty(), "sprite colors: none without a palette");
    indexed.palette = std::make_shared<om::Palette>();
    (*indexed.palette)[0] = 0x00000000u;
    (*indexed.palette)[1] = 0xFF102030u;
    check(om::spriteColors(indexed) == std::vector<uint32_t>{0x00000000u, 0xFF102030u},
          "sprite colors through its palette, index 0 transparent");
    om::Palette other{};
    other[1] = 0xFFFFFFFFu;
    check(om::spriteColors(indexed, &other)[1] == 0xFFFFFFFFu, "sprite colors through another palette");
    om::Sprite truecolor;
    truecolor.width = truecolor.height = 1;
    truecolor.rgba = {0x80FF0000u};
    check(om::spriteColors(truecolor, &other) == truecolor.rgba, "sprite colors of a PNG sprite are its own");
    om::SpriteFile kfm;
    kfm.load("data/chars/kfm/kfm.sff");
    const om::Sprite* stand = kfm.find(0, 0);
    std::vector<uint32_t> colors = stand ? om::spriteColors(*stand) : std::vector<uint32_t>{};
    check(stand && colors.size() == static_cast<size_t>(stand->width) * stand->height &&
              std::any_of(colors.begin(), colors.end(), [](uint32_t c) { return c >> 24 == 255; }),
          "sprite colors of Kung Fu Man standing");
    om::SpriteFile v2;
    v2.load("tests/png/png_sprites.sff");
    check(kfm.paletteChoices().empty() && !v2.paletteChoices().empty(),
          "sprite files list the palettes an SFF v2 brings, none for an SFF v1");
}

// select.def: characters by folder or by DEF path, their stages and the extra stages, in the file's order.
OM_TEST(select) {
    std::filesystem::path mugen = std::filesystem::temp_directory_path() / "om_select";
    std::filesystem::remove_all(mugen);
    std::filesystem::create_directories(mugen / "data");
    std::filesystem::create_directories(mugen / "chars" / "sub");
    std::ofstream(mugen / "chars" / "sub" / "kung.def") << "";
    std::ofstream(mugen / "data" / "select.def") << "; comment\n[Characters]\nkfm, stages/dojo.def\n"
                                                    "sub/KUNG.DEF\nrandomselect\n\n[ExtraStages]\n"
                                                    "stages/night.def ; comment\n[Options]\narcade.maxmatches = 6\n";
    om::SelectDef select = om::loadSelect(mugen / "data" / "select.def", mugen);
    check(select.characters.size() == 3, "select characters");
    check(select.characters[0].name == "kfm" && select.characters[0].def == mugen / "chars" / "kfm" / "kfm.def" &&
              select.characters[0].stage == "stages/dojo.def",
          "select character by folder, with its stage");
    check(std::filesystem::exists(select.characters[1].def) &&
              std::filesystem::equivalent(select.characters[1].def, mugen / "chars" / "sub" / "kung.def") &&
              select.characters[1].stage.empty(),
          "select character by DEF path, its case matched loosely");
    check(select.characters[2].name == "randomselect", "select keeps names it doesn't know");
    check(select.stages.size() == 2 && select.stages[0] == mugen / "stages" / "dojo.def" &&
              select.stages[1] == mugen / "stages" / "night.def",
          "select stages in the file's order");
    bool threw = false;
    try {
        om::loadSelect(mugen / "data" / "missing.def", mugen);
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "select throws when the file can't be read");
    std::filesystem::remove_all(mugen);
}

// Saved options: read back as written, the rest of openmugen.cfg kept, bad values clamped.
OM_TEST(options) {
    // Written with \r\n line ends, as on Windows, which saving turns into \n.
    std::filesystem::path config = std::filesystem::temp_directory_path() / "options.cfg";
    std::ofstream(config, std::ios::binary) << "; my install\r\nmugen = \"/games/mugen\"\r\n"
                                               "[Options]\r\nvolume = 10\r\n[Other]\r\nkeep = 1\r\n";
    om::Settings saved;
    om::loadOptions(saved, config);
    check(saved.volume == 10 && saved.rounds == 2, "options load, missing ones keep their default");
    saved.difficulty = 7;
    saved.roundSeconds = 0;
    saved.keys[1][4] = "Keypad 7";
    saved.keys[0][10] = ";";
    om::saveOptions(saved, config);
    om::Settings loaded;
    loaded.volume = 55;
    om::loadOptions(loaded, config);
    std::string text = om::readFile(config);
    check(loaded.difficulty == 7 && loaded.roundSeconds == 0 && loaded.volume == 10 &&
              loaded.keys[1][4] == "Keypad 7" && loaded.keys[0][10] == ";" && loaded.keys[0][0].empty(),
          "options and keys saved and loaded");
    bool kept = text.find("; my install\nmugen = \"/games/mugen\"\n") == 0 &&
                text.find("[Other]\nkeep = 1") != std::string::npos;
    check(kept && text.find("[Options]") == text.rfind("[Options]"), "saving keeps the rest of the file");
    std::filesystem::path sized = sample("roster.cfg", "");
    saved.selectColumns = 8;
    saved.selectRows = 4;
    om::saveOptions(saved, sized);
    om::Settings grid;
    om::loadOptions(grid, sized);
    check(grid.selectColumns == 8 && grid.selectRows == 4, "the roster size is saved and loaded");
    om::SelectGrid motif;
    om::SelectGrid same = om::resizeGrid(motif, 0, 0, 320);
    om::SelectGrid big = om::resizeGrid(motif, 12, 6, 320);
    check(same.columns == 5 && same.rows == 2 && same.x == 90 && same.scale == 1, "the motif's roster grid by default");
    check(big.columns == 12 && big.rows == 6 && big.x >= 0 && big.x + 12 * big.cellW + 11 * big.gap <= 320 &&
              big.y + 6 * big.cellH + 5 * big.gap <= 170 + 56 + 0.001,
          "a bigger roster grid shrinks to fit");
    om::Settings wild;
    om::loadOptions(wild, sample("wild.cfg", "[options]\ndifficulty = 40\nrounds = -2\n"));
    check(wild.difficulty == 8 && wild.rounds == 1, "options out of range are clamped");
}

// PNG: every color type and depth MUGEN content uses, all filters, stored, fixed and dynamic Huffman
// blocks and Adam7 interlacing; tests/png holds the files, made with Python's zlib.
OM_TEST(png) {
    auto png = [](const char* name) { return om::decodePng(om::readFile(std::string("tests/png/") + name)); };
    auto every = [](int w, int h, auto test) {
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x)
                if (!test(x, y)) return false;
        return true;
    };
    auto argb = [](int a, int r, int g, int b) {
        return static_cast<uint32_t>(a) << 24 | static_cast<uint32_t>(r) << 16 | g << 8 | b;
    };
    om::PngImage i8 = png("indexed8.png");
    check(i8.indexed && i8.width == 37 && i8.height == 23 && i8.palette.size() == 16 &&
              i8.palette[0] == argb(0, 0, 255, 0) && i8.palette[1] == argb(128, 16, 239, 1) &&
              every(37, 23, [&](int x, int y) { return i8.indices[y * 37 + x] == (x * 3 + y * 5) % 16; }),
          "PNG: 8-bit palette with tRNS");
    om::PngImage i4 = png("indexed4.png");
    check(i4.indexed && every(13, 9, [&](int x, int y) { return i4.indices[y * 13 + x] == (x + y) % 16; }),
          "PNG: 4-bit palette, stored blocks");
    om::PngImage g16 = png("gray16.png");
    check(!g16.indexed && every(11, 7,
                                [&](int x, int y) {
                                    int v = ((x * 5000 + y * 300) % 65536) >> 8;
                                    return g16.rgba[y * 11 + x] == argb(255, v, v, v);
                                }),
          "PNG: 16-bit gray, fixed Huffman");
    om::PngImage rgb = png("rgb.png");
    check(every(19, 17,
                [&](int x, int y) {
                    return rgb.rgba[y * 19 + x] == argb(255, x * 13 % 256, y * 15 % 256, (x * y) % 256);
                }),
          "PNG: RGB with every filter");
    om::PngImage rgba = png("rgba.png");
    check(every(33, 21,
                [&](int x, int y) {
                    return rgba.rgba[y * 33 + x] == argb(x * 40 % 256, x * 7 % 256, y * 11 % 256, (x + y) % 256);
                }),
          "PNG: RGBA");
    om::PngImage laced = png("interlaced.png");
    check(laced.width == 21 && every(21, 19,
                                     [&](int x, int y) {
                                         return laced.rgba[y * 21 + x] ==
                                                argb(255, x * 7 % 256, y * 11 % 256, (x + y) % 256);
                                     }),
          "PNG: Adam7 interlacing");
    std::string broken = om::readFile("tests/png/rgba.png");
    broken.resize(broken.size() - 40);
    bool threw = false;
    try {
        om::decodePng(broken);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    check(threw, "PNG: a cut file is an error, not a crash");
    std::string zeroDepth = om::readFile("tests/png/indexed8.png");
    zeroDepth[24] = 0;  // IHDR bit depth
    threw = false;
    try {
        om::decodePng(zeroDepth);
    } catch (const std::runtime_error&) {
        threw = true;
    }
    check(threw, "PNG: a bit depth of 0 is an error");

    om::SpriteFile sff;
    sff.load("tests/png/png_sprites.sff");
    const om::Sprite* s8 = sff.find(0, 0);
    const om::Sprite* s32 = sff.find(0, 1);
    check(s8 && !s8->truecolor() && s8->width == 6 && s8->palette && s8->pixels[1 * 6 + 2] == 3 &&
              (*s8->palette)[3] == argb(255, 48, 207, 3) && s8->axisX == 1 && s8->axisY == 2,
          "SFF v2: a PNG8 sprite keeps its indices and uses the SFF palette");
    check(s32 && s32->truecolor() && s32->width == 5 && s32->height == 3 &&
              s32->rgba[2 * 5 + 4] == argb(200, 200, 200, 7),
          "SFF v2: a PNG32 sprite has its own colors");
}

namespace {

// Little-endian bytes for the hand-made files below.
std::string le(uint32_t value, int bytes) {
    std::string out;
    for (int i = 0; i < bytes; ++i) out += static_cast<char>((value >> (8 * i)) & 0xFF);
    return out;
}

std::filesystem::path binaryFile(const char* name, const std::string& bytes) {
    std::filesystem::path path = std::filesystem::temp_directory_path() / name;
    std::ofstream(path, std::ios::binary) << bytes;
    return path;
}

}

// Files the fuzzers found trouble with (tools/fuzz.sh): each one is refused or read, and quickly.
OM_TEST(hostile_files) {
    Fake fake;
    check(om::toInt(NAN) == 0 && om::toInt(1e300) == INT_MAX && om::toInt(-1e300) == INT_MIN && om::toInt(3.9) == 3 &&
              om::toInt(-3.9) == -3,
          "numbers beyond int's range stop at its ends, NaN is 0");
    check(om::compile("2147483647 * 10")->eval(fake).toInt() == INT_MAX, "an expression's value beyond int's range");
    om::Command charged = om::parseCommand("c", "~99999999999999999999D, x", 15, 1);
    check(!charged.steps.empty() && charged.steps[0].charge == 1 << 20, "a charge time of many digits is capped");

    // An SND and an SFF whose first subfile links back to itself, with a count of millions.
    std::string snd = "ElecbyteSnd" + std::string(5, '\0') + le(50000000, 4) + le(512, 4);
    snd.resize(512, '\0');
    snd += le(512, 4) + le(4, 4) + le(1, 4) + le(0, 4) + "RIFF";
    om::SoundFile sounds;
    auto start = std::chrono::steady_clock::now();
    sounds.load(binaryFile("loop.snd", snd));
    double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    check(sounds.waves.size() == 1 && seconds < 0.5, "an SND subfile linking back ends the list");
    std::string sff = "ElecbyteSpr" + std::string(5, '\0');
    sff[15] = 1;  // version 1
    sff += std::string(4, '\0') + le(5000000, 4) + le(512, 4);
    sff.resize(512, '\0');
    sff += le(512, 4) + std::string(28, '\0');
    om::SpriteFile sprites;
    sprites.load(binaryFile("loop.sff", sff));
    check(sprites.size() == 1, "an SFF subfile linking back ends the list");

    // A WAV claiming 1 sample per second would be resampled into a huge buffer.
    std::string wav = "RIFF" + le(44, 4) + "WAVE" + "fmt " + le(16, 4) + le(1, 2) + le(1, 2) + le(1, 4) + le(2, 4) +
                      le(2, 2) + le(16, 2) + "data" + le(8, 4) + std::string(8, '\0');
    bool refused = false;
    try {
        om::decodeMusic(wav);
    } catch (const std::runtime_error&) {
        refused = true;
    }
    check(refused, "music at an implausible sample rate is refused");

    // An Ogg whose comment header claims about 2 GB (#62): stb_vorbis read it byte by byte, for seconds.
    refused = false;
    start = std::chrono::steady_clock::now();
    try {
        om::decodeMusic(om::readFile("tests/music/long_comment.ogg"));
    } catch (const std::runtime_error&) {
        refused = true;
    }
    seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    check(refused && seconds < 0.5, "an Ogg with a huge comment length is refused quickly");
}

OM_TEST(mod_info) {
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_mod_info";
    std::filesystem::remove_all(folder);
    for (const char* name : {"base", "extra"}) {
        std::filesystem::create_directories(folder / name);
        std::ofstream(folder / name / "mod.lua") << "";
    }
    std::ofstream(folder / "extra" / "mod.def")
        << "[Info]\nname = \"Extra sparks\"\nauthor = someone\nrequires = base, gpu\n";
    const std::vector<om::ModInfo> mods = om::findMods(folder);
    check(mods.size() == 2 && mods[0].name == "base" && mods[1].name == "Extra sparks" && mods[1].author == "someone",
          "mod.def describes a mod");
    check(om::missingNeeds(mods[1], mods, {}, true).empty(), "requirements met");
    check(om::missingNeeds(mods[1], mods, {"base"}, false) == std::vector<std::string>{"base", "gpu"},
          "a disabled mod and no GPU are missing");
    std::filesystem::remove_all(folder);
}

OM_TEST(font_enye) {
    om::Font font;
    font.load("data/menu.fnt");
    check(om::fontBytes("Espa\xC3\xB1ol") == "Espa\xF1ol" && font.glyph('\xF1') && font.glyph('\xD1'),
          "the menu font has the letter");
}
