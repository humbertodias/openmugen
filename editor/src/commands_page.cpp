// SPDX-License-Identifier: MIT

#include "commands_page.hpp"

#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRegularExpression>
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

std::vector<uint16_t> parseTicks(const QString& text, QString* error) {
    static const std::vector<std::pair<QString, uint16_t>> names{{"U", KeyUp},
                                                                 {"D", KeyDown},
                                                                 {"F", KeyRight},
                                                                 {"B", KeyLeft},
                                                                 {"UF", KeyUp | KeyRight},
                                                                 {"UB", KeyUp | KeyLeft},
                                                                 {"DF", KeyDown | KeyRight},
                                                                 {"DB", KeyDown | KeyLeft},
                                                                 {"a", KeyA},
                                                                 {"b", KeyB},
                                                                 {"c", KeyC},
                                                                 {"x", KeyX},
                                                                 {"y", KeyY},
                                                                 {"z", KeyZ},
                                                                 {"s", KeyStart}};
    std::vector<uint16_t> ticks;
    for (const QString& group : text.split(QRegularExpression("[,\\s]+"), Qt::SkipEmptyParts)) {
        QString keys = group;
        int times = 1;
        if (int star = static_cast<int>(group.indexOf('*')); star >= 0) {
            bool number = false;
            times = group.mid(star + 1).toInt(&number);
            if (!number || times < 1 || times > 600) {
                if (error) *error = QObject::tr("\"%1\": hold a group 1 to 600 ticks, as F*5").arg(group);
                return {};
            }
            keys = group.left(star);
        }
        uint16_t held = 0;
        if (keys != ".")
            for (const QString& key : keys.split('+')) {
                auto found = std::find_if(names.begin(), names.end(), [&](const auto& n) { return n.first == key; });
                if (found == names.end()) {
                    if (error) *error = QObject::tr("\"%1\": no such key").arg(key);
                    return {};
                }
                held |= found->second;
            }
        ticks.insert(ticks.end(), static_cast<size_t>(times), held);
    }
    if (error) error->clear();
    return ticks;
}

std::vector<int> activeTicks(const Command& command, const std::vector<uint16_t>& ticks) {
    InputHistory input;
    std::vector<int> out;
    for (size_t i = 0; i < ticks.size(); ++i) {
        input.push(ticks[i], 1);
        if (input.matches(command)) out.push_back(static_cast<int>(i) + 1);
    }
    return out;
}

QString tickList(const std::vector<int>& ticks) {
    QStringList parts;
    for (size_t i = 0; i < ticks.size();) {
        size_t end = i;
        while (end + 1 < ticks.size() && ticks[end + 1] == ticks[end] + 1) ++end;
        parts << (end == i ? QString::number(ticks[i]) : QString("%1-%2").arg(ticks[i]).arg(ticks[end]));
        i = end + 1;
    }
    return parts.join(", ");
}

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
    table_ = new QTableWidget(0, 6);
    table_->setObjectName("commands");
    table_->setHorizontalHeaderLabels(
        {tr("Name"), tr("Keys"), tr("Time"), tr("Buffer time"), tr("Read as"), tr("Active on ticks")});
    tryKeys_ = new QLineEdit;
    tryKeys_->setObjectName("tryKeys");
    tryKeys_->setPlaceholderText(tr("Keys held each tick, facing right: D, DF, F, x  (. for none, F*5 for 5 ticks)"));
    connect(tryKeys_, &QLineEdit::textChanged, this, &CommandsPage::tryCommands);
    tryNote_ = new QLabel;
    tryNote_->setObjectName("tryNote");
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
    auto* trying = new QFormLayout;
    trying->addRow(tr("Try"), tryKeys_);
    trying->addRow(QString(), tryNote_);
    layout->addLayout(trying);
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
    tryCommands();
}

void CommandsPage::tryCommands() {
    QString error;
    std::vector<uint16_t> ticks = parseTicks(tryKeys_->text(), &error);
    tryNote_->setText(!error.isEmpty() ? error
                      : ticks.empty()  ? tr("Type keys to see on which ticks each command would be active.")
                                       : tr("%n tick(s). The game tries every command each tick, whatever their order.",
                                            nullptr, static_cast<int>(ticks.size())));
    auto commands = doc_.commands();
    QSignalBlocker block(table_);
    for (int row = 0; row < table_->rowCount() && row < static_cast<int>(commands.size()); ++row) {
        const auto& c = commands[static_cast<size_t>(row)];
        QString text;
        if (!ticks.empty()) {
            std::vector<int> active = activeTicks(parseCommand(c.name, c.command, c.time, c.buffer), ticks);
            text = active.empty() ? tr("none") : tickList(active);
        }
        auto* item = new QTableWidgetItem(text);
        item->setFlags(item->flags() & ~Qt::ItemIsEditable);
        table_->setItem(row, Active, item);
    }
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
    if (filling_ || column == ReadAs || column == Active) return;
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
