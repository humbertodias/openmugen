// SPDX-License-Identifier: MIT

#include "dialogs.hpp"

#include <QInputDialog>
#include <QMessageBox>
#include <QPushButton>
#include <climits>

#include "openmugen_version.hpp"

namespace om::editor {

void warn(QWidget* parent, const QString& title, const QString& text) {
    auto* box = new QMessageBox(QMessageBox::Warning, title, text, QMessageBox::Ok, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    box->open();
}

void about(QWidget* parent) {
    auto* box = new QMessageBox(QMessageBox::Information, QObject::tr("About OpenMugen Editor"),
                                QObject::tr("<b>OpenMugen Editor</b> %1<br><br>"
                                            "Edits MUGEN characters and stages. MIT licence; built with Qt %2.<br>"
                                            "<a href=\"https://github.com/humbertodias/openmugen\">"
                                            "github.com/humbertodias/openmugen</a>")
                                    .arg(OM_VERSION, qVersion()),
                                QMessageBox::Ok, parent);
    box->setObjectName("about");
    box->setTextFormat(Qt::RichText);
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

void askFile(QWidget* parent, const QString& title, const QString& text, std::function<void(bool)> then) {
    auto* box = new QMessageBox(QMessageBox::Question, title, text, QMessageBox::NoButton, parent);
    box->setAttribute(Qt::WA_DeleteOnClose);
    QPushButton* choose = box->addButton(QObject::tr("Choose file..."), QMessageBox::AcceptRole);
    box->addButton(QObject::tr("Skip"), QMessageBox::RejectRole);
    QObject::connect(box, &QMessageBox::finished, box,
                     [box, choose, then = std::move(then)](int) { then(box->clickedButton() == choose); });
    box->open();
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
