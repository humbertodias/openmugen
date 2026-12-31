// SPDX-License-Identifier: MIT

// The editor driven as a person would: edits in the table and by dragging, undo, redo and save, on a copy of
// Kung Fu Man.

#include <QAction>
#include <QApplication>
#include <QListWidget>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <filesystem>
#include <string>

#include <mugen/document/air.hpp>
#include <mugen/formats/text.hpp>

#include "main_window.hpp"
#include "preview.hpp"

namespace {

QAction* actionWith(QWidget& window, QKeySequence::StandardKey key) {
    for (QAction* action : window.findChildren<QAction*>())
        if (action->shortcut() == QKeySequence(key)) return action;
    return nullptr;
}

int differentLines(const std::string& a, const std::string& b) {
    auto lines = [](const std::string& s) { return om::IniDocument::parse(s).lines(); };
    auto x = lines(a);
    auto y = lines(b);
    if (x.size() != y.size()) return -1;
    int count = 0;
    for (size_t i = 0; i < x.size(); ++i) count += x[i].text != y[i].text || x[i].end != y[i].end;
    return count;
}

}

class EditorTests : public QObject {
    Q_OBJECT

    std::filesystem::path folder_ = std::filesystem::temp_directory_path() / "om_editor_kfm";

private slots:
    void initTestCase() {
        std::filesystem::remove_all(folder_);
        std::filesystem::copy("data/chars/kfm", folder_, std::filesystem::copy_options::recursive);
    }
    void cleanupTestCase() { std::filesystem::remove_all(folder_); }

    void editsAndSaves() {
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(QString::fromStdString((folder_ / "kfm.def").string())));
        const std::string original = om::readFile(folder_ / "kfm.air");
        auto* table = window.findChild<QTableWidget*>();
        QVERIFY(table);
        window.selectAction(200);
        QCOMPARE(table->rowCount(), 5);
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("4"));
        QVERIFY(!window.windowTitle().contains('*'));

        // An edit in the table.
        table->item(2, om::AirDocument::Time)->setText("9");
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("9"));
        QVERIFY(window.windowTitle().contains('*'));

        // Undo and redo.
        QAction* undo = actionWith(window, QKeySequence::Undo);
        QAction* redo = actionWith(window, QKeySequence::Redo);
        QVERIFY(undo && redo);
        undo->trigger();
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("4"));
        QVERIFY(!window.windowTitle().contains('*'));
        redo->trigger();
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("9"));

        // A value that would break the line is refused and the cell goes back.
        table->item(2, om::AirDocument::Time)->setText("1,2");
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("9"));

        // Dragging the sprite moves the element shown.
        window.setTick(0);
        auto* preview = window.findChild<om::editor::Preview*>();
        QVERIFY(preview);
        emit preview->offsetDragged(5, -2);
        QCOMPARE(table->item(0, om::AirDocument::X)->text(), QString("5"));
        QCOMPARE(table->item(0, om::AirDocument::Y)->text(), QString("-2"));

        // Saving writes only the two lines changed, which the engine reads.
        QAction* save = actionWith(window, QKeySequence::Save);
        QVERIFY(save);
        save->trigger();
        QVERIFY(!window.windowTitle().contains('*'));
        const std::string saved = om::readFile(folder_ / "kfm.air");
        QCOMPARE(differentLines(original, saved), 2);
        const om::Animation punch = om::loadAnimations(folder_ / "kfm.air").at(200);
        QCOMPARE(punch.frames[2].time, 9);
        QCOMPARE(punch.frames[0].x, 5);
        QCOMPARE(punch.frames[0].y, -2);
    }

    void refusesABrokenCharacter() {
        om::editor::MainWindow window;
        std::filesystem::path def = folder_ / "broken.def";
        om::IniDocument::parse("[Files]\ncmd = kfm.cmd\n").save(def);
        // The warning box would wait for a click: close it as soon as it shows.
        QTimer::singleShot(0, [] {
            for (QWidget* w : QApplication::topLevelWidgets())
                if (w->inherits("QMessageBox")) w->close();
        });
        QVERIFY(!window.openCharacter(QString::fromStdString(def.string())));
    }
};

QTEST_MAIN(EditorTests)
#include "editor_tests.moc"
