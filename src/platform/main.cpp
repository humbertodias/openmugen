// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

// Desktop entry point: runs the frames in a loop, paced at 60 Hz.

#include <iostream>

#include "app.hpp"

int main(int argc, char** argv) {
    try {
        std::unique_ptr<om::App> app = om::startApp(om::parseOptions(argc, argv));
        while (app->frame()) app->wait();
        app->finish();
        int status = app->exitCode();
        app.reset();
        SDL_Quit();
        return status;
    } catch (const std::exception& e) {
        std::cerr << "OpenMugen: " << e.what() << '\n';
        return 1;
    }
}
