// SPDX-License-Identifier: MIT

#include "dialogs.hpp"

#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <climits>

namespace om::editor {

void warn(QWidget* parent, const QString& title, const QString& text) {
    auto* box = new QMessageBox(QMessageBox::Warning, title, text, QMessageBox::Ok, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

void askText(QWidget* parent, const QString& title, const QString& label, const QString& value,
             std::function<void(const QString&)> then) {
    auto* dialog = new QInputDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(title);
    dialog->setLabelText(label);
    dialog->setTextValue(value);
    QObject::connect(dialog, &QInputDialog::textValueSelected, dialog, std::move(then));
    dialog->open();
}

void askNumber(QWidget* parent, const QString& title, const QString& label, int value, std::function<void(int)> then) {
    auto* dialog = new QInputDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(title);
    dialog->setLabelText(label);
    dialog->setInputMode(QInputDialog::IntInput);
    dialog->setIntRange(0, INT_MAX);
    dialog->setIntValue(value);
    QObject::connect(dialog, &QInputDialog::intValueSelected, dialog, std::move(then));
    dialog->open();
}

void askChoice(QWidget* parent, const QString& title, const QString& label, const QStringList& items,
               std::function<void(int)> then) {
    auto* dialog = new QInputDialog(parent);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle(title);
    dialog->setLabelText(label);
    dialog->setComboBoxItems(items);
    dialog->setComboBoxEditable(false);
    QObject::connect(
        dialog, &QInputDialog::textValueSelected, dialog,
        [items, then = std::move(then)](const QString& text) { then(static_cast<int>(items.indexOf(text))); });
    dialog->open();
}

void askToSave(QWidget* parent, const QString& question, std::function<void(bool)> then) {
    auto* box = new QMessageBox(QMessageBox::Question, QObject::tr("Unsaved changes"), question,
                                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    QObject::connect(box, &QMessageBox::finished, box, [box, then = std::move(then)](int) {
        auto answer = box->standardButton(box->clickedButton());
        if (answer == QMessageBox::Save) then(true);
        else if (answer == QMessageBox::Discard) then(false);
    });
    box->open();
}

}
