// SPDX-License-Identifier: MIT

#pragma once

#include <QString>
#include <QWidget>
#include <functional>
#include <string>
#include <vector>

#include <mugen/document/ini.hpp>

class QLineEdit;
class QTableWidget;
class QUndoStack;

namespace om::editor {

class TextFiles;

// The Constants tab: the [Data], [Size], [Velocity] and [Movement] constants as the game keeps them across the
// character's CNS, ST and CMD files (the first of each key, in the order it reads the files), each with the file and
// line it comes from, the constants the game sets itself when no file does, and what the game does with each
// (constantUses). Edits go on the window's undo stack,
// through the shared files.
class ConstantsPage : public QWidget {
    Q_OBJECT

public:
    ConstantsPage(TextFiles* files, QUndoStack* undo, QWidget* parent = nullptr);

    void open();  // after the files were opened
    // Sets a constant where the game reads it from, or in the first file (the CNS) when no file sets it.
    void setConstant(const QString& key, const QString& value);
    void removeConstant();  // the one chosen, when a file sets it
    int rowOf(const QString& key) const;  // -1 when it isn't shown

    enum Column { Key, Value, From, Use };

signals:
    void message(const QString& text);
    void edited();  // an edit was applied, undone or redone: the window shows this tab

private:
    struct Row {
        std::string key;
        std::string value;
        int file = -1;  // -1: the game's own value
        size_t line = 0;
    };
    TextFiles* files_;
    QUndoStack* undo_;
    std::vector<Row> rows_;
    bool filling_ = false;

    QTableWidget* table_ = nullptr;
    QLineEdit* newKey_ = nullptr;
    QLineEdit* newValue_ = nullptr;

    void fill(const QString& select);
    void edit(int file, const QString& label, const QString& select, const std::function<void(IniDocument&)>& change);
    void editCell(int row, int column);
};

}
