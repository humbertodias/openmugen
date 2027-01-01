// SPDX-License-Identifier: MIT

#pragma once

#include <QWidget>
#include <functional>
#include <string>

#include <mugen/document/air.hpp>

class QLabel;
class QListWidget;
class QTableWidget;

namespace om::editor {

// A stage's animations, the [Begin Action n] of its DEF, as the game reads them: the actions, and the elements of the
// one chosen, each field edited in its cell. Each edit is handed to the window as the DEF's new text, with a label for
// its undo, and comes back through setText.
class StageAnimations : public QWidget {
    Q_OBJECT

public:
    explicit StageAnimations(QWidget* parent = nullptr);

    // The stage DEF as it is now: the list is filled again, keeping the action chosen by its number.
    void setText(const std::string& text);
    void setEdit(std::function<void(const QString& label, const std::string& text)> edit) { edit_ = std::move(edit); }
    void selectAction(int number);  // the first of that number, if any
    int currentAction() const;      // its number, -1 for none

    void addAction(int number);  // with one element, at the end; a number already used is refused
    void removeAction();         // the one chosen
    void insertElement();        // a copy of the element chosen after it, or a first one
    void removeElement();        // the one chosen

    enum Column { Group, Number, X, Y, Time, Flip, Blend };

signals:
    void message(const QString& text);

private:
    AirDocument air_;
    std::vector<AirDocument::Action> actions_;
    std::function<void(const QString&, const std::string&)> edit_;
    bool filling_ = false;

    QListWidget* list_ = nullptr;
    QTableWidget* table_ = nullptr;

    void showElements();
    void editCell(int row, int column);
    const AirDocument::Action* chosen() const;
    // Applies change to a copy of the animations' document and hands its text on; a change the document refuses
    // (std::invalid_argument) is told instead.
    void change(const QString& label, const std::function<void(AirDocument&)>& change);
};

}
