// SPDX-License-Identifier: MIT

#pragma once

#include <QString>
#include <QWidget>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <mugen/document/states.hpp>
#include <mugen/formats/diagnostic.hpp>

class QComboBox;
class QListWidget;
class QTableWidget;
class QUndoStack;

namespace om::editor {
class TextFiles;
}

namespace om::editor {

// The States tab: a character's CNS, ST and CMD files, their statedefs, each one's parameters and controllers, and a
// controller's entries to edit. Edits go on the window's undo stack. What the game would find wrong (checkStates) is
// shown in red where it is, with the message as the tooltip, and follows the edits.
class StatesPage : public QWidget {
    Q_OBJECT

public:
    StatesPage(TextFiles* files, QUndoStack* undo, QWidget* parent = nullptr);

    // Shows the files' states, in the order the game reads the files: after they were opened.
    void open();

    void selectFile(int index);
    void selectState(int index);       // in the file's statedefs
    void selectController(int row);    // 0: the statedef's parameters; then its controllers
    bool showState(int number);        // the first statedef of that number, its first controller chosen
    void addEntry(const QString& key, const QString& value);  // to what is shown
    void addController();              // a Null controller after the one shown, or first in the state

signals:
    void message(const QString& text);
    void edited();  // an edit was applied, undone or redone: the window shows this tab

private:
    TextFiles* files_;
    std::vector<StatesDocument> docs_;  // the files' text as states, kept in step with it
    std::vector<std::vector<Diagnostic>> problems_;  // each file's, kept in step with it too
    int file_ = -1;
    int state_ = -1;
    int row_ = -1;
    bool filling_ = false;
    QUndoStack* undo_;

    QComboBox* fileList_ = nullptr;
    QListWidget* stateList_ = nullptr;
    QListWidget* controllerList_ = nullptr;
    QTableWidget* entries_ = nullptr;

    void read(int file);  // the file's text as states, and its problems
    // The messages of the shown file's problems on these lines (from 0), one a line; empty when there are none.
    QString problemsOn(const std::vector<size_t>& lines) const;
    void fillStates();
    void fillControllers();
    void fillEntries();
    std::optional<StatesDocument::State> state() const;
    std::optional<size_t> header() const;  // the line of what is shown: the statedef or the controller
    std::vector<size_t> entryLines() const;
    // Applies an edit to a copy of the file and, if it works, puts it on the undo stack; then shows row.
    void edit(const QString& label, const std::function<std::optional<int>(StatesDocument&)>& change);
    void editValue(int row, int column);
    void removeController();
    void moveController(bool down);
    void removeEntry();
    void changed(int file);                  // a file's text changed: read it again, keeping what is shown
    void show(int file, int state, int row);  // after an edit, done or undone
};

}
