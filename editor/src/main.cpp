// SPDX-License-Identifier: MIT

// openmugen-editor [--version] [character.def | stage.def] [--action n] [--tick t] [--palette n] [--tab name] [--state
// n] [--stage stage.def] [--screenshot file.png]
// With --screenshot, the window is drawn to the file and the editor quits (QT_QPA_PLATFORM=offscreen needs no display),
// for documentation and checks. --stage opens a stage with the character standing in it, and --screenshot draws that.

#include <QApplication>
#include <QCommandLineParser>
#include <QDockWidget>
#include <QTimer>

#include <mugen/document/stage.hpp>

#include "main_window.hpp"
#include "openmugen_version.hpp"
#include "paths.hpp"
#include "stage_window.hpp"

int main(int argc, char** argv) {
    QApplication app(argc, argv);
    QApplication::setApplicationName("OpenMugen Editor");
    QApplication::setApplicationVersion(OM_VERSION);
    QCommandLineParser parser;
    parser.setApplicationDescription("Edits MUGEN characters' animations.");
    parser.addHelpOption();
    parser.addVersionOption();  // "OpenMugen Editor <version>"
    parser.addPositionalArgument("character", "The character's or stage's DEF file to open.");
    QCommandLineOption action("action", "The action to show.", "n");
    QCommandLineOption tick("tick", "The tick of the action to show, paused.", "t");
    QCommandLineOption palette("palette", "The palette to show the character in.", "n");
    QCommandLineOption tab(
        "tab", "The tab to show: animations, character, states, commands, constants, sprites or sounds.", "name");
    QCommandLineOption state("state", "The statedef to show in the States tab.", "n");
    QCommandLineOption screenshot("screenshot", "Draw the window to this PNG and quit.", "file");
    QCommandLineOption stageOption("stage", "A stage to open with the character standing in it.", "stage.def");
    parser.addOptions({action, tick, palette, tab, state, screenshot, stageOption});
    parser.process(app);

    if (!parser.positionalArguments().isEmpty()) {
        const QString def = parser.positionalArguments().first();
        bool stage = false;
        try {
            stage = om::StageDocument::load(om::editor::pathOf(def)).isStage();
        } catch (const std::exception&) {
        }
        if (stage) {
            om::editor::StageWindow view;
            if (!view.openStage(def) && parser.isSet(screenshot)) return 1;
            if (parser.isSet(tick)) view.setTick(parser.value(tick).toInt());
            // A stage's Sprites panel, next to its properties.
            if (parser.value(tab) == "sprites" || parser.value(tab) == "animations")
                if (auto* dock = view.findChild<QDockWidget*>(parser.value(tab) + "Dock")) dock->raise();
            view.resize(900, 640);
            view.show();
            if (parser.isSet(screenshot))
                QTimer::singleShot(200,
                                   [&] { QApplication::exit(view.saveScreenshot(parser.value(screenshot)) ? 0 : 1); });
            return QApplication::exec();
        }
    }

    om::editor::MainWindow window;
#ifdef Q_OS_WASM
    // The page's own copy of Kung Fu Man (see editor/CMakeLists.txt), to start with.
    window.openCharacter("/chars/kfm/kfm.def");
#endif
    if (!parser.positionalArguments().isEmpty() && !window.openCharacter(parser.positionalArguments().first()) &&
        parser.isSet(screenshot))
        return 1;
    if (parser.isSet(palette)) window.choosePalette(parser.value(palette).toInt());
    if (parser.isSet(tab)) window.showTab(parser.value(tab));
    if (parser.isSet(state)) window.showState(parser.value(state).toInt());
    if (parser.isSet(action)) window.selectAction(parser.value(action).toInt());
    if (parser.isSet(tick)) window.setTick(parser.value(tick).toInt());
    window.show();
    if (parser.isSet(stageOption)) {
        om::editor::StageWindow* view = window.openStageWindow(parser.value(stageOption));
        if (!view) return parser.isSet(screenshot) ? 1 : 0;
        if (parser.isSet(tick)) view->setTick(parser.value(tick).toInt());
        view->resize(900, 640);
        if (parser.isSet(screenshot))
            QTimer::singleShot(
                200, [&, view] { QApplication::exit(view->saveScreenshot(parser.value(screenshot)) ? 0 : 1); });
        return QApplication::exec();
    }
    if (parser.isSet(screenshot)) {
        // Once the window is laid out and drawn.
        QTimer::singleShot(200, [&] { QApplication::exit(window.saveScreenshot(parser.value(screenshot)) ? 0 : 1); });
    }
    return QApplication::exec();
}
