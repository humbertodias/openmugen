// SPDX-License-Identifier: MIT

#pragma once

#include <QString>
#include <functional>

class QWidget;

namespace om::editor {

// Dialogs that don't wait for their answer: it comes to a function instead. In the browser, Qt for WebAssembly can't
// run a dialog's own event loop (exec), so the editor opens every dialog this way, on every system alike.

void warn(QWidget* parent, const QString& title, const QString& text);
void askText(QWidget* parent, const QString& title, const QString& label, const QString& value,
             std::function<void(const QString&)> then);
void askNumber(QWidget* parent, const QString& title, const QString& label, int value, std::function<void(int)> then);
// Unsaved changes, asked as question: then(true) to save them, then(false) to drop them; nothing when the user cancels.
void askToSave(QWidget* parent, const QString& question, std::function<void(bool save)> then);

}
