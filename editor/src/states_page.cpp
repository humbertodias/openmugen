// SPDX-License-Identifier: MIT

#include "states_page.hpp"

#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTableWidget>
#include <QUndoCommand>
#include <QUndoStack>
#include <QVBoxLayout>
#include <algorithm>
#include <stdexcept>

#include "paths.hpp"

namespace om::editor {

namespace {

// An edit of one states file, as its text before and after, and what was shown on each side.
class StatesEdit : public QUndoCommand {
public:
    struct Shown {
        int state;
        int row;
    };
    StatesEdit(StatesPage* page, int file, const QString& label, std::string before, std::string after, Shown then,
               Shown now)
        : QUndoCommand(label), page_(page), file_(file), before_(std::move(before)), after_(std::move(after)),
          then_(then), now_(now) {}
    void undo() override { page_->setText(file_, before_, then_.state, then_.row); }
    void redo() override { page_->setText(file_, after_, now_.state, now_.row); }

private:
    StatesPage* page_;
    int file_;
    std::string before_;
    std::string after_;
    Shown then_;
    Shown now_;
};

QString headerTitle(const IniDocument::Line& line) { return QString::fromStdString(std::string(line.name())); }

}  // namespace

StatesPage::StatesPage(QUndoStack* undo, QWidget* parent) : QWidget(parent), undo_(undo) {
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
        bool ok = false;
        QString key = QInputDialog::getText(this, tr("Add entry"), tr("Key (such as trigger1 or value):"),
                                            QLineEdit::Normal, "trigger1", &ok);
        if (ok && !key.trimmed().isEmpty()) addEntry(key.trimmed(), "1");
    }));
    entryButtons->addWidget(button(tr("Remove entry"), "removeEntry", &StatesPage::removeEntry));
    entryButtons->addStretch();
    right->addLayout(entryButtons);

    auto* columns = new QHBoxLayout(this);
    columns->addLayout(left, 1);
    columns->addLayout(middle, 2);
    columns->addLayout(right, 3);
}

void StatesPage::open(const std::vector<std::filesystem::path>& files) {
    std::vector<File> read;
    for (const auto& path : files) {
        StatesDocument doc = StatesDocument::load(path);
        read.push_back({path, doc, doc.text()});
    }
    files_ = std::move(read);
    QSignalBlocker block(fileList_);
    fileList_->clear();
    for (const auto& file : files_) fileList_->addItem(textOf(file.path.filename()));
    file_ = -1;
    selectFile(files_.empty() ? -1 : 0);
}

bool StatesPage::save(QString& error) {
    for (auto& file : files_) {
        std::string text = file.doc.text();
        if (text == file.saved) continue;
        try {
            file.doc.save(file.path);
        } catch (const std::exception& e) {
            error = e.what();
            return false;
        }
        file.saved = text;
    }
    return true;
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
    for (int file = 0; file < static_cast<int>(files_.size()); ++file) {
        auto states = files_[file].doc.states();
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
    const auto& lines = files_[file_].doc.ini().lines();
    for (const auto& s : files_[file_].doc.states()) {
        stateList_->addItem(headerTitle(lines[s.line]));  // as written: Statedef 200
    }
}

std::optional<StatesDocument::State> StatesPage::state() const {
    if (file_ < 0 || state_ < 0) return std::nullopt;
    auto states = files_[file_].doc.states();
    if (state_ >= static_cast<int>(states.size())) return std::nullopt;
    return states[state_];
}

void StatesPage::fillControllers() {
    QSignalBlocker block(controllerList_);
    controllerList_->clear();
    auto s = state();
    if (!s) return;
    const auto& lines = files_[file_].doc.ini().lines();
    controllerList_->addItem(tr("Statedef parameters"));
    for (const auto& c : s->controllers) {
        QString title = headerTitle(lines[c.line]);
        int comma = title.indexOf(',');
        QString label = comma >= 0 ? title.mid(comma + 1).trimmed() : QString();
        QString type = c.type.empty() ? tr("(no type: the game skips it)") : QString::fromStdString(c.type);
        controllerList_->addItem(label.isEmpty() ? type : tr("%1 — %2").arg(type, label));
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
    const auto& lines = file_ >= 0 ? files_[file_].doc.ini().lines() : std::vector<IniDocument::Line>();
    for (size_t line : entryLines()) {
        int row = entries_->rowCount();
        entries_->insertRow(row);
        auto* key = new QTableWidgetItem(QString::fromStdString(std::string(lines[line].name())));
        key->setFlags(key->flags() & ~Qt::ItemIsEditable);
        entries_->setItem(row, 0, key);
        entries_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(std::string(lines[line].value()))));
    }
    entries_->resizeColumnToContents(0);
    filling_ = false;
}

void StatesPage::edit(const QString& label, const std::function<std::optional<int>(StatesDocument&)>& change) {
    if (file_ < 0) return;
    StatesDocument changed = files_[file_].doc;
    std::optional<int> row;
    try {
        row = change(changed);
    } catch (const std::invalid_argument& e) {
        emit message(tr("Not changed: %1").arg(e.what()));
        fillEntries();
        return;
    }
    std::string before = files_[file_].doc.text();
    std::string after = changed.text();
    if (after == before) return;
    undo_->push(new StatesEdit(this, file_, label, before, after, {state_, row_}, {state_, row.value_or(row_)}));
}

void StatesPage::setText(int file, const std::string& text, int state, int row) {
    files_[file].doc = StatesDocument::parse(text);
    if (file != file_) {
        file_ = file;
        QSignalBlocker block(fileList_);
        fileList_->setCurrentIndex(file);
    }
    fillStates();
    state_ = std::min(state, stateList_->count() - 1);
    {
        QSignalBlocker block(stateList_);
        stateList_->setCurrentRow(state_);
    }
    fillControllers();
    selectController(std::min(row, controllerList_->count() - 1));
    emit edited();
}

void StatesPage::editValue(int row, int column) {
    if (filling_ || column != 1) return;
    auto lines = entryLines();
    if (row >= static_cast<int>(lines.size())) return;
    size_t line = lines[row];
    std::string value = entries_->item(row, 1)->text().trimmed().toStdString();
    const std::string key(files_[file_].doc.ini().lines()[line].name());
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
