// SPDX-License-Identifier: MIT

#pragma once

#include <QString>
#include <QWidget>
#include <functional>

#include <mugen/document/commands.hpp>

class QLabel;
class QLineEdit;
class QTableWidget;
class QUndoStack;

namespace om::editor {

class TextFiles;

// The Commands tab: the CMD's [Command] sections, each with its name, keys, time and buffer time and how the game
// reads them, and the [Defaults] those come from. Edits go on the window's undo stack, through the shared files.
class CommandsPage : public QWidget {
    Q_OBJECT

public:
    CommandsPage(TextFiles* files, QUndoStack* undo, QWidget* parent = nullptr);

    void open(int file);  // the CMD among the files, or -1 when the character has none
    void selectCommand(int row);
    void addCommand();     // after the last one
    void removeCommand();  // the one chosen

    enum Column { Name, Keys, Time, Buffer, ReadAs };

signals:
    void message(const QString& text);
    void edited();  // an edit was applied, undone or redone: the window shows this tab

private:
    TextFiles* files_;
    QUndoStack* undo_;
    int file_ = -1;
    CommandsDocument doc_;
    bool filling_ = false;

    QLabel* note_ = nullptr;
    QLineEdit* defaultTime_ = nullptr;
    QLineEdit* defaultBuffer_ = nullptr;
    QTableWidget* table_ = nullptr;

    void fill();
    void changed(int file);
    void edit(const QString& label, int row, const std::function<int(CommandsDocument&)>& change);
    void editCell(int row, int column);
    void editDefault(const char* key, QLineEdit* line);
};

}
