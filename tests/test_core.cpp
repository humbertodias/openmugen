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

// Two sprite files with the same sprites, as the game reads them: group, number, axis, size, pixels, palette colors,
// and which sprites take the palette an ACT file changes.
bool sameSprites(const om::SpriteFile& a, const om::SpriteFile& b, std::string* why) {
    if (a.size() != b.size()) return (*why = "count"), false;
    for (size_t i = 0; i < a.size(); ++i) {
        const om::Sprite& x = a.sprites()[i];
        const om::Sprite& y = b.sprites()[i];
        auto colors = [](const om::Sprite& s) { return s.palette ? *s.palette : om::Palette{}; };
        // A sprite with colors of its own draws with them, whatever palette it has.
        bool palettes = x.truecolor() || (!x.palette == !y.palette && colors(x) == colors(y));
        if (x.group != y.group || x.number != y.number || x.axisX != y.axisX || x.axisY != y.axisY ||
            x.width != y.width || x.height != y.height || x.pixels != y.pixels || x.rgba != y.rgba ||
            x.shared != y.shared || !palettes) {
            *why = "sprite " + std::to_string(x.group) + "," + std::to_string(x.number);
            return false;
        }
    }
    return true;
}

// Writing SFF v1 and SND: read, written, read again gives the same sprites and sounds.
OM_TEST(sprite_and_sound_writers) {
    int sffs = 0, snds = 0, sprites = 0, sounds = 0;
    bool same = true, smaller = true, sounded = true;
    for (const auto& item : std::filesystem::recursive_directory_iterator("data")) {
        std::string ext = om::lower(item.path().extension().string());
        if (ext == ".sff") {
            om::SpriteFile read;
            read.load(item.path());
            std::string written = read.encode();
            om::SpriteFile again;
            again.parse(written);
            std::string why;
            ++sffs;
            sprites += static_cast<int>(read.size());
            if (!sameSprites(read, again, &why)) {
                same = false;
                std::printf("     written otherwise: %s, %s\n", item.path().generic_string().c_str(), why.c_str());
            }
            // Runs, shared palettes and links keep it about as small as the game's own.
            auto size = std::filesystem::file_size(item.path());
            std::printf("     %s: %zu bytes, written %zu\n", item.path().generic_string().c_str(),
                        static_cast<size_t>(size), written.size());
            if (written.size() > size + size / 10) smaller = false;
            if (again.encode() != written) same = false;
        } else if (ext == ".snd") {
            om::SoundFile read;
            read.load(item.path());
            std::string written = read.encode();
            om::SoundFile again;
            again.parse(written);
            ++snds;
            sounds += static_cast<int>(read.waves.size());
            if (again.waves != read.waves || written.size() > std::filesystem::file_size(item.path())) {
                sounded = false;
                std::printf("     written otherwise: %s\n", item.path().generic_string().c_str());
            }
        }
    }
    std::printf("     %d SFF files, %d sprites; %d SND files, %d sounds\n", sffs, sprites, snds, sounds);
    check(sffs >= 7 && sprites > 300 && same, "sprite files read back, once written, the same sprites");
    check(smaller, "sprite files written are at most a tenth larger than the game's own");
    check(snds >= 4 && sounds > 30 && sounded, "sound files read back, once written, the same sounds");

    // Made by hand: an odd width, pixels 0xC0 and up (written as runs of one), a run longer than 63, the same pixels
    // twice (a link), a second palette, group 9000 sprites not taking the palette for those after them, an empty one.
    auto palette = [](uint32_t tint) {
        auto p = std::make_shared<om::Palette>();
        for (size_t i = 0; i < 256; ++i) (*p)[i] = (i ? 0xFF000000u : 0u) | (static_cast<uint32_t>(i) * tint);
        return p;
    };
    auto first = palette(0x010101), second = palette(0x010000), portrait = palette(0x000100);
    // As the game reads SFF v1, the sprites with the first sprite's palette are the ones an ACT changes.
    auto sprite = [&first](int group, int number, int width, int height, std::shared_ptr<om::Palette> p) {
        om::Sprite s;
        s.group = group;
        s.number = number;
        s.axisX = -3;
        s.axisY = 70;
        s.width = width;
        s.height = height;
        for (int i = 0; i < width * height; ++i) s.pixels.push_back(static_cast<uint8_t>(i % 7 ? 0xC5 : i % 256));
        s.shared = p == first;
        s.palette = std::move(p);
        return s;
    };
    om::SpriteFile made;
    made.put(sprite(0, 0, 3, 2, first));
    made.put(sprite(0, 1, 100, 1, first));
    made.put(sprite(0, 2, 3, 2, first));  // the same as 0,0
    made.put(sprite(1, 0, 4, 4, second));
    made.put(sprite(9000, 1, 2, 2, portrait));
    made.put(sprite(1, 1, 5, 1, second));  // after 9000,1: still takes the second palette
    made.put(sprite(2, 0, 0, 0, nullptr));  // empty
    // The first palette's colors again, after others, in sprites an ACT doesn't change (as the game's system.sff
    // has them): 5,5 its own copy, 5,6 taking it, 5,7 with 0,0's pixels but no link to it, which is shared.
    auto apart = [&](om::Sprite s) {
        s.shared = false;
        return s;
    };
    made.put(apart(sprite(5, 5, 1, 1, first)));
    made.put(apart(sprite(5, 6, 1, 1, first)));
    made.put(apart(sprite(5, 7, 3, 2, first)));
    om::SpriteFile back;
    back.parse(made.encode());
    std::string why;
    check(sameSprites(made, back, &why), "sprite files write sprites made by hand, as read back");
    if (!why.empty()) std::printf("     %s\n", why.c_str());
    check(back.find(0, 2)->palette == back.find(0, 0)->palette &&
              back.find(1, 1)->palette == back.find(1, 0)->palette &&
              back.find(5, 6)->palette == back.find(5, 5)->palette &&
              back.find(5, 5)->palette != back.find(0, 0)->palette,
          "sprite files share a palette, and link a sprite, as the game reads them");

    made.put(sprite(0, 1, 1, 1, second));  // replaces 0,1 in place
    check(made.size() == 10 && made.sprites()[1].width == 1 && made.find(0, 1)->width == 1,
          "sprite files replace a sprite in place");
    check(made.remove(0, 0) && !made.remove(0, 0) && made.size() == 9 && !made.find(0, 0) && made.find(0, 2),
          "sprite files remove a sprite");
    // A sprite of its own colors put first, as an editor would: the shared ones stay shared, written first, as the
    // game takes the first palette read for the shared one.
    made.insert(0, sprite(7, 0, 2, 1, second));
    bool taken = false;
    try {
        made.insert(3, sprite(7, 0, 1, 1, second));
    } catch (const std::invalid_argument&) {
        taken = true;
    }
    check(taken && made.size() == 10 && made.sprites()[0].group == 7 && !made.sprites()[0].shared,
          "sprite files insert a sprite where asked, and refuse one whose group and number are taken");
    back.parse(made.encode());
    bool kept = back.version() == 1 && back.size() == made.size() && back.sprites()[0].group == 0 &&
                back.sprites()[0].number == 2;
    for (const om::Sprite& s : made.sprites()) {
        const om::Sprite* read = back.find(s.group, s.number);
        kept = kept && read && read->shared == s.shared && om::spriteColors(*read) == om::spriteColors(s);
    }
    check(kept, "sprite files write the shared sprites first, when the first sprite isn't shared");
    auto refused = [](om::Sprite s) {
        s.shared = false;
        om::SpriteFile one;
        one.put(std::move(s));
        try {
            one.encode();
        } catch (const std::invalid_argument&) {
            return true;
        }
        return false;
    };
    om::Sprite truecolor = sprite(0, 0, 1, 1, nullptr);
    truecolor.pixels.clear();
    truecolor.rgba = {0xFF102030u};
    om::Sprite wrongSize = sprite(0, 0, 2, 2, first);
    wrongSize.pixels.pop_back();
    check(refused(truecolor) && refused(wrongSize) && refused(sprite(-1, 0, 1, 1, first)) &&
              refused(sprite(0, 70000, 1, 1, first)) && refused(sprite(0, 0, 5000, 1, first)),
          "sprite files refuse sprites SFF v1 can't hold");

    om::SoundFile sound;
    sound.waves[{1, 0}] = {1, 2, 3};
    sound.waves[{0, 7}] = {};
    om::SoundFile soundBack;
    soundBack.parse(sound.encode());
    check(soundBack.waves == sound.waves, "sound files write sounds made by hand, an empty one too");
    sound.waves[{-1, 0}] = {1};
    bool negative = false;
    try {
        sound.encode();
    } catch (const std::invalid_argument&) {
        negative = true;
    }
    check(negative, "sound files refuse a negative group");
}

// Writing SFF v2: the same sprites, palette choices and colors of their own (PNG) read back; and PNG itself.
OM_TEST(sprite_writer_v2) {
    int files = 0, sprites = 0;
    bool same = true, choices = true, again = true;
    std::vector<std::filesystem::path> paths{"tests/png/png_sprites.sff"};
    for (const auto& item : std::filesystem::recursive_directory_iterator("data"))
        if (om::lower(item.path().extension().string()) == ".sff") paths.push_back(item.path());
    for (const auto& path : paths) {
        om::SpriteFile read;
        read.load(path);
        std::string written = read.encode(2);
        om::SpriteFile back;
        back.parse(written);
        std::string why;
        ++files;
        sprites += static_cast<int>(read.size());
        if (!sameSprites(read, back, &why)) {
            same = false;
            std::printf("     written otherwise: %s, %s\n", path.generic_string().c_str(), why.c_str());
        }
        // Each palette choice gives the same sprites in both.
        if (read.paletteChoices() != back.paletteChoices()) choices = false;
        for (int choice : read.paletteChoices()) {
            read.selectPalette(choice);
            back.selectPalette(choice);
            if (!sameSprites(read, back, &why)) {
                choices = false;
                std::printf("     palette %d otherwise: %s, %s\n", choice, path.generic_string().c_str(), why.c_str());
            }
        }
        if (back.encode(2) != written) again = false;
        std::printf("     %s: %zu bytes, as SFF v2 %zu\n", path.generic_string().c_str(),
                    static_cast<size_t>(std::filesystem::file_size(path)), written.size());
    }
    std::printf("     %d SFF files, %d sprites\n", files, sprites);
    check(files >= 8 && sprites > 300 && same,
          "sprite files written as SFF v2 read back the same sprites, PNG ones too");
    check(choices, "sprite files written as SFF v2 keep the palette choices");
    check(again, "sprite files written as SFF v2 and written again give the same bytes");

    // Made by hand: a palette sprite with 0x40 to 0x7F pixels (written as runs of one) and runs past 63, colors of its
    // own, the same colors twice (a link), an empty sprite, and a shared sprite with other colors than the shared.
    auto grey = std::make_shared<om::Palette>(), red = std::make_shared<om::Palette>();
    for (size_t i = 0; i < 256; ++i) {
        (*grey)[i] = (i ? 0xFF000000u : 0u) | static_cast<uint32_t>(i) * 0x010101u;
        (*red)[i] = (i ? 0xFF000000u : 0u) | static_cast<uint32_t>(i) << 16;
    }
    om::SpriteFile made;
    om::Sprite indexed;
    indexed.width = 70;
    indexed.height = 3;
    for (int i = 0; i < 210; ++i) indexed.pixels.push_back(static_cast<uint8_t>(i < 100 ? 0x45 : i));
    indexed.palette = grey;
    indexed.shared = true;
    made.put(indexed);
    om::Sprite colored;
    colored.number = 1;
    colored.width = 3;
    colored.height = 2;
    colored.rgba = {0xFF102030u, 0x80FFFFFFu, 0u, 0xFF000000u, 0xFFFF0000u, 0x01020304u};
    made.put(colored);
    colored.number = 2;
    made.put(colored);
    om::Sprite empty;
    empty.number = 3;
    made.put(empty);
    om::Sprite other = indexed;
    other.number = 4;
    other.palette = red;
    made.put(other);
    om::SpriteFile back;
    back.parse(made.encode(2));
    std::string why;
    om::Sprite notShared = other;
    notShared.shared = false;
    made.put(notShared);  // as it reads back: with its own palette
    check(sameSprites(made, back, &why), "sprite files write SFF v2 sprites made by hand, as read back");
    if (!why.empty()) std::printf("     %s\n", why.c_str());
    check(back.find(0, 0)->shared && !back.find(0, 4)->shared && (*back.find(0, 4)->palette)[5] == (*red)[5],
          "a shared sprite with other colors than the shared palette keeps them, not shared");
    bool refused = false;
    try {
        made.encode(3);
    } catch (const std::invalid_argument&) {
        refused = true;
    }
    check(refused, "sprite files write SFF versions 1 and 2 only");

    // PNG: 8-bit RGBA, read back as the same colors, compressed where colors repeat.
    std::vector<uint32_t> colors;
    uint32_t seed = 12345;
    for (int i = 0; i < 300 * 200; ++i) {
        seed = seed * 1103515245u + 12345u;
        colors.push_back(i % 300 < 150 ? 0xFF336699u : seed);
    }
    std::string png = om::encodePng(300, 200, colors);
    om::PngImage decoded = om::decodePng(png);
    check(decoded.width == 300 && decoded.height == 200 && !decoded.indexed && decoded.rgba == colors,
          "PNG written reads back the same colors");
    std::printf("     PNG of 300 by 200, half noise: %zu bytes of %d\n", png.size(), 300 * 200 * 4);
    check(png.size() < 300 * 200 * 4 * 6 / 10, "PNG written compresses the half that repeats");
    std::vector<uint8_t> text(100000, 'a');
    check(om::inflateZlib(om::deflateZlib(text.data(), text.size()).data(),
                          om::deflateZlib(text.data(), text.size()).size()) == text &&
              om::inflateZlib(om::deflateZlib(nullptr, 0).data(), om::deflateZlib(nullptr, 0).size()).empty(),
          "deflate, inflated, gives back the data, or nothing");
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
