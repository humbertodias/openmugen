// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include <SDL.h>

#include <cstdio>
#include <cstdlib>
#include <iostream>
#include <string>
#include <vector>

#include "debug.hpp"
#include "audio.hpp"
#include "input.hpp"
#include "menu.hpp"
#include "text.hpp"
#include "video.hpp"

namespace {

struct Options {
    om::Settings settings;
    std::string p1;
    std::string p2;
    std::string stage = "dojo";
    std::string screenshot;
    std::string script;
    int frames = 0;
    bool headless = false;
    bool fullscreen = false;
    bool boxes = false;
    bool debug = false;
};

Options parse(int argc, char** argv) {
    Options o;
    if (std::filesystem::exists("openmugen.cfg"))
        for (const om::Section& s : om::parseIni("openmugen.cfg")) {
            if (!s.get("mugen").empty()) o.settings.mugen = om::unquote(s.get("mugen"));
            if (!s.get("motif").empty()) o.settings.motif = om::unquote(s.get("motif"));
        }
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
        else if (a == "--screenshot") o.screenshot = value();
        else if (a == "--script") o.script = value();
        else if (a == "--motif") o.settings.motif = value();
        else if (a == "--headless") o.headless = true;
        else if (a == "--fullscreen") o.fullscreen = true;
        else if (a == "--boxes") o.boxes = true;
        else if (a == "--debug") o.debug = true;
        else throw std::runtime_error("unknown option " + a);
    }
    if (!o.settings.mugen.empty() && !std::filesystem::exists(o.settings.mugen / "data"))
        throw std::runtime_error("no MUGEN installation in " + o.settings.mugen.string());
    if (o.p2.empty()) o.p2 = o.p1;
    return o;
}

int run(const Options& options) {
    om::Game game(options.settings);
    if (!options.p1.empty()) game.fightNow(options.p1, options.p2, options.stage);

    if (options.headless) {
        SDL_setenv("SDL_VIDEODRIVER", "dummy", 1);
        SDL_setenv("SDL_AUDIODRIVER", "dummy", 1);
    }
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMECONTROLLER) != 0)
        throw std::runtime_error(SDL_GetError());
    {
        om::Video video(options.headless, options.fullscreen);
        om::Audio audio;
        std::vector<SDL_GameController*> pads;
        std::vector<uint16_t> script = om::parseScript(options.script);
        bool running = true;
        bool paused = false;
        bool boxes = options.boxes;
        bool single = false;
        bool debug = options.debug;
        double fps = 0;
        double workTime = 0;
        int drawn = 0;
        int frame = 0;
        Uint64 frequency = SDL_GetPerformanceFrequency();
        Uint64 next = SDL_GetPerformanceCounter();
        Uint64 measured = next;
        while (running && !game.quitting()) {
            Uint64 started = SDL_GetPerformanceCounter();
            SDL_Event e;
            while (SDL_PollEvent(&e)) {
                if (e.type == SDL_QUIT) running = false;
                if (e.type == SDL_CONTROLLERDEVICEADDED)
                    if (SDL_GameController* c = SDL_GameControllerOpen(e.cdevice.which)) pads.push_back(c);
                if (e.type == SDL_CONTROLLERDEVICEREMOVED) {
                    SDL_GameController* gone = SDL_GameControllerFromInstanceID(e.cdevice.which);
                    std::erase(pads, gone);
                    if (gone) SDL_GameControllerClose(gone);
                }
                if (e.type == SDL_KEYDOWN && !e.key.repeat) {
                    switch (e.key.keysym.scancode) {
                        case SDL_SCANCODE_ESCAPE: game.back(); break;
                        case SDL_SCANCODE_F: debug = !debug; break;
                        case SDL_SCANCODE_F1: boxes = !boxes; break;
                        case SDL_SCANCODE_F2: game.restart(); break;
                        case SDL_SCANCODE_F3: paused = !paused; break;
                        case SDL_SCANCODE_F4: single = true; break;
                        case SDL_SCANCODE_F11: video.toggleFullscreen(); break;
                        default: break;
                    }
                }
            }
            if (!paused || single) {
                om::Keys keys;
                keys.first = om::readKeyboard(0) | om::readPad(pads.empty() ? nullptr : pads[0]);
                keys.second = om::readKeyboard(1) | om::readPad(pads.size() > 1 ? pads[1] : nullptr);
                if (!script.empty()) keys = {frame < static_cast<int>(script.size()) ? script[frame] : uint16_t{0}, 0};
                game.step(keys);
                audio.volume = game.settings.volume;
                for (const om::Sound& s : game.takeSounds()) audio.play(s);
                single = false;
                ++frame;
            }
            video.begin();
            game.draw(video, boxes || debug);
            if (debug)
                om::drawDebug(video, game.match(),
                              {fps, workTime, frame, paused, boxes || debug, game.screenName()});
            if (paused)
                video.text(nullptr, "PAUSE", video.width / 2, video.height / 4, 0, 0, {255, 255, 255, 255},
                           3 * video.height / 240);
            workTime = (SDL_GetPerformanceCounter() - started) * 1000.0 / frequency;
            video.present();
            ++drawn;
            Uint64 elapsed = SDL_GetPerformanceCounter() - measured;
            if (elapsed >= frequency / 2) {
                fps = drawn * static_cast<double>(frequency) / elapsed;
                drawn = 0;
                measured += elapsed;
            }
            if (options.frames > 0 && frame >= options.frames) running = false;
            if (!options.headless) {
                next += frequency / 60;
                Uint64 now = SDL_GetPerformanceCounter();
                if (next > now) SDL_Delay(static_cast<Uint32>((next - now) * 1000 / frequency));
                else next = now;
            }
        }
        if (!options.screenshot.empty()) video.screenshot(options.screenshot);
        for (SDL_GameController* c : pads) SDL_GameControllerClose(c);
        if (options.headless && game.match()) {
            for (int i = 0; i < 2; ++i) {
                om::Fighter& f = game.match()->fighter(i);
                std::printf("p%d state=%d anim=%d life=%d power=%d x=%.1f y=%.1f\n", i + 1, f.stateNo, f.anim, f.life,
                            f.power, f.x, f.y);
                for (const std::string& u : f.unsupported) std::printf("p%d unsupported %s\n", i + 1, u.c_str());
            }
        }
    }
    SDL_Quit();
    return 0;
}

}

int main(int argc, char** argv) {
    try {
        return run(parse(argc, argv));
    } catch (const std::exception& e) {
        std::cerr << "OpenMugen: " << e.what() << '\n';
        return 1;
    }
}
