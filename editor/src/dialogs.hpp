// SPDX-License-Identifier: MIT

#pragma once

#include <QString>
#include <QStringList>
#include <functional>

class QWidget;

namespace om::editor {

// Dialogs that don't wait for their answer: it comes to a function instead. In the browser, Qt for WebAssembly can't
// run a dialog's own event loop (exec), so the editor opens every dialog this way, on every system alike.

void warn(QWidget* parent, const QString& title, const QString& text);
void askText(QWidget* parent, const QString& title, const QString& label, const QString& value,
             std::function<void(const QString&)> then);
void askNumber(QWidget* parent, const QString& title, const QString& label, int value, std::function<void(int)> then);
// The editor's name and version (OM_VERSION, see tools/version.cmake), its licence and where it comes from.
void about(QWidget* parent);
// One of items, the first chosen at first: then gets its index.
void askChoice(QWidget* parent, const QString& title, const QString& label, const QStringList& items,
               std::function<void(int)> then);
// A file to choose, asked as text: then(true) when the user chooses to pick it (from that click, as a browser wants
// for its file dialog), then(false) to go on without it.
void askFile(QWidget* parent, const QString& title, const QString& text, std::function<void(bool choose)> then);
// Unsaved changes, asked as question: then(true) to save them, then(false) to drop them; nothing when the user cancels.
void askToSave(QWidget* parent, const QString& question, std::function<void(bool save)> then);

}
