// SPDX-License-Identifier: MIT

#pragma once

#include <QString>
#include <QWidget>
#include <cstdint>
#include <functional>
#include <vector>

#include <mugen/document/commands.hpp>
#include <mugen/game/command.hpp>

class QLabel;
class QLineEdit;
class QTableWidget;
class QUndoStack;

namespace om::editor {

class TextFiles;

// Keys held tick by tick, typed to try the commands: groups split by commas or spaces, each the keys held together
// joined by '+' (U, D, F, B, UF, UB, DF, DB, a, b, c, x, y, z, s) or '.' for none, with *N to hold them N ticks. The
// player faces right. Empty, with error set, when a group can't be read.
std::vector<uint16_t> parseTicks(const QString& text, QString* error);
// The ticks, from 1, at which the game would have the command active after those keys, as Fighter::readInput.
std::vector<int> activeTicks(const Command& command, const std::vector<uint16_t>& ticks);
// Ticks as "3, 7-9".
QString tickList(const std::vector<int>& ticks);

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

    enum Column { Name, Keys, Time, Buffer, ReadAs, Active };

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
    QLineEdit* tryKeys_ = nullptr;
    QLabel* tryNote_ = nullptr;

    void fill();
    void tryCommands();  // fills the Active column from the keys typed to try
    void changed(int file);
    void edit(const QString& label, int row, const std::function<int(CommandsDocument&)>& change);
    void editCell(int row, int column);
    void editDefault(const char* key, QLineEdit* line);
};

}
