// SPDX-License-Identifier: MIT

#include "states_page.hpp"

#include <QColor>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QStringList>
#include <QTableWidget>
#include <QUndoCommand>
#include <QUndoStack>
#include <QVBoxLayout>
#include <algorithm>
#include <stdexcept>

#include <mugen/game/character.hpp>

#include "dialogs.hpp"
#include "paths.hpp"
#include "text_files.hpp"

namespace om::editor {

namespace {

QString headerTitle(const IniDocument::Line& line) { return QString::fromStdString(std::string(line.name())); }

// Shows a problem: red, with what is wrong as the tooltip.
void markProblem(QListWidgetItem* item, const QString& problems) {
    if (problems.isEmpty()) return;
    item->setForeground(QColor(0xc0, 0x30, 0x30));
    item->setToolTip(problems);
}

void markProblem(QTableWidgetItem* item, const QString& problems) {
    if (problems.isEmpty()) return;
    item->setForeground(QColor(0xc0, 0x30, 0x30));
    item->setToolTip(problems);
}

std::vector<size_t> linesOf(const StatesDocument::Controller& c) {
    std::vector<size_t> lines = c.entries;
    lines.push_back(c.line);
    return lines;
}

}  // namespace

StatesPage::StatesPage(TextFiles* files, QUndoStack* undo, QWidget* parent)
    : QWidget(parent), files_(files), undo_(undo) {
    connect(files_, &TextFiles::changed, this, &StatesPage::changed);
    fileList_ = new QComboBox;
    fileList_->setObjectName("statesFile");
    connect(fileList_, &QComboBox::currentIndexChanged, this, &StatesPage::selectFile);
    stateList_ = new QListWidget;
    stateList_->setObjectName("states");
    connect(stateList_, &QListWidget::currentRowChanged, this, &StatesPage::selectState);
    controllerList_ = new QListWidget;
    controllerList_->setObjectName("controllers");
    connect(controllerList_, &QListWidget::currentRowChanged, this, &StatesPage::selectController);
    entries_ = new QTableWidget(0, 2);
    entries_->setObjectName("entries");
    entries_->setHorizontalHeaderLabels({tr("Key"), tr("Value")});
    entries_->horizontalHeader()->setStretchLastSection(true);
    connect(entries_, &QTableWidget::cellChanged, this, &StatesPage::editValue);

    auto button = [this](const QString& text, const char* name, auto slot) {
        auto* made = new QPushButton(text);
        made->setObjectName(name);
        connect(made, &QPushButton::clicked, this, slot);
        return made;
    };
    auto* left = new QVBoxLayout;
    left->addWidget(fileList_);
    left->addWidget(new QLabel(tr("Statedefs")));
    left->addWidget(stateList_, 1);
    auto* middle = new QVBoxLayout;
    middle->addWidget(new QLabel(tr("Parameters and controllers, in the order the game runs them")));
    middle->addWidget(controllerList_, 1);
    auto* controllerButtons = new QHBoxLayout;
    controllerButtons->addWidget(button(tr("Add controller"), "addController", &StatesPage::addController));
    controllerButtons->addWidget(button(tr("Remove"), "removeController", &StatesPage::removeController));
    controllerButtons->addWidget(button(tr("Move up"), "moveControllerUp", [this] { moveController(false); }));
    controllerButtons->addWidget(button(tr("Move down"), "moveControllerDown", [this] { moveController(true); }));
    middle->addLayout(controllerButtons);
    auto* right = new QVBoxLayout;
    right->addWidget(new QLabel(tr("Entries as written: double-click a value to change it")));
    right->addWidget(entries_, 1);
    auto* entryButtons = new QHBoxLayout;
    entryButtons->addWidget(button(tr("Add entry"), "addEntry", [this] {
        askText(this, tr("Add entry"), tr("Key (such as trigger1 or value):"), "trigger1", [this](const QString& key) {
            if (!key.trimmed().isEmpty()) addEntry(key.trimmed(), "1");
        });
    }));
    entryButtons->addWidget(button(tr("Remove entry"), "removeEntry", &StatesPage::removeEntry));
    entryButtons->addStretch();
    right->addLayout(entryButtons);

    auto* columns = new QHBoxLayout(this);
    columns->addLayout(left, 1);
    columns->addLayout(middle, 2);
    columns->addLayout(right, 3);
}

void StatesPage::read(int file) {
    docs_[file] = StatesDocument::parse(files_->text(file));
    problems_[file] = checkStates(files_->text(file), files_->path(file).filename());
}

QString StatesPage::problemsOn(const std::vector<size_t>& lines) const {
    QStringList found;
    if (file_ < 0) return {};
    for (const Diagnostic& d : problems_[file_])
        if (std::find(lines.begin(), lines.end(), static_cast<size_t>(d.place.line - 1)) != lines.end())
            found << tr("Line %1: %2").arg(d.place.line).arg(QString::fromStdString(d.message));
    return found.join('\n');
}

void StatesPage::open() {
    docs_.clear();
    problems_.clear();
    for (int i = 0; i < files_->size(); ++i) {
        docs_.push_back(StatesDocument::parse(files_->text(i)));
        problems_.push_back(checkStates(files_->text(i), files_->path(i).filename()));
    }
    QSignalBlocker block(fileList_);
    fileList_->clear();
    for (int i = 0; i < files_->size(); ++i) fileList_->addItem(textOf(files_->path(i).filename()));
    file_ = -1;
    selectFile(docs_.empty() ? -1 : 0);
}

void StatesPage::changed(int file) {
    read(file);
    if (file != file_) return;
    // The same statedef and row where they still are.
    int state = state_, row = row_;
    fillStates();
    state_ = std::min(state, stateList_->count() - 1);
    {
        QSignalBlocker block(stateList_);
        stateList_->setCurrentRow(state_);
    }
    fillControllers();
    selectController(std::min(row, controllerList_->count() - 1));
}

void StatesPage::show(int file, int state, int row) {
    if (file != file_) selectFile(file);
    state_ = std::min(state, stateList_->count() - 1);
    {
        QSignalBlocker block(stateList_);
        stateList_->setCurrentRow(state_);
    }
    fillControllers();
    selectController(std::min(row, controllerList_->count() - 1));
    emit edited();
}

void StatesPage::selectFile(int index) {
    file_ = index;
    {
        QSignalBlocker block(fileList_);
        fileList_->setCurrentIndex(index);
    }
    state_ = -1;
    fillStates();
    selectState(stateList_->count() > 0 ? 0 : -1);
}

void StatesPage::selectState(int index) {
    state_ = index;
    {
        QSignalBlocker block(stateList_);
        stateList_->setCurrentRow(index);
    }
    fillControllers();
    selectController(index >= 0 ? 0 : -1);
}

bool StatesPage::showState(int number) {
    for (int file = 0; file < static_cast<int>(docs_.size()); ++file) {
        auto states = docs_[file].states();
        for (int i = 0; i < static_cast<int>(states.size()); ++i)
            if (states[i].number == number) {
                selectFile(file);
                selectState(i);
                selectController(states[i].controllers.empty() ? 0 : 1);
                return true;
            }
    }
    return false;
}

void StatesPage::selectController(int row) {
    row_ = row;
    {
        QSignalBlocker block(controllerList_);
        controllerList_->setCurrentRow(row);
    }
    fillEntries();
}

void StatesPage::fillStates() {
    QSignalBlocker block(stateList_);
    stateList_->clear();
    if (file_ < 0) return;
    const auto& lines = docs_[file_].ini().lines();
    for (const auto& s : docs_[file_].states()) {
        stateList_->addItem(headerTitle(lines[s.line]));  // as written: Statedef 200
        std::vector<size_t> all = s.entries;
        all.push_back(s.line);
        for (const auto& c : s.controllers)
            for (size_t line : linesOf(c)) all.push_back(line);
        markProblem(stateList_->item(stateList_->count() - 1), problemsOn(all));
    }
}

std::optional<StatesDocument::State> StatesPage::state() const {
    if (file_ < 0 || state_ < 0) return std::nullopt;
    auto states = docs_[file_].states();
    if (state_ >= static_cast<int>(states.size())) return std::nullopt;
    return states[state_];
}

void StatesPage::fillControllers() {
    QSignalBlocker block(controllerList_);
    controllerList_->clear();
    auto s = state();
    if (!s) return;
    const auto& lines = docs_[file_].ini().lines();
    controllerList_->addItem(tr("Statedef parameters"));
    std::vector<size_t> own = s->entries;
    own.push_back(s->line);
    markProblem(controllerList_->item(0), problemsOn(own));
    for (const auto& c : s->controllers) {
        QString title = headerTitle(lines[c.line]);
        int comma = title.indexOf(',');
        QString label = comma >= 0 ? title.mid(comma + 1).trimmed() : QString();
        QString type = c.type.empty() ? tr("(no type: the game skips it)") : QString::fromStdString(c.type);
        controllerList_->addItem(label.isEmpty() ? type : tr("%1 — %2").arg(type, label));
        markProblem(controllerList_->item(controllerList_->count() - 1), problemsOn(linesOf(c)));
    }
}

std::optional<size_t> StatesPage::header() const {
    auto s = state();
    if (!s || row_ < 0 || row_ > static_cast<int>(s->controllers.size())) return std::nullopt;
    return row_ == 0 ? s->line : s->controllers[row_ - 1].line;
}

std::vector<size_t> StatesPage::entryLines() const {
    auto s = state();
    if (!s || row_ < 0 || row_ > static_cast<int>(s->controllers.size())) return {};
    return row_ == 0 ? s->entries : s->controllers[row_ - 1].entries;
}

void StatesPage::fillEntries() {
    filling_ = true;
    entries_->setRowCount(0);
    const auto& lines = file_ >= 0 ? docs_[file_].ini().lines() : std::vector<IniDocument::Line>();
    for (size_t line : entryLines()) {
        int row = entries_->rowCount();
        entries_->insertRow(row);
        auto* key = new QTableWidgetItem(QString::fromStdString(std::string(lines[line].name())));
        key->setFlags(key->flags() & ~Qt::ItemIsEditable);
        entries_->setItem(row, 0, key);
        auto* value = new QTableWidgetItem(QString::fromStdString(std::string(lines[line].value())));
        entries_->setItem(row, 1, value);
        QString problems = problemsOn({line});
        markProblem(key, problems);
        markProblem(value, problems);
    }
    entries_->resizeColumnToContents(0);
    filling_ = false;
}

void StatesPage::edit(const QString& label, const std::function<std::optional<int>(StatesDocument&)>& change) {
    if (file_ < 0) return;
    StatesDocument changed = docs_[file_];
    std::optional<int> row;
    try {
        row = change(changed);
    } catch (const std::invalid_argument& e) {
        emit message(tr("Not changed: %1").arg(e.what()));
        fillEntries();
        return;
    }
    std::string before = docs_[file_].text();
    std::string after = changed.text();
    if (after == before) return;
    int file = file_, state = state_, then = row_, now = row.value_or(row_);
    undo_->push(new FileEdit(
        files_, file, label, before, after, [this, file, state, then] { show(file, state, then); },
        [this, file, state, now] { show(file, state, now); }));
}

void StatesPage::editValue(int row, int column) {
    if (filling_ || column != 1) return;
    auto lines = entryLines();
    if (row >= static_cast<int>(lines.size())) return;
    size_t line = lines[row];
    std::string value = entries_->item(row, 1)->text().trimmed().toStdString();
    const std::string key(docs_[file_].ini().lines()[line].name());
    edit(tr("Edit %1").arg(QString::fromStdString(key)), [&](StatesDocument& doc) -> std::optional<int> {
        // The game would take it as the start of a comment, and read the value cut there.
        if (value.find(';') != std::string::npos) throw std::invalid_argument("a value can't hold ';'");
        doc.ini().setValue(line, value);
        return std::nullopt;
    });
}

void StatesPage::addEntry(const QString& key, const QString& value) {
    auto at = header();
    if (!at) return;
    edit(tr("Add %1").arg(key), [&](StatesDocument& doc) -> std::optional<int> {
        if ((key + value).contains(';') || key.contains('=') || key.contains('['))
            throw std::invalid_argument("a key can't hold ; = or [, nor a value ;");
        doc.addEntry(*at, key.toStdString(), value.toStdString());
        return std::nullopt;
    });
}

void StatesPage::addController() {
    auto at = header();
    if (!at) return;
    edit(tr("Add controller"), [&](StatesDocument& doc) -> std::optional<int> {
        doc.addController(*at, "Null", "");
        return row_ + 1;  // right after what was shown
    });
}

void StatesPage::removeController() {
    auto at = header();
    if (!at || row_ < 1) return;
    edit(tr("Remove controller"), [&](StatesDocument& doc) -> std::optional<int> {
        doc.removeController(*at);
        return row_ - 1;
    });
}

void StatesPage::moveController(bool down) {
    auto at = header();
    if (!at || row_ < 1) return;
    edit(down ? tr("Move controller down") : tr("Move controller up"), [&](StatesDocument& doc) -> std::optional<int> {
        doc.moveController(*at, down);
        return down ? row_ + 1 : row_ - 1;
    });
}

void StatesPage::removeEntry() {
    auto lines = entryLines();
    int row = entries_->currentRow();
    if (row < 0 || row >= static_cast<int>(lines.size())) return;
    size_t line = lines[row];
    edit(tr("Remove entry"), [&](StatesDocument& doc) -> std::optional<int> {
        doc.removeEntry(line);
        return std::nullopt;
    });
}

}
