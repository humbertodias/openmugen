// SPDX-License-Identifier: MIT

// Web entry point (Qt for WebAssembly): the editor opens the page's own copy of Kung Fu Man (see
// editor/CMakeLists.txt); the user's characters are uploaded from File > Open character. The desktop's entry point is
// main.cpp.

#include <QApplication>

#include "main_window.hpp"
#include "openmugen_version.hpp"

int main(int argc, char** argv) {
    // exec() gives the page back its control by throwing past main, and the editor runs on from the browser's events.
    // With native Wasm exceptions that throw runs the destructors of what main holds, so the application (with its
    // arguments) and the window live on the heap, as long as the page.
    static int arguments = argc;
    new QApplication(arguments, argv);
    QApplication::setApplicationName("OpenMugen Editor");
    QApplication::setApplicationVersion(OM_VERSION);
    auto* window = new om::editor::MainWindow;
    window->openCharacter("/chars/kfm/kfm.def");
    window->show();
    return QApplication::exec();
}
