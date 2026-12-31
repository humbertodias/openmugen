// SPDX-License-Identifier: MIT

// Desktop entry point: runs the frames in a loop, paced at 60 Hz.

#include <iostream>

#include "app.hpp"

int main(int argc, char** argv) {
    try {
        om::Options options = om::parseOptions(argc, argv);
        if (!options.check.empty()) return om::runCheck(options);
        std::unique_ptr<om::App> app = om::startApp(options);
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
