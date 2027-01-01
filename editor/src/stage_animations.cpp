// SPDX-License-Identifier: MIT

#include "stage_animations.hpp"

#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>
#include <algorithm>
#include <stdexcept>

#include "dialogs.hpp"

namespace om::editor {

StageAnimations::StageAnimations(QWidget* parent) : QWidget(parent) {
    list_ = new QListWidget;
    list_->setObjectName("stageActions");
    connect(list_, &QListWidget::currentRowChanged, this, [this] { showElements(); });
    table_ = new QTableWidget(0, 7);
    table_->setObjectName("stageElements");
    table_->setHorizontalHeaderLabels(
        {tr("Group"), tr("Number"), tr("X"), tr("Y"), tr("Time"), tr("Flip"), tr("Blend")});
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    connect(table_, &QTableWidget::cellChanged, this, [this](int row, int column) {
        if (!filling_) editCell(row, column);
    });

    auto* layout = new QVBoxLayout(this);
    layout->addWidget(
        new QLabel(tr("Actions ([Begin Action n]), shown by the layers of type anim with that actionno")));
    layout->addWidget(list_, 1);
    auto* actionButtons = new QHBoxLayout;
    auto button = [this](QHBoxLayout* row, const QString& text, const QString& name, auto slot) {
        auto* b = new QPushButton(text);
        b->setObjectName(name);
        connect(b, &QPushButton::clicked, this, slot);
        row->addWidget(b);
    };
    button(actionButtons, tr("Add action"), "addStageAction", [this] {
        int next = 0;
        for (const auto& action : actions_) next = std::max(next, action.number + 1);
        askNumber(this, tr("Add action"), tr("Action number:"), next, [this](int number) { addAction(number); });
    });
    button(actionButtons, tr("Remove action"), "removeStageAction", [this] { removeAction(); });
    layout->addLayout(actionButtons);
    layout->addWidget(table_, 2);
    auto* elementButtons = new QHBoxLayout;
    button(elementButtons, tr("Insert element"), "insertStageElement", [this] { insertElement(); });
    button(elementButtons, tr("Remove element"), "removeStageElement", [this] { removeElement(); });
    layout->addLayout(elementButtons);
    layout->addWidget(
        new QLabel(tr("Elements as the game reads them: group, number, x, y, time (-1: forever), flip "
                      "(H, V) and blend (A, S, AS256D256...).")));
}

void StageAnimations::setText(const std::string& text) {
    const int keep = currentAction();
    const int row = table_->currentRow();
    air_ = AirDocument::parse(text);
    actions_ = air_.actions();
    {
        QSignalBlocker block(list_);
        list_->clear();
        for (const auto& action : actions_) {
            auto* item = new QListWidgetItem(
                tr("%1  (%2)").arg(action.number).arg(static_cast<int>(action.animation.frames.size())), list_);
            if (action.animation.frames.empty()) item->setForeground(Qt::gray);
        }
    }
    selectAction(keep);
    if (list_->currentRow() < 0 && !actions_.empty()) list_->setCurrentRow(0);
    showElements();
    if (row >= 0 && row < table_->rowCount()) table_->setCurrentCell(row, 0);
}

void StageAnimations::selectAction(int number) {
    for (size_t i = 0; i < actions_.size(); ++i)
        if (actions_[i].number == number) {
            list_->setCurrentRow(static_cast<int>(i));
            return;
        }
}

int StageAnimations::currentAction() const {
    const AirDocument::Action* action = chosen();
    return action ? action->number : -1;
}

const AirDocument::Action* StageAnimations::chosen() const {
    const int row = list_->currentRow();
    return row >= 0 && row < static_cast<int>(actions_.size()) ? &actions_[static_cast<size_t>(row)] : nullptr;
}

void StageAnimations::showElements() {
    filling_ = true;
    table_->setRowCount(0);
    if (const AirDocument::Action* action = chosen()) {
        table_->setRowCount(static_cast<int>(action->elementLines.size()));
        for (int row = 0; row < table_->rowCount(); ++row) {
            const std::vector<std::string> fields = air_.fields(action->elementLines[static_cast<size_t>(row)]);
            for (int column = 0; column < table_->columnCount(); ++column)
                table_->setItem(row, column,
                                new QTableWidgetItem(column < static_cast<int>(fields.size())
                                                         ? QString::fromStdString(fields[static_cast<size_t>(column)])
                                                         : QString()));
        }
    }
    filling_ = false;
}

void StageAnimations::change(const QString& label, const std::function<void(AirDocument&)>& apply) {
    AirDocument changed = air_;
    try {
        apply(changed);
    } catch (const std::invalid_argument& e) {
        emit message(QString::fromUtf8(e.what()));
        showElements();
        return;
    }
    if (edit_) edit_(label, changed.text());
}

void StageAnimations::editCell(int row, int column) {
    const AirDocument::Action* action = chosen();
    if (!action || row >= static_cast<int>(action->elementLines.size())) return;
    const size_t line = action->elementLines[static_cast<size_t>(row)];
    const std::string text = table_->item(row, column)->text().trimmed().toStdString();
    change(tr("Edit element"), [&](AirDocument& doc) { doc.setField(line, static_cast<size_t>(column), text); });
}

void StageAnimations::addAction(int number) {
    for (const auto& action : actions_)
        if (action.number == number) {
            // The game would only ever play the first of the two.
            emit message(tr("Action %1 is already there").arg(number));
            return;
        }
    change(tr("Add action"), [&](AirDocument& doc) {
        const size_t header = doc.addAction(number);
        doc.addElement(header, "0,0, 0,0, -1");
    });
    selectAction(number);
    showElements();
}

void StageAnimations::removeAction() {
    const AirDocument::Action* action = chosen();
    if (!action) return;
    const size_t line = action->line;
    change(tr("Remove action %1").arg(action->number), [&](AirDocument& doc) { doc.removeAction(line); });
}

void StageAnimations::insertElement() {
    const AirDocument::Action* action = chosen();
    if (!action) return;
    const int row = table_->currentRow();
    const size_t header = action->line;
    std::optional<size_t> after;
    std::string text = "0,0, 0,0, -1";
    if (row >= 0 && row < static_cast<int>(action->elementLines.size())) {
        after = action->elementLines[static_cast<size_t>(row)];
        std::string copy;
        for (const std::string& field : air_.fields(*after)) copy += (copy.empty() ? "" : ", ") + field;
        text = copy;
    }
    change(tr("Insert element"), [&](AirDocument& doc) {
        if (after) doc.insertElement(*after, text);
        else doc.addElement(header, text);
    });
    if (row + 1 < table_->rowCount()) table_->setCurrentCell(row + 1, 0);
}

void StageAnimations::removeElement() {
    const AirDocument::Action* action = chosen();
    const int row = table_->currentRow();
    if (!action || row < 0 || row >= static_cast<int>(action->elementLines.size())) return;
    const size_t line = action->elementLines[static_cast<size_t>(row)];
    change(tr("Remove element"), [&](AirDocument& doc) { doc.removeElement(line); });
}

}
