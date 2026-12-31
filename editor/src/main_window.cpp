// SPDX-License-Identifier: MIT

#include "main_window.hpp"

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSplitter>
#include <QStatusBar>
#include <QTableWidget>
#include <QUndoCommand>
#include <QVBoxLayout>
#include <stdexcept>

#include "preview.hpp"

namespace om::editor {

namespace {

const QStringList columns = {"Group", "Number", "X", "Y", "Time", "Flip", "Blend", "X scale", "Y scale", "Angle"};

}

// An edit of the AIR file, kept as its text before and after.
class TextEdit : public QUndoCommand {
public:
    TextEdit(MainWindow* window, const QString& label, std::string before, std::string after)
        : QUndoCommand(label), window_(window), before_(std::move(before)), after_(std::move(after)) {}
    void undo() override { window_->setText(before_); }
    void redo() override { window_->setText(after_); }

private:
    MainWindow* window_;
    std::string before_;
    std::string after_;
};

MainWindow::MainWindow() {
    buildUi();
    connect(&timer_, &QTimer::timeout, this, [this] {
        if (!playing_ || current_ < 0) return;
        ++tick_;
        updatePreview();
    });
    timer_.start(1000 / 60);
    connect(&undo_, &QUndoStack::cleanChanged, this, &MainWindow::updateTitle);
    updateTitle();
}

void MainWindow::buildUi() {
    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&Open character..."), QKeySequence::Open, this, &MainWindow::open);
    file->addAction(tr("&Save"), QKeySequence::Save, this, &MainWindow::save);
    file->addSeparator();
    file->addAction(tr("&Quit"), QKeySequence::Quit, this, &QWidget::close);
    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    QAction* undo = undo_.createUndoAction(this, tr("&Undo"));
    undo->setShortcut(QKeySequence::Undo);
    QAction* redo = undo_.createRedoAction(this, tr("&Redo"));
    redo->setShortcut(QKeySequence::Redo);
    editMenu->addAction(undo);
    editMenu->addAction(redo);

    actionList_ = new QListWidget;
    actionList_->setMinimumWidth(170);
    connect(actionList_, &QListWidget::currentRowChanged, this, &MainWindow::showAction);

    preview_ = new Preview;
    connect(preview_, &Preview::offsetDragged, this, &MainWindow::dragOffset);
    play_ = new QPushButton(tr("Pause"));
    connect(play_, &QPushButton::clicked, this, &MainWindow::togglePlay);
    auto* previous = new QPushButton(tr("◀ Element"));
    connect(previous, &QPushButton::clicked, this, [this] { step(-1); });
    auto* next = new QPushButton(tr("Element ▶"));
    connect(next, &QPushButton::clicked, this, [this] { step(1); });
    boxes_ = new QCheckBox(tr("Collision boxes"));
    boxes_->setChecked(true);
    connect(boxes_, &QCheckBox::toggled, preview_, &Preview::setShowBoxes);
    position_ = new QLabel;
    auto* controls = new QHBoxLayout;
    controls->addWidget(play_);
    controls->addWidget(previous);
    controls->addWidget(next);
    controls->addWidget(boxes_);
    controls->addStretch();
    controls->addWidget(position_);

    elements_ = new QTableWidget(0, static_cast<int>(columns.size()));
    elements_->setHorizontalHeaderLabels(columns);
    elements_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    elements_->setSelectionBehavior(QAbstractItemView::SelectRows);
    elements_->setSelectionMode(QAbstractItemView::SingleSelection);
    connect(elements_, &QTableWidget::cellChanged, this, &MainWindow::editCell);
    connect(elements_, &QTableWidget::currentCellChanged, this, [this](int row) {
        if (filling_ || row < 0 || current_ < 0) return;
        playing_ = false;
        play_->setText(tr("Play"));
        tick_ = actions_[current_].animation.startOf(row);
        updatePreview();
    });

    auto* centre = new QWidget;
    auto* centreLayout = new QVBoxLayout(centre);
    centreLayout->addWidget(preview_, 1);
    centreLayout->addLayout(controls);
    auto* right = new QSplitter(Qt::Vertical);
    right->addWidget(centre);
    right->addWidget(elements_);
    right->setStretchFactor(0, 3);
    right->setStretchFactor(1, 2);
    auto* main = new QSplitter;
    main->addWidget(actionList_);
    main->addWidget(right);
    main->setStretchFactor(1, 1);
    setCentralWidget(main);
    resize(1100, 760);
}

void MainWindow::updateTitle() {
    QString name = files_.def.empty() ? tr("No character") : QString::fromStdString(files_.def.filename().string());
    setWindowTitle(name + (undo_.isClean() ? "" : " *") + " - OpenMugen Editor");
}

bool MainWindow::openCharacter(const QString& def) {
    if (!maybeSave()) return false;
    try {
        CharacterFiles files = findCharacterFiles(def.toStdString());
        SpriteFile sprites;
        sprites.load(files.sprite);
        if (!files.act.empty()) sprites.applyPalette(files.act);
        else sprites.selectPalette(files.palette);
        AirDocument air = AirDocument::load(files.anim);
        files_ = files;
        sprites_ = std::move(sprites);
        air_ = std::move(air);
    } catch (const std::exception& e) {
        QMessageBox::warning(this, tr("Open character"), tr("Can't open %1:\n%2").arg(def, e.what()));
        return false;
    }
    images_.clear();
    undo_.clear();
    current_ = -1;
    refresh();
    if (!actions_.empty()) actionList_->setCurrentRow(0);
    statusBar()->showMessage(QString::fromStdString(files_.anim.string()));
    updateTitle();
    return true;
}

void MainWindow::open() {
    QString def = QFileDialog::getOpenFileName(this, tr("Open character"), {}, tr("Character (*.def)"));
    if (!def.isEmpty()) openCharacter(def);
}

bool MainWindow::save() {
    if (files_.anim.empty()) return false;
    try {
        air_.save(files_.anim);
    } catch (const std::exception& e) {
        QMessageBox::warning(this, tr("Save"), e.what());
        return false;
    }
    undo_.setClean();
    statusBar()->showMessage(tr("Saved %1").arg(QString::fromStdString(files_.anim.string())), 4000);
    return true;
}

bool MainWindow::maybeSave() {
    if (undo_.isClean()) return true;
    auto answer = QMessageBox::question(this, tr("Unsaved changes"), tr("Save the changes to the animations?"),
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    if (answer == QMessageBox::Save) return save();
    return answer == QMessageBox::Discard;
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (maybeSave()) event->accept();
    else event->ignore();
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space) togglePlay();
    else if (event->key() == Qt::Key_Comma) step(-1);
    else if (event->key() == Qt::Key_Period) step(1);
    else QMainWindow::keyPressEvent(event);
}

void MainWindow::setText(const std::string& text) {
    air_ = AirDocument::parse(text);
    refresh();
}

void MainWindow::refresh() {
    actions_ = air_.actions();
    if (current_ >= static_cast<int>(actions_.size())) current_ = static_cast<int>(actions_.size()) - 1;
    fillActions();
    showElements();
    updatePreview();
}

void MainWindow::fillActions() {
    QSignalBlocker block(actionList_);
    actionList_->clear();
    for (const auto& action : actions_) {
        auto* item = new QListWidgetItem(
            tr("%1  (%2)").arg(action.number).arg(static_cast<int>(action.animation.frames.size())));
        if (action.animation.frames.empty()) item->setForeground(Qt::gray);
        actionList_->addItem(item);
    }
    actionList_->setCurrentRow(current_);
}

void MainWindow::showAction(int index) {
    if (index == current_) return;
    current_ = index;
    tick_ = 0;
    showElements();
    updatePreview();
}

void MainWindow::showElements() {
    filling_ = true;
    QSignalBlocker block(elements_);
    elements_->setRowCount(0);
    if (current_ >= 0) {
        const auto& action = actions_[current_];
        elements_->setRowCount(static_cast<int>(action.elementLines.size()));
        for (int row = 0; row < elements_->rowCount(); ++row) {
            std::vector<std::string> fields = air_.fields(action.elementLines[row]);
            for (int column = 0; column < elements_->columnCount(); ++column) {
                QString text = column < static_cast<int>(fields.size()) ? QString::fromStdString(fields[column]) : "";
                elements_->setItem(row, column, new QTableWidgetItem(text));
            }
            QString label = QString::number(row);
            if (row == action.animation.loopStart && row > 0) label += tr(" loop");
            elements_->setVerticalHeaderItem(row, new QTableWidgetItem(label));
        }
    }
    filling_ = false;
}

QImage MainWindow::image(int group, int number) {
    auto key = qMakePair(group, number);
    auto it = images_.find(key);
    if (it != images_.end()) return *it;
    QImage made;
    if (const Sprite* sprite = sprites_.find(group, number)) {
        std::vector<uint32_t> colors = spriteColors(*sprite);
        if (!colors.empty() && sprite->width > 0 && sprite->height > 0)
            made = QImage(reinterpret_cast<const uchar*>(colors.data()), sprite->width, sprite->height,
                          sprite->width * 4, QImage::Format_ARGB32)
                       .copy();
    }
    images_.insert(key, made);
    return made;
}

void MainWindow::updatePreview() {
    if (current_ < 0 || actions_[current_].animation.frames.empty()) {
        preview_->clear();
        position_->setText(current_ < 0 ? "" : tr("No elements"));
        return;
    }
    const Animation& animation = actions_[current_].animation;
    Frame frame = animation.sample(tick_);
    int element = animation.elementAt(animation.wrap(tick_));
    const Sprite* sprite = sprites_.find(frame.group, frame.number);
    preview_->setFrame(image(frame.group, frame.number), sprite ? QPoint(sprite->axisX, sprite->axisY) : QPoint(),
                       frame);
    position_->setText(tr("Element %1 of %2, tick %3%4")
                           .arg(element)
                           .arg(static_cast<int>(animation.frames.size()))
                           .arg(tick_)
                           .arg(sprite ? "" : tr(", no sprite %1,%2").arg(frame.group).arg(frame.number)));
    if (!filling_ && elements_->currentRow() != element) {
        filling_ = true;
        elements_->setCurrentCell(element, std::max(elements_->currentColumn(), 0));
        filling_ = false;
    }
}

void MainWindow::togglePlay() {
    playing_ = !playing_;
    play_->setText(playing_ ? tr("Pause") : tr("Play"));
}

void MainWindow::step(int elements) {
    if (current_ < 0 || actions_[current_].animation.frames.empty()) return;
    const Animation& animation = actions_[current_].animation;
    int count = static_cast<int>(animation.frames.size());
    int element = (animation.elementAt(animation.wrap(tick_)) + elements + count) % count;
    playing_ = false;
    play_->setText(tr("Play"));
    tick_ = animation.startOf(element);
    updatePreview();
}

void MainWindow::edit(const QString& label, const std::function<void(AirDocument&)>& change) {
    AirDocument changed = air_;
    try {
        change(changed);
    } catch (const std::invalid_argument& e) {
        statusBar()->showMessage(tr("Not changed: %1").arg(e.what()), 6000);
        showElements();
        return;
    }
    std::string after = changed.text();
    if (after == air_.text()) return;
    undo_.push(new TextEdit(this, label, air_.text(), after));
}

void MainWindow::editCell(int row, int column) {
    if (filling_ || current_ < 0) return;
    size_t line = actions_[current_].elementLines[row];
    std::string text = elements_->item(row, column)->text().trimmed().toStdString();
    edit(tr("Edit %1").arg(columns[column]),
         [&](AirDocument& doc) { doc.setField(line, static_cast<size_t>(column), text); });
}

void MainWindow::dragOffset(int dx, int dy) {
    if (current_ < 0 || actions_[current_].animation.frames.empty()) return;
    const auto& action = actions_[current_];
    int element = action.animation.elementAt(action.animation.wrap(tick_));
    size_t line = action.elementLines[element];
    const Frame& frame = action.animation.frames[element];
    edit(tr("Move element"), [&](AirDocument& doc) {
        doc.setField(line, AirDocument::X, std::to_string(frame.x + dx));
        doc.setField(line, AirDocument::Y, std::to_string(frame.y + dy));
    });
}

void MainWindow::selectAction(int number) {
    for (size_t i = 0; i < actions_.size(); ++i)
        if (actions_[i].number == number) {
            actionList_->setCurrentRow(static_cast<int>(i));
            return;
        }
}

void MainWindow::setTick(int tick) {
    playing_ = false;
    play_->setText(tr("Play"));
    tick_ = tick;
    updatePreview();
}

bool MainWindow::saveScreenshot(const QString& file) { return grab().save(file); }

}
