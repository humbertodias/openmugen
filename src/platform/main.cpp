// SPDX-License-Identifier: MIT

// Desktop entry point: runs the frames in a loop, paced at 60 Hz.

#include <cstring>
#include <iostream>

#include "app.hpp"
#include "openmugen_version.hpp"

int main(int argc, char** argv) {
    if (argc == 2 && std::strcmp(argv[1], "--version") == 0) {
        std::cout << "OpenMugen " << OM_VERSION << '\n';
        return 0;
    }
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
        // With the version, for bug reports.
        std::cerr << "OpenMugen " << OM_VERSION << ": " << e.what() << '\n';
        return 1;
    }
}
