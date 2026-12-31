// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

// Web entry point (Emscripten): the browser calls frame() on every animation frame.

#include <emscripten.h>

#include <iostream>

#include "app.hpp"

namespace {

void frame(void* data) {
    auto* app = static_cast<om::App*>(data);
    try {
        if (!app->due() || app->frame()) return;
        app->finish();
    } catch (const std::exception& e) {
        std::cerr << "OpenMugen: " << e.what() << '\n';
    }
    emscripten_cancel_main_loop();
    delete app;
    SDL_Quit();
    emscripten_run_script("if (typeof onGameExit === 'function') onGameExit();");
}

}

int main(int argc, char** argv) {
    try {
        // main returns as soon as the loop is set up, so the app lives on the heap and frame() frees it.
        emscripten_set_main_loop_arg(frame, om::startApp(om::parseOptions(argc, argv)).release(), 0, true);
        return 0;
    } catch (const std::exception& e) {
        std::cerr << "OpenMugen: " << e.what() << '\n';
        return 1;
    }
}
