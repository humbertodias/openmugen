// SPDX-License-Identifier: MIT

#include "app.hpp"

// For SDL_SetMainReady only: SDL_MAIN_HANDLED keeps SDL_main.h from renaming our main.
#include <SDL3/SDL_main.h>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <stdexcept>

#include <mugen/formats/text.hpp>
#include <mugen/game/random.hpp>
#include "debug.hpp"
#include "input.hpp"
#include "openmugen_version.hpp"

namespace om {

namespace {

// Folder with the engine's files: the working directory if it has a data folder, otherwise the
// executable's folder, so the game also starts when it is not run from its own folder.
std::filesystem::path installFolder() {
    if (std::filesystem::exists("data")) return {};
    std::filesystem::path folder;
    if (const char* base = SDL_GetBasePath()) folder = base;  // SDL keeps it: not to be freed
    if (!folder.empty() && std::filesystem::exists(folder / "data")) return folder;
    return {};
}

}

Options parseOptions(int argc, char** argv) {
    Options o;
    std::filesystem::path install = installFolder();
    o.settings.engineData = install / o.settings.engineData;
    o.settings.games = install / o.settings.games;
    std::filesystem::path config = install / "openmugen.cfg";
    if (std::filesystem::exists(config))
        for (const Section& s : parseIni(config)) {
            if (!s.get("mugen").empty()) o.settings.mugen = unquote(s.get("mugen"));
            if (!s.get("motif").empty()) o.settings.motif = unquote(s.get("motif"));
        }
    o.settings.config = config;
    loadOptions(o.settings, config);
    if (const char* directory = std::getenv("MUGEN_DIR"); directory && *directory) o.settings.mugen = directory;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (++i >= argc) throw std::runtime_error("missing value for " + a);
            return argv[i];
        };
        if (a == "--p1") o.p1 = value();
        else if (a == "--p2") o.p2 = value();
        else if (a == "--stage") o.stage = value();
        else if (a == "--data") o.settings.engineData = value();
        else if (a == "--mugen") o.settings.mugen = value();
        else if (a == "--frames") o.frames = std::stoi(value());
        else if (a == "--seed") o.seed = static_cast<uint32_t>(std::stoul(value()));
        else if (a == "--screenshot") o.screenshot = value();
        else if (a == "--script") o.script = value();
        else if (a == "--motif") o.settings.motif = value();
        else if (a == "--headless") o.headless = true;
        else if (a == "--fullscreen") o.fullscreen = true;
        else if (a == "--boxes") o.boxes = true;
        else if (a == "--debug") o.debug = true;
        else if (a == "--test") o.test = value();
        else if (a == "--fast") o.fast = true;
        else if (a == "--check") o.check.push_back(value());
        else if (a == "--inspect") o.settings.inspect = value();
        else throw std::runtime_error("unknown option " + a);
    }
    if (!o.settings.mugen.empty() && !std::filesystem::exists(o.settings.mugen / "data"))
        throw std::runtime_error("no MUGEN installation in " + o.settings.mugen.string());
    if (o.p2.empty()) o.p2 = o.p1;
    return o;
}

App::App(const Options& options, std::unique_ptr<Game> game)
    : options_(options), game_(std::move(game)), video_(options.headless, options.fullscreen),
      script_(parseScript(options.script)), boxes_(options.boxes), debug_(options.debug),
      frequency_(SDL_GetPerformanceFrequency()), next_(SDL_GetPerformanceCounter()), measured_(next_) {
    if (!options.test.empty())
        test_ = std::make_unique<TestPlayer>(options.test, game_->settings, options.stage, options.fast);
}

App::~App() {
    for (SDL_Gamepad* c : pads_) SDL_CloseGamepad(c);
}

bool App::frame() {
    Game& game = *game_;
    Uint64 started = SDL_GetPerformanceCounter();
    SDL_Event e;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_EVENT_QUIT) running_ = false;
        // Pads already connected when SDL starts are reported as added too.
        if (e.type == SDL_EVENT_GAMEPAD_ADDED)
            if (SDL_Gamepad* c = SDL_OpenGamepad(e.gdevice.which)) pads_.push_back(c);
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED) {
            SDL_Gamepad* gone = SDL_GetGamepadFromID(e.gdevice.which);
            std::erase(pads_, gone);
            if (gone) SDL_CloseGamepad(gone);
        }
        if (game.typing()) {
            if (e.type == SDL_EVENT_TEXT_INPUT) game.typeText(e.text.text);
            if (e.type != SDL_EVENT_KEY_DOWN) continue;
            if (e.key.scancode == SDL_SCANCODE_BACKSPACE) game.eraseText();
            if (e.key.scancode == SDL_SCANCODE_RETURN || e.key.scancode == SDL_SCANCODE_KP_ENTER) game.endTyping(true);
            if (e.key.scancode == SDL_SCANCODE_ESCAPE) game.endTyping(false);
        } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat && game.bindingKey()) {
            if (e.key.scancode == SDL_SCANCODE_ESCAPE) game.back();
            else game.bindKey(SDL_GetScancodeName(e.key.scancode));
        } else if (e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat) {
            switch (e.key.scancode) {
                case SDL_SCANCODE_ESCAPE:
                    if (test_) running_ = false;
                    else game.back();
                    break;
                case SDL_SCANCODE_F: debug_ = !debug_; break;
                case SDL_SCANCODE_F1: boxes_ = !boxes_; break;
                case SDL_SCANCODE_F2:
                    if (test_) test_->restartCase();
                    else game.restart();
                    break;
                case SDL_SCANCODE_F3: paused_ = !paused_; break;
                case SDL_SCANCODE_F4: single_ = true; break;
                case SDL_SCANCODE_F11: video_.toggleFullscreen(); break;
                default: break;
            }
        }
    }
    if (SDL_Window* window = SDL_GetKeyboardFocus(); window && SDL_TextInputActive(window) != game.typing()) {
        if (game.typing()) SDL_StartTextInput(window);
        else SDL_StopTextInput(window);
    }
    if (!paused_ || single_) {
        Keys keys;
        keys.first = readKeyboard(0, game.settings.keys[0]) | readPad(pads_.empty() ? nullptr : pads_[0]);
        keys.second = readKeyboard(1, game.settings.keys[1]) | readPad(pads_.size() > 1 ? pads_[1] : nullptr);
        if (!script_.empty()) keys = {frame_ < static_cast<int>(script_.size()) ? script_[frame_] : uint16_t{0}, 0};
        audio_.volume = game.settings.volume;
        audio_.musicVolume = game.settings.musicVolume;
        if (!test_) updateMusic(game.music());
        if (test_) {
            test_->step();
            for (const Sound& s : test_->takeSounds()) audio_.play(s);
        } else {
            game.step(keys);
            for (const Sound& s : game.takeSounds()) audio_.play(s);
        }
        single_ = false;
        ++frame_;
    }
    video_.begin();
    if (test_) test_->draw(video_, game, boxes_ || debug_);
    else game.draw(video_, boxes_ || debug_);
    if (debug_)
        drawDebug(video_, test_ ? &test_->match() : game.match(),
                  {fps_, workTime_, frame_, paused_, boxes_ || debug_, test_ ? "TEST" : game.screenName()});
    if (paused_)
        video_.text(nullptr, "PAUSE", video_.width / 2, video_.height / 4, 0, 0, {255, 255, 255, 255},
                    3 * video_.height / 240);
    workTime_ = (SDL_GetPerformanceCounter() - started) * 1000.0 / frequency_;
    video_.present();
    ++drawn_;
    Uint64 elapsed = SDL_GetPerformanceCounter() - measured_;
    if (elapsed >= frequency_ / 2) {
        fps_ = drawn_ * static_cast<double>(frequency_) / elapsed;
        drawn_ = 0;
        measured_ += elapsed;
    }
    if (options_.frames > 0 && frame_ >= options_.frames) running_ = false;
    if (test_ && test_->finished() && (options_.fast || options_.headless)) running_ = false;
    return running_ && !game.quitting();
}

bool App::due() {
    Uint64 now = SDL_GetPerformanceCounter();
    if (next_ > now + frequency_ / 240) return false;
    next_ += frequency_ / 60;
    if (next_ < now) next_ = now;
    return true;
}

void App::wait() {
    if (options_.headless || (test_ && options_.fast)) return;
    next_ += frequency_ / 60;
    Uint64 now = SDL_GetPerformanceCounter();
    if (next_ > now) SDL_Delay(static_cast<Uint32>((next_ - now) * 1000 / frequency_));
    else next_ = now;
}

void App::finish() {
    if (!options_.screenshot.empty()) video_.screenshot(options_.screenshot);
    if (options_.headless && game_->match()) {
        for (int i = 0; i < 2; ++i) {
            Fighter& f = game_->match()->fighter(i);
            std::printf("p%d state=%d anim=%d life=%d power=%d x=%.1f y=%.1f\n", i + 1, f.stateNo, f.anim, f.life,
                        f.power, f.x, f.y);
            for (const std::string& u : f.unsupported) std::printf("p%d unsupported %s\n", i + 1, u.c_str());
        }
    }
}

int runCheck(const Options& options) {
    std::cout << "OpenMugen " << OM_VERSION << '\n';  // which engine checked, for bug reports
    Game game(options.settings);
    return game.check(options.check, std::cout) == 0 ? 0 : 1;
}

std::unique_ptr<App> startApp(const Options& options) {
    if (options.seed) seedRandom(*options.seed);
    auto game = std::make_unique<Game>(options.settings);
    if (!options.p1.empty()) game->fightNow(options.p1, options.p2, options.stage);

    if (options.headless) {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "dummy");
        SDL_SetHint(SDL_HINT_AUDIO_DRIVER, "dummy");
    }
    SDL_SetMainReady();  // main is our own (SDL_MAIN_HANDLED), so tell SDL it is set up
    // SDL3 returns true on success, where SDL2 returned 0.
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) throw std::runtime_error(SDL_GetError());
    return std::make_unique<App>(options, std::move(game));
}

// Starts the music the game wants when it changes. Music that can't be read is reported once and not played.
void App::updateMusic(const MusicCue& wanted) {
    if (wanted == music_) return;
    music_ = wanted;
    if (wanted.file.empty()) return audio_.playMusic(nullptr, false, 0);
    try {
        auto music = std::make_shared<Music>(loadMusic(wanted.file, wanted.loopStart, wanted.loopEnd));
        audio_.playMusic(std::move(music), wanted.loop, wanted.volume);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "music: %s: %s\n", wanted.file.string().c_str(), e.what());
        audio_.playMusic(nullptr, false, 0);
    }
}

}
