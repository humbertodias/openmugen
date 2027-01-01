// SPDX-License-Identifier: MIT

#pragma once

#include <QUndoCommand>
#include <functional>

namespace om::editor {

// An edit on the window's undo stack as two functions: one makes it, the other takes it back.
class CallEdit : public QUndoCommand {
public:
    CallEdit(const QString& label, std::function<void()> redo, std::function<void()> undo)
        : QUndoCommand(label), redo_(std::move(redo)), undo_(std::move(undo)) {}
    void redo() override { redo_(); }
    void undo() override { undo_(); }

private:
    std::function<void()> redo_;
    std::function<void()> undo_;
};

}
