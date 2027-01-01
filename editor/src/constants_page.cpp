// SPDX-License-Identifier: MIT

#include "constants_page.hpp"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QUndoStack>
#include <QVBoxLayout>
#include <algorithm>
#include <map>
#include <stdexcept>

#include <mugen/document/constants.hpp>
#include <mugen/formats/text.hpp>
#include <mugen/game/character.hpp>

#include "paths.hpp"
#include "text_files.hpp"

namespace om::editor {

ConstantsPage::ConstantsPage(TextFiles* files, QUndoStack* undo, QWidget* parent)
    : QWidget(parent), files_(files), undo_(undo) {
    connect(files_, &TextFiles::changed, this, [this] {
        int row = table_->currentRow();
        fill(row >= 0 && row < static_cast<int>(rows_.size()) ? QString::fromStdString(rows_[row].key) : QString());
    });
    table_ = new QTableWidget(0, 4);
    table_->setObjectName("constants");
    table_->setHorizontalHeaderLabels({tr("Constant"), tr("Value"), tr("From"), tr("What the game does with it")});
    table_->horizontalHeader()->setSectionResizeMode(Value, QHeaderView::Interactive);
    table_->horizontalHeader()->setSectionResizeMode(Use, QHeaderView::Stretch);
    table_->setWordWrap(false);
    table_->verticalHeader()->hide();
    connect(table_, &QTableWidget::cellChanged, this, &ConstantsPage::editCell);

    newKey_ = new QLineEdit;
    newKey_->setObjectName("newConstantKey");
    newKey_->setPlaceholderText(tr("section.name, such as data.power"));
    newValue_ = new QLineEdit;
    newValue_->setObjectName("newConstantValue");
    newValue_->setPlaceholderText(tr("value"));
    auto* add = new QPushButton(tr("Set constant"));
    add->setObjectName("setConstant");
    connect(add, &QPushButton::clicked, this, [this] { setConstant(newKey_->text(), newValue_->text()); });
    auto* remove = new QPushButton(tr("Remove constant"));
    remove->setObjectName("removeConstant");
    connect(remove, &QPushButton::clicked, this, &ConstantsPage::removeConstant);

    auto* buttons = new QHBoxLayout;
    buttons->addWidget(newKey_, 2);
    buttons->addWidget(newValue_, 1);
    buttons->addWidget(add);
    buttons->addWidget(remove);
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(
        new QLabel(tr("[Data], [Size], [Velocity] and [Movement] as the game keeps them: the first of "
                      "each key, in the order it reads the files. Grey ones no file sets: the game's "
                      "own value. Clear a value to remove it.")));
    layout->addWidget(table_, 1);
    layout->addLayout(buttons);
}

void ConstantsPage::open() { fill({}); }

int ConstantsPage::rowOf(const QString& key) const {
    std::string wanted = om::lower(key.trimmed().toStdString());
    for (int i = 0; i < static_cast<int>(rows_.size()); ++i)
        if (rows_[i].key == wanted) return i;
    return -1;
}

void ConstantsPage::fill(const QString& select) {
    filling_ = true;
    rows_.clear();
    std::map<std::string, bool> seen;
    for (int file = 0; file < files_->size(); ++file)
        for (const auto& entry : constantEntries(IniDocument::parse(files_->text(file))))
            if (seen.emplace(entry.key, true).second) rows_.push_back({entry.key, entry.value, file, entry.line});
    for (const auto& [key, value] : engineConstants())
        if (seen.emplace(key, true).second) rows_.push_back({key, value, -1, 0});
    // In the sections' order, as a CNS writes them; within one, as the files have them.
    auto rank = [](const std::string& key) {
        std::string section = constantSection(key);
        return section == "data" ? 0 : section == "size" ? 1 : section == "velocity" ? 2 : 3;
    };
    std::stable_sort(rows_.begin(), rows_.end(), [&](const Row& a, const Row& b) { return rank(a.key) < rank(b.key); });

    table_->setRowCount(0);
    for (const Row& row : rows_) {
        int at = table_->rowCount();
        table_->insertRow(at);
        auto* key = new QTableWidgetItem(QString::fromStdString(row.key));
        key->setFlags(key->flags() & ~Qt::ItemIsEditable);
        auto* value = new QTableWidgetItem(QString::fromStdString(row.value));
        auto* from = new QTableWidgetItem(
            row.file < 0 ? tr("the game")
                         : QStringLiteral("%1:%2").arg(textOf(files_->path(row.file).filename())).arg(row.line + 1));
        from->setFlags(from->flags() & ~Qt::ItemIsEditable);
        // As constantUses says, from the game's code and its common1.cns.
        const ConstantUse* known = findConstantUse(row.key);
        auto* use = new QTableWidgetItem(
            known ? QString::fromStdString(known->use)
                  : tr("Neither the game's code nor common1.cns reads it: only the character's own states can, with "
                       "const()."));
        use->setFlags(use->flags() & ~Qt::ItemIsEditable);
        use->setToolTip(use->text());
        if (!known) {
            QFont italic = use->font();
            italic.setItalic(true);
            use->setFont(italic);
        }
        if (row.file < 0)
            for (auto* item : {key, value, from}) item->setForeground(Qt::gray);
        table_->setItem(at, Key, key);
        table_->setItem(at, Value, value);
        table_->setItem(at, From, from);
        table_->setItem(at, Use, use);
    }
    table_->resizeColumnToContents(Key);
    table_->resizeColumnToContents(From);
    table_->setColumnWidth(Value, 110);
    int row = rowOf(select);
    if (row >= 0) table_->setCurrentCell(row, Value);
    filling_ = false;
}

void ConstantsPage::edit(int file, const QString& label, const QString& select,
                         const std::function<void(IniDocument&)>& change) {
    if (file < 0 || file >= files_->size()) {
        emit message(tr("Not changed: the character has no CNS file to write it to"));
        return;
    }
    IniDocument doc = IniDocument::parse(files_->text(file));
    try {
        change(doc);
    } catch (const std::invalid_argument& e) {
        emit message(tr("Not changed: %1").arg(e.what()));
        fill(select);
        return;
    }
    std::string before = files_->text(file), after = doc.text();
    if (after == before) return;
    int then = table_->currentRow();
    QString was = then >= 0 && then < static_cast<int>(rows_.size()) ? QString::fromStdString(rows_[then].key) : select;
    undo_->push(new FileEdit(
        files_, file, label, before, after,
        [this, was] {
            fill(was);
            emit edited();
        },
        [this, select] {
            fill(select);
            emit edited();
        }));
}

void ConstantsPage::setConstant(const QString& key, const QString& value) {
    int row = rowOf(key);
    // Where the game reads it from; else the first file, which is the CNS when the DEF names one.
    int file = row >= 0 && rows_[row].file >= 0 ? rows_[row].file : 0;
    std::string text = value.trimmed().toStdString();
    edit(file, tr("Set %1").arg(key.trimmed()), key.trimmed().toLower(),
         [&](IniDocument& doc) { om::setConstant(doc, key.trimmed().toStdString(), text); });
}

void ConstantsPage::removeConstant() {
    int row = table_->currentRow();
    if (row < 0 || row >= static_cast<int>(rows_.size())) return;
    const Row chosen = rows_[row];
    if (chosen.file < 0) {
        emit message(tr("Not changed: no file sets %1").arg(QString::fromStdString(chosen.key)));
        return;
    }
    edit(chosen.file, tr("Remove %1").arg(QString::fromStdString(chosen.key)), QString::fromStdString(chosen.key),
         [&](IniDocument& doc) { doc.remove(chosen.line); });
}

void ConstantsPage::editCell(int row, int column) {
    if (filling_ || column != Value || row >= static_cast<int>(rows_.size())) return;
    QString value = table_->item(row, Value)->text().trimmed();
    if (value.isEmpty()) {
        table_->setCurrentCell(row, Value);
        removeConstant();
        return;
    }
    setConstant(QString::fromStdString(rows_[row].key), value);
}

}
