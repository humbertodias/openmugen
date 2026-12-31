// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "character.hpp"
#include "harness.hpp"
#include "music.hpp"
#include "stage.hpp"
#include "storyboard.hpp"
#include "text.hpp"

// Storyboards: Kung Fu Man's intro, scenes carrying clearcolor and layerall.pos, fades, skipping.
OM_TEST(storyboards) {
    om::Character kfm;
    kfm.load("data/kfm/kfm.def", {"data"}, 1);
    check(kfm.intro.filename() == "intro.def" && kfm.ending.filename() == "ending.def",
          "[Arcade] names the storyboards");
    om::Storyboard intro;
    intro.load(kfm.intro);
    const auto& scenes = intro.scenes;
    check(scenes.size() == 5 && scenes[1].clearColor == std::array<int, 3>{255, 255, 255} &&
              scenes[4].layers.size() == 3 && scenes[4].layers[1].x == 160 + 53 && scenes[4].layers[1].y == 85 &&
              scenes[4].endTime == 600 && intro.sprites.find(40, 0),
          "storyboard scenes, layers and sprites load, clearcolor and layerall.pos carry over");
    om::StoryPlayer player(intro);
    std::array<int, 3> color{};
    int start = player.fade(color);
    bool black = color == std::array<int, 3>{0, 0, 0};
    for (int i = 0; i < 60; ++i) player.step(false);
    int clear = player.fade(color);
    for (int i = 0; i < 239; ++i) player.step(false);
    int late = player.fade(color);
    bool white = color == std::array<int, 3>{255, 255, 255};
    player.step(false);
    check(
        start == 255 && black && clear == 0 && late == 255 && white && player.sceneNumber() == 1 && player.tick() == 0,
        "storyboard fades in from black, out to white, then the next scene");
    player.step(true);
    check(player.finished(), "a storyboard can be skipped");
}

// Music: a quarter second of a 440 Hz tone at 22050 Hz, as WAV, MP3 and Ogg Vorbis, comes out as 44.1 kHz
// stereo of the same length and pitch.
OM_TEST(music) {
    for (const char* name : {"tone.wav", "tone.mp3", "tone.ogg"}) {
        bool ok = false;
        try {
            om::Music m = om::loadMusic(std::filesystem::path("tests/music") / name);
            int crossings = 0;  // over the middle tenth of a second, away from any encoder padding: 88
            size_t middle = m.frames() / 2;
            for (size_t f = middle - 2204; f < middle + 2205 && f < m.frames(); ++f)
                crossings += (m.samples[(f - 1) * 2] < 0) != (m.samples[f * 2] < 0);
            double seconds = m.frames() / 44100.0;
            ok = seconds > 0.22 && seconds < 0.32 && crossings >= 86 && crossings <= 90 && m.loopStart == 0 &&
                 m.loopEnd == m.frames() && m.samples[0] == m.samples[1];
            if (!ok) std::printf("     %s: %.3f s, %d crossings\n", name, seconds, crossings);
        } catch (const std::exception& e) {
            std::printf("     %s: %s\n", name, e.what());
        }
        check(ok, (std::string("music decodes ") + name).c_str());
    }
    om::Music looped = om::loadMusic("tests/music/tone.wav", 1000, 4000);
    check(looped.loopStart == 2000 && looped.loopEnd == 8000, "music loop points follow the sample rate");
    auto fails = [](const std::string& bytes) {
        try {
            om::decodeMusic(bytes);
        } catch (const std::exception&) {
            return true;
        }
        return false;
    };
    std::string wav = om::readFile("tests/music/tone.wav");
    check(fails("") && fails("not music") && fails(wav.substr(0, 30)) && fails("OggS" + std::string(60, 'x')) &&
              fails("ID3" + std::string(60, '\0')),
          "broken music files are refused");
    std::filesystem::path dir = std::filesystem::temp_directory_path() / "om_music_test";
    std::filesystem::create_directories(dir / "stages");
    std::filesystem::create_directories(dir / "sound");
    std::filesystem::copy_file("tests/music/tone.ogg", dir / "sound" / "Theme.ogg",
                               std::filesystem::copy_options::overwrite_existing);
    std::ofstream(dir / "stages" / "s.def", std::ios::binary)
        << "[Info]\nname = s\n[Music]\nbgmusic = sound/theme.ogg\nbgvolume = -51\nbgmloopstart = 100\n";
    om::Stage stage;
    stage.load(dir / "stages" / "s.def");
    std::filesystem::path theme = dir / "sound" / "Theme.ogg";
    bool found = !stage.music.file.empty() && std::filesystem::equivalent(stage.music.file, theme);
    check(found && std::fabs(stage.music.volume - 0.8) < 1e-9 && stage.music.loopStart == 100 &&
              stage.music.loopEnd == -1 && stage.music.loop,
          "stage music is found in the MUGEN folder, case aside");
    std::ofstream(dir / "story.def", std::ios::binary)
        << "[SceneDef]\n[Scene 0]\nbgm = sound/theme.ogg\nbgm.loop = 1\nend.time = 5\n[Scene 1]\nend.time = 5\n"
           "[Scene 2]\nbgm =\nend.time = 5\n";
    om::Storyboard story;
    story.load(dir / "story.def");
    check(story.scenes.size() == 3 && story.scenes[0].music.loop && !story.scenes[0].music.file.empty() &&
              story.scenes[1].music == story.scenes[0].music && story.scenes[2].music.file.empty(),
          "storyboard music carries over until a scene changes it");
    std::filesystem::remove_all(dir);
}
