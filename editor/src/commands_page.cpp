// SPDX-License-Identifier: MIT

#include "commands_page.hpp"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QUndoStack>
#include <QVBoxLayout>
#include <algorithm>
#include <stdexcept>
#include <tuple>

#include <mugen/game/command.hpp>

#include "paths.hpp"
#include "text_files.hpp"

namespace om::editor {

CommandsPage::CommandsPage(TextFiles* files, QUndoStack* undo, QWidget* parent)
    : QWidget(parent), files_(files), undo_(undo) {
    connect(files_, &TextFiles::changed, this, &CommandsPage::changed);
    note_ = new QLabel;
    defaultTime_ = new QLineEdit;
    defaultTime_->setObjectName("defaultTime");
    connect(defaultTime_, &QLineEdit::editingFinished, this, [this] { editDefault("command.time", defaultTime_); });
    defaultBuffer_ = new QLineEdit;
    defaultBuffer_->setObjectName("defaultBuffer");
    connect(defaultBuffer_, &QLineEdit::editingFinished, this,
            [this] { editDefault("command.buffer.time", defaultBuffer_); });
    table_ = new QTableWidget(0, 5);
    table_->setObjectName("commands");
    table_->setHorizontalHeaderLabels({tr("Name"), tr("Keys"), tr("Time"), tr("Buffer time"), tr("Read as")});
    table_->horizontalHeader()->setSectionResizeMode(Keys, QHeaderView::Stretch);
    connect(table_, &QTableWidget::cellChanged, this, &CommandsPage::editCell);

    auto* defaults = new QFormLayout;
    defaults->addRow(tr("[Defaults] command.time"), defaultTime_);
    defaults->addRow(tr("[Defaults] command.buffer.time"), defaultBuffer_);
    auto* buttons = new QHBoxLayout;
    for (auto [text, name, slot] : {std::tuple{tr("Add command"), "addCommand", &CommandsPage::addCommand},
                                    std::tuple{tr("Remove command"), "removeCommand", &CommandsPage::removeCommand}}) {
        auto* made = new QPushButton(text);
        made->setObjectName(name);
        connect(made, &QPushButton::clicked, this, slot);
        buttons->addWidget(made);
    }
    buttons->addStretch();
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(note_);
    layout->addLayout(defaults);
    layout->addWidget(
        new QLabel(tr("Commands, in the file's order. A grey time comes from [Defaults]: type one to "
                      "give the command its own, clear it to go back.")));
    layout->addWidget(table_, 1);
    layout->addLayout(buttons);
}

void CommandsPage::open(int file) {
    file_ = file;
    doc_ = file >= 0 ? CommandsDocument::parse(files_->text(file)) : CommandsDocument();
    fill();
    selectCommand(table_->rowCount() > 0 ? 0 : -1);
}

void CommandsPage::changed(int file) {
    if (file != file_) return;
    int row = table_->currentRow();
    doc_ = CommandsDocument::parse(files_->text(file));
    fill();
    selectCommand(std::min(row, table_->rowCount() - 1));
}

void CommandsPage::selectCommand(int row) {
    if (row < 0) table_->clearSelection();
    else table_->setCurrentCell(row, Name);
}

void CommandsPage::fill() {
    filling_ = true;
    table_->setRowCount(0);
    note_->setText(file_ < 0 ? tr("The character's DEF names no cmd file that is there.")
                             : textOf(files_->path(file_).filename()));
    auto defaults = doc_.defaults();
    for (QLineEdit* line : {defaultTime_, defaultBuffer_}) {
        QSignalBlocker block(line);
        line->setEnabled(!defaults.empty());
        line->setPlaceholderText(defaults.empty() ? tr("no [Defaults] section: 15 and 1") : QString());
    }
    {
        QSignalBlocker a(defaultTime_), b(defaultBuffer_);
        defaultTime_->setText(defaults.empty() ? QString() : QString::number(defaults[0].time));
        defaultBuffer_->setText(defaults.empty() ? QString() : QString::number(defaults[0].buffer));
    }
    for (const auto& c : doc_.commands()) {
        int row = table_->rowCount();
        table_->insertRow(row);
        table_->setItem(row, Name, new QTableWidgetItem(QString::fromStdString(c.name)));
        table_->setItem(row, Keys, new QTableWidgetItem(QString::fromStdString(c.command)));
        auto inherited = [](int value, bool own) {
            auto* item = new QTableWidgetItem(QString::number(value));
            if (!own) {
                item->setForeground(Qt::gray);
                item->setToolTip(tr("From [Defaults]"));
            }
            return item;
        };
        table_->setItem(row, Time, inherited(c.time, c.ownTime));
        table_->setItem(row, Buffer, inherited(c.buffer, c.ownBuffer));
        // As the game reads it: a key it doesn't know leaves the command without steps, and it never fires.
        Command read = parseCommand(c.name, c.command, c.time, c.buffer);
        auto* readAs = new QTableWidgetItem(read.steps.empty() ? tr("never fires: a key the game doesn't know")
                                                               : tr("%n step(s)", nullptr, int(read.steps.size())));
        readAs->setFlags(readAs->flags() & ~Qt::ItemIsEditable);
        if (read.steps.empty()) readAs->setForeground(QColor(0xc0, 0x30, 0x30));
        table_->setItem(row, ReadAs, readAs);
    }
    table_->resizeColumnToContents(Name);
    table_->resizeColumnToContents(ReadAs);
    filling_ = false;
}

void CommandsPage::edit(const QString& label, int row, const std::function<int(CommandsDocument&)>& change) {
    if (file_ < 0) return;
    CommandsDocument changed = doc_;
    int now = row;
    try {
        now = change(changed);
    } catch (const std::invalid_argument& e) {
        emit message(tr("Not changed: %1").arg(e.what()));
        fill();
        selectCommand(row);
        return;
    }
    std::string before = doc_.text(), after = changed.text();
    if (after == before) return;
    int file = file_;
    undo_->push(new FileEdit(
        files_, file, label, before, after,
        [this, row] {
            selectCommand(row);
            emit edited();
        },
        [this, now] {
            selectCommand(now);
            emit edited();
        }));
}

void CommandsPage::editCell(int row, int column) {
    if (filling_ || column == ReadAs) return;
    auto commands = doc_.commands();
    if (row >= static_cast<int>(commands.size())) return;
    size_t header = commands[row].line;
    QString text = table_->item(row, column)->text().trimmed();
    static const char* const keys[] = {"name", "command", "time", "buffer.time"};
    const char* key = keys[column];
    edit(tr("Edit %1").arg(key), row, [&](CommandsDocument& doc) {
        std::string value = text.toStdString();
        if (column == Name) {
            if (text.contains('"')) throw std::invalid_argument("a name can't hold '\"'");
            value = "\"" + value + "\"";
        }
        if ((column == Time || column == Buffer) && !text.isEmpty()) {
            bool number = false;
            text.toInt(&number);
            if (!number) throw std::invalid_argument("a time is a whole number");
            // The value it already takes from [Defaults], typed back: it stays taken from there.
            bool own = column == Time ? commands[row].ownTime : commands[row].ownBuffer;
            int now = column == Time ? commands[row].time : commands[row].buffer;
            if (!own && text.toInt() == now) return row;
        }
        doc.set(header, key, value);
        return row;
    });
}

void CommandsPage::editDefault(const char* key, QLineEdit* line) {
    auto defaults = doc_.defaults();
    if (defaults.empty()) return;
    QString text = line->text().trimmed();
    bool number = false;
    text.toInt(&number);
    int row = table_->currentRow();
    edit(tr("Edit %1").arg(key), row, [&](CommandsDocument& doc) {
        if (!number) throw std::invalid_argument("a time is a whole number");
        doc.set(defaults[0].line, key, text.toStdString());
        return row;
    });
}

void CommandsPage::addCommand() {
    int rows = table_->rowCount();
    edit(tr("Add command"), table_->currentRow(), [&](CommandsDocument& doc) {
        doc.addCommand("new", "a");
        return rows;
    });
}

void CommandsPage::removeCommand() {
    int row = table_->currentRow();
    auto commands = doc_.commands();
    if (row < 0 || row >= static_cast<int>(commands.size())) return;
    edit(tr("Remove command"), row, [&](CommandsDocument& doc) {
        doc.removeCommand(commands[row].line);
        return std::min(row, static_cast<int>(commands.size()) - 2);
    });
}

}
