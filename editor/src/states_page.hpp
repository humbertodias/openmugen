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

class QComboBox;
class QListWidget;
class QTableWidget;
class QUndoStack;

namespace om::editor {

// The States tab: a character's CNS, ST and CMD files, their statedefs, each one's parameters and controllers, and a
// controller's entries to edit. Edits go on the window's undo stack.
class StatesPage : public QWidget {
    Q_OBJECT

public:
    StatesPage(QUndoStack* undo, QWidget* parent = nullptr);

    // The files to show, in the order the game reads them. Throws when one can't be read.
    void open(const std::vector<std::filesystem::path>& files);
    // Writes the files that changed; false, with the reason in error, when one can't be written.
    bool save(QString& error);

    void selectFile(int index);
    void selectState(int index);       // in the file's statedefs
    void selectController(int row);    // 0: the statedef's parameters; then its controllers
    bool showState(int number);        // the first statedef of that number, its first controller chosen
    void addEntry(const QString& key, const QString& value);  // to what is shown
    void addController();              // a Null controller after the one shown, or first in the state

    // An edit undone or redone: the file's text, and what to show.
    void setText(int file, const std::string& text, int state, int row);

signals:
    void message(const QString& text);
    void edited();  // an edit was applied, undone or redone: the window shows this tab

private:
    struct File {
        std::filesystem::path path;
        StatesDocument doc;
        std::string saved;  // its text as last read or saved: it is only written when it differs
    };
    std::vector<File> files_;
    int file_ = -1;
    int state_ = -1;
    int row_ = -1;
    bool filling_ = false;
    QUndoStack* undo_;

    QComboBox* fileList_ = nullptr;
    QListWidget* stateList_ = nullptr;
    QListWidget* controllerList_ = nullptr;
    QTableWidget* entries_ = nullptr;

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
};

}
