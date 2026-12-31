// SPDX-License-Identifier: MIT

#pragma once

#include <SDL.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "audio.hpp"
#include "game.hpp"
#include "test_player.hpp"
#include "video.hpp"

namespace om {

// Command line options shared by the desktop and web builds.
struct Options {
    Settings settings;
    std::string p1;
    std::string p2;
    std::string stage = "dojo";
    std::string screenshot;
    std::string script;
    std::filesystem::path test;  // --test: run a fighter test file on screen
    bool fast = false;           // --fast: run it as fast as possible
    int frames = 0;
    std::optional<uint32_t> seed;
    bool headless = false;
    bool fullscreen = false;
    bool boxes = false;
    bool debug = false;
    std::vector<std::string> check;  // --check: characters to load and report on, "all" for the roster
};

Options parseOptions(int argc, char** argv);
// openmugen --check: loads the characters as the game would and prints what each one uses that the engine
// doesn't run. Returns the exit status: 0 when every one loaded without problems. Needs no window or audio.
int runCheck(const Options& options);

// The game and its window, audio and input: one frame() call runs one frame.
// Each platform's main decides how frames are scheduled.
class App {
public:
    App(const Options& options, std::unique_ptr<Game> game);
    ~App();

    // Runs one frame: events, game step, drawing. Returns false once the game should end.
    bool frame();
    // True when the next 60 Hz frame is due; schedules the one after it.
    bool due();
    // Sleeps until the next 60 Hz frame.
    void wait();
    // Screenshot and headless report, once the game has ended.
    void finish();
    // Exit status: 1 if a --test case failed.
    int exitCode() const { return test_ && test_->failed() ? 1 : 0; }

private:
    Options options_;
    std::unique_ptr<Game> game_;
    std::unique_ptr<TestPlayer> test_;
    Video video_;
    Audio audio_;
    MusicCue music_;  // what the game last asked for, playing unless it could not be read
    void updateMusic(const MusicCue& wanted);
    std::vector<SDL_GameController*> pads_;
    std::vector<uint16_t> script_;
    bool running_ = true;
    bool paused_ = false;
    bool boxes_;
    bool single_ = false;
    bool debug_;
    double fps_ = 0;
    double workTime_ = 0;
    int drawn_ = 0;
    int frame_ = 0;
    Uint64 frequency_;
    Uint64 next_;
    Uint64 measured_;
};

// Loads the game, starts SDL and opens the window and audio.
std::unique_ptr<App> startApp(const Options& options);

}
