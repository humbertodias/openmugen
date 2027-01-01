// SPDX-License-Identifier: MIT

#include "main_window.hpp"

#include "dialogs.hpp"
#include "paths.hpp"
#ifdef Q_OS_WASM
#include "web_files.hpp"
#endif

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QPushButton>
#include <QSplitter>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QUndoCommand>
#include <QVBoxLayout>
#include <algorithm>
#include <climits>
#include <fstream>
#include <stdexcept>

#include "commands_page.hpp"
#include "constants_page.hpp"
#include "preview.hpp"
#include "sounds_page.hpp"
#include "sprites_page.hpp"
#include "stage_window.hpp"
#include "states_page.hpp"
#include "text_files.hpp"

#include <mugen/formats/text.hpp>

namespace om::editor {

namespace {

const QStringList columns = {"Group", "Number", "X", "Y", "Time", "Flip", "Blend", "X scale", "Y scale", "Angle"};

}

// An edit of the AIR file, kept as its text before and after.
// An edit of one of the character's files, as its text before and after: one undo stack for both, so that undo
// goes back through the edits in the order they were made.
class TextEdit : public QUndoCommand {
public:
    TextEdit(MainWindow* window, MainWindow::Document document, const QString& label, std::string before,
             std::string after)
        : QUndoCommand(label), window_(window), document_(document), before_(std::move(before)),
          after_(std::move(after)) {}
    void undo() override { window_->setText(document_, before_); }
    void redo() override { window_->setText(document_, after_); }

private:
    MainWindow* window_;
    MainWindow::Document document_;
    std::string before_;
    std::string after_;
};

MainWindow::~MainWindow() {
#ifdef Q_OS_WASM
    setUnsaved(this, false);
#endif
}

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
    file->addAction(tr("Open s&tage..."), this,
                    [this] { chooseStage(this, [this](const QString& def) { openStageWindow(def); }); });
    file->addAction(tr("&New stage..."), this,
                    [this] { newStage(this, [this](const QString& def) { openStageWindow(def); }); });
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
    QMenu* help = menuBar()->addMenu(tr("&Help"));
    help->addAction(tr("&About OpenMugen Editor"), this, [this] { about(this); });

    actionList_ = new QListWidget;
    actionList_->setObjectName("actions");
    actionList_->setMinimumWidth(170);
    connect(actionList_, &QListWidget::currentRowChanged, this, &MainWindow::showAction);

    preview_ = new Preview;
    connect(preview_, &Preview::offsetDragged, this, &MainWindow::dragOffset);
    connect(preview_, &Preview::boxSelected, this, &MainWindow::chooseBox);
    connect(preview_, &Preview::boxChanged, this, &MainWindow::changeBox);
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
    palette_ = new QComboBox;
    palette_->setObjectName("palette");
    connect(palette_, &QComboBox::activated, this, [this](int index) {
        if (index >= 0) choosePalette(palette_->itemData(index).toInt());
    });
    auto button = [this](const QString& text, const char* name, auto slot) {
        auto* made = new QPushButton(text);
        made->setObjectName(name);
        connect(made, &QPushButton::clicked, this, slot);
        return made;
    };
    auto* editing = new QHBoxLayout;
    editing->addWidget(button(tr("Insert element"), "insertElement", &MainWindow::insertElement));
    editing->addWidget(button(tr("Remove element"), "removeElement", &MainWindow::removeElement));
    editing->addWidget(button(tr("Move up"), "moveElementUp", [this] { moveElement(false); }));
    editing->addWidget(button(tr("Move down"), "moveElementDown", [this] { moveElement(true); }));
    editing->addSpacing(12);
    editing->addWidget(button(tr("Add body box"), "addBodyBox", [this] { addBox(false); }));
    editing->addWidget(button(tr("Add attack box"), "addAttackBox", [this] { addBox(true); }));
    editing->addWidget(button(tr("Remove box"), "removeBox", &MainWindow::removeBox));
    editing->addWidget(button(tr("Own boxes"), "ownBoxes", &MainWindow::ownBoxes));
    editing->addSpacing(12);
    editing->addWidget(button(tr("Add action"), "addAction", &MainWindow::askNewAction));
    editing->addWidget(button(tr("Remove action"), "removeAction", &MainWindow::removeAction));
    editing->addStretch();
    boxInfo_ = new QLabel;
    auto* controls = new QHBoxLayout;
    controls->addWidget(play_);
    controls->addWidget(previous);
    controls->addWidget(next);
    controls->addWidget(boxes_);
    controls->addWidget(new QLabel(tr("Palette")));
    controls->addWidget(palette_);
    controls->addStretch();
    controls->addWidget(position_);

    elements_ = new QTableWidget(0, static_cast<int>(columns.size()));
    elements_->setObjectName("elements");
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
    centreLayout->addLayout(editing);
    centreLayout->addWidget(boxInfo_);
    auto* right = new QSplitter(Qt::Vertical);
    right->addWidget(centre);
    right->addWidget(elements_);
    right->setStretchFactor(0, 3);
    right->setStretchFactor(1, 2);
    auto* main = new QSplitter;
    main->addWidget(actionList_);
    main->addWidget(right);
    main->setStretchFactor(1, 1);
    tabs_ = new QTabWidget;
    tabs_->addTab(main, tr("Animations"));
    tabs_->addTab(buildCharacterPage(), tr("Character"));
    sources_ = new TextFiles;
    sources_->setParent(this);
    states_ = new StatesPage(sources_, &undo_);
    connect(states_, &StatesPage::message, this, [this](const QString& text) { statusBar()->showMessage(text, 6000); });
    connect(states_, &StatesPage::edited, this, [this] { tabs_->setCurrentWidget(states_); });
    tabs_->addTab(states_, tr("States"));
    commands_ = new CommandsPage(sources_, &undo_);
    connect(commands_, &CommandsPage::message, this,
            [this](const QString& text) { statusBar()->showMessage(text, 6000); });
    connect(commands_, &CommandsPage::edited, this, [this] { tabs_->setCurrentWidget(commands_); });
    tabs_->addTab(commands_, tr("Commands"));
    constants_ = new ConstantsPage(sources_, &undo_);
    connect(constants_, &ConstantsPage::message, this,
            [this](const QString& text) { statusBar()->showMessage(text, 6000); });
    connect(constants_, &ConstantsPage::edited, this, [this] { tabs_->setCurrentWidget(constants_); });
    tabs_->addTab(constants_, tr("Constants"));
    spritesPage_ = new SpritesPage(&sff_, &sprites_, &undo_);
    spritesPage_->setUsage([this](int group, int number) {
        QStringList out;
        for (const auto& action : actions_)
            for (const Frame& frame : action.animation.frames)
                if (frame.group == group && frame.number == number) {
                    out << tr("action %1").arg(action.number);
                    break;
                }
        return out;
    });
    connect(spritesPage_, &SpritesPage::message, this,
            [this](const QString& text) { statusBar()->showMessage(text, 6000); });
    connect(spritesPage_, &SpritesPage::edited, this, [this] { tabs_->setCurrentWidget(spritesPage_); });
    connect(spritesPage_, &SpritesPage::spritesChanged, this, &MainWindow::showSprites);
    tabs_->addTab(spritesPage_, tr("Sprites"));
    soundsPage_ = new SoundsPage(&snd_, &undo_);
    connect(soundsPage_, &SoundsPage::message, this,
            [this](const QString& text) { statusBar()->showMessage(text, 6000); });
    connect(soundsPage_, &SoundsPage::edited, this, [this] { tabs_->setCurrentWidget(soundsPage_); });
    tabs_->addTab(soundsPage_, tr("Sounds"));
    setCentralWidget(tabs_);
    resize(1100, 760);
}

void MainWindow::updateTitle() {
    QString name = files_.def.empty() ? tr("No character") : textOf(files_.def.filename());
    setWindowTitle(name + (undo_.isClean() ? "" : " *") + " - OpenMugen Editor");
#ifdef Q_OS_WASM
    setUnsaved(this, !undo_.isClean());
#endif
}

void MainWindow::fetchFiles(const std::filesystem::path& def, std::vector<MissingFile> missing,
                            std::function<void()> then) {
    if (missing.empty()) return then();
    const MissingFile file = missing.front();
    missing.erase(missing.begin());
    const QString text =
        tr("%1 names %2 = %3, which isn't in the folder uploaded. Choose it, or skip it.")
            .arg(textOf(def.filename()), QString::fromStdString(file.key), QString::fromStdString(file.written));
    askFile(this, tr("Open character"), text, [this, def, file, missing, then](bool choose) mutable {
        if (!choose) return fetchFiles(def, std::move(missing), std::move(then));
        QFileDialog::getOpenFileContent(
            {}, [this, def, file, missing, then](const QString& name, const QByteArray& content) mutable {
                if (!name.isEmpty()) {
                    std::error_code ignored;
                    std::filesystem::create_directories(file.path.parent_path(), ignored);
                    std::ofstream(file.path, std::ios::binary).write(content.constData(), content.size());
                }
                fetchFiles(def, std::move(missing), std::move(then));
            });
    });
}

bool MainWindow::openCharacter(const QString& def) {
    try {
        IniDocument doc = IniDocument::load(pathOf(def));
        CharacterFiles files = characterFiles(pathOf(def), doc);
        SpriteFile sprites;
        sprites.load(files.sprite);
        SoundFile sounds;
        if (!files.sound.empty() && std::filesystem::exists(files.sound)) sounds.load(files.sound);
        AirDocument air = AirDocument::load(files.anim);
        // Last: it reads all its files before showing any, so a failure leaves the character shown as it was.
        sources_->open(stateFiles(pathOf(def), doc));
        files_ = files;
        sff_ = std::move(sprites);
        snd_ = std::move(sounds);
        air_ = std::move(air);
        def_ = std::move(doc);
        savedDef_ = def_.text();
        savedAir_ = air_.text();
    } catch (const std::exception& e) {
        warn(this, tr("Open character"), tr("Can't open %1:\n%2").arg(def, e.what()));
        return false;
    }
    undo_.clear();
    current_ = -1;
    box_.reset();
    shownPalette_ = files_.palette;
    showSprites();
    fillPalettes();
    fillCharacter();
    states_->open();
    commands_->open(files_.cmd.empty() ? -1 : sources_->find(files_.cmd));
    constants_->open();
    spritesPage_->open();
    soundsPage_->open(!files_.sound.empty() && std::filesystem::exists(files_.sound));
    refresh();
    if (!actions_.empty()) actionList_->setCurrentRow(0);
    statusBar()->showMessage(textOf(files_.anim));
    updateTitle();
    return true;
}

void MainWindow::open() {
    whenSaved([this] {
#ifdef Q_OS_WASM
        // The user's files aren't the page's: their character's folder is uploaded into it.
        chooseFolder([this](const std::filesystem::path& folder) {
            std::filesystem::path def = findCharacter(folder);
            if (def.empty()) return warn(this, tr("Open character"), tr("The folder has no character DEF."));
            // Files the DEF names outside the folder, as ../common/fx.sff: each asked for, then put where the game
            // would look for it, in the page's files.
            std::vector<MissingFile> missing;
            try {
                missing = missingFiles(def, IniDocument::load(def));
            } catch (const std::exception&) {
            }
            fetchFiles(def, std::move(missing), [this, def] { openCharacter(textOf(def)); });
        });
#else
        QString def = QFileDialog::getOpenFileName(this, tr("Open character"), {}, tr("Character (*.def)"));
        if (!def.isEmpty()) openCharacter(def);
#endif
    });
}

bool MainWindow::save() {
    if (files_.anim.empty()) return false;
    std::vector<std::filesystem::path> written;
    try {
        if (air_.text() != savedAir_) {
            air_.save(files_.anim);
            savedAir_ = air_.text();
            written.push_back(files_.anim);
        }
        if (def_.text() != savedDef_) {
            def_.save(files_.def);
            savedDef_ = def_.text();
            written.push_back(files_.def);
        }
        QString error;
        if (!sources_->save(error, &written)) throw std::runtime_error(error.toStdString());
        // In the version it was read in; SFF v1 can't hold what the Sprites tab doesn't let into one.
        if (spritesPage_->changed()) {
            sff_.save(files_.sprite, sff_.version());
            spritesPage_->setSaved();
            written.push_back(files_.sprite);
        }
        if (soundsPage_->changed()) {
            snd_.save(files_.sound);
            soundsPage_->setSaved();
            written.push_back(files_.sound);
        }
    } catch (const std::exception& e) {
        warn(this, tr("Save"), e.what());
        return false;
    }
#ifdef Q_OS_WASM
    // Saved in the page's files: the browser downloads them, for the user to put back in the character's folder.
    for (const auto& file : written) download(file);
#endif
    undo_.setClean();
    statusBar()->showMessage(tr("Saved %1").arg(textOf(files_.anim)), 4000);
    return true;
}

void MainWindow::whenSaved(std::function<void()> then) {
    if (undo_.isClean()) return then();
    askToSave(this, tr("Save the changes to the character?"), [this, then = std::move(then)](bool keep) {
        if (!keep || save()) then();
    });
}

void MainWindow::closeEvent(QCloseEvent* event) {
    if (closing_ || undo_.isClean()) return event->accept();
    event->ignore();
    whenSaved([this] {
        closing_ = true;
        close();
    });
}

void MainWindow::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Space) togglePlay();
    else if (event->key() == Qt::Key_Comma) step(-1);
    else if (event->key() == Qt::Key_Period) step(1);
    else QMainWindow::keyPressEvent(event);
}

void MainWindow::setText(Document document, const std::string& text) {
    if (document == Document::Air) {
        air_ = AirDocument::parse(text);
        refresh();
        tabs_->setCurrentIndex(0);
        return;
    }
    def_ = IniDocument::parse(text);
    fillCharacter();
    // The palettes follow the DEF; the one shown stays if it is still there.
    int shown = palette_->currentIndex() >= 0 ? palette_->currentData().toInt() : files_.palette;
    readPalettes(files_, def_);
    fillPalettes();
    if (palette_->findData(shown) >= 0) choosePalette(shown);
    else if (palette_->count() > 0) choosePalette(palette_->itemData(0).toInt());
    tabs_->setCurrentIndex(1);
}

void MainWindow::refresh() {
    actions_ = air_.actions();
    airProblems_ = checkAnimations(parseIniText(air_.text()), files_.anim.filename(), &sff_);
    // The box chosen stays chosen while its line is still a box of the element shown.
    if (box_ && (*box_ >= air_.ini().lines().size() || air_.ini().lines()[*box_].kind != IniDocument::Kind::Entry))
        box_.reset();
    if (current_ >= static_cast<int>(actions_.size())) current_ = static_cast<int>(actions_.size()) - 1;
    fillActions();
    showElements();
    updatePreview();
}

QString MainWindow::airProblems(int first, int last) const {
    QStringList out;
    for (const Diagnostic& d : airProblems_)
        if (d.place.line >= first && d.place.line <= last)
            out << tr("Line %1: %2").arg(d.place.line).arg(QString::fromStdString(d.message));
    return out.join('\n');
}

void MainWindow::fillActions() {
    QSignalBlocker block(actionList_);
    actionList_->clear();
    for (size_t i = 0; i < actions_.size(); ++i) {
        const auto& action = actions_[i];
        auto* item = new QListWidgetItem(
            tr("%1  (%2)").arg(action.number).arg(static_cast<int>(action.animation.frames.size())));
        if (action.animation.frames.empty()) item->setForeground(Qt::gray);
        // Its lines: from its header to the next action's, or to the end.
        int last = i + 1 < actions_.size() ? static_cast<int>(actions_[i + 1].line) : INT_MAX;
        QString problems = airProblems(static_cast<int>(action.line) + 1, last);
        if (!problems.isEmpty()) {
            item->setForeground(QColor(0xc0, 0x30, 0x30));
            item->setToolTip(problems);
        }
        actionList_->addItem(item);
    }
    actionList_->setCurrentRow(current_);
}

void MainWindow::showAction(int index) {
    if (index == current_) return;
    current_ = index;
    tick_ = 0;
    box_.reset();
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
            auto* header = new QTableWidgetItem(label);
            int line = static_cast<int>(action.elementLines[row]) + 1;
            QString problems = airProblems(line, line);
            if (!problems.isEmpty()) {
                header->setForeground(QColor(0xc0, 0x30, 0x30));
                header->setToolTip(problems);
                for (int column = 0; column < elements_->columnCount(); ++column) {
                    elements_->item(row, column)->setForeground(QColor(0xc0, 0x30, 0x30));
                    elements_->item(row, column)->setToolTip(problems);
                }
            }
            elements_->setVerticalHeaderItem(row, header);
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
        boxInfo_->clear();
        return;
    }
    const Animation& animation = actions_[current_].animation;
    Frame frame = animation.sample(tick_);
    int element = animation.elementAt(animation.wrap(tick_));
    const Sprite* sprite = sprites_.find(frame.group, frame.number);
    // The element's boxes with their lines: a block's lines are in the order of the frame's boxes.
    std::vector<PreviewBox> boxes;
    bool chosenShown = false;
    for (const auto& block : air_.boxBlocks(actions_[current_].elementLines[element])) {
        const std::vector<Box>& list = block.attack ? frame.attack : frame.body;
        for (size_t i = 0; i < block.boxes.size() && i < list.size(); ++i) {
            boxes.push_back({list[i], block.attack, block.isDefault, block.boxes[i]});
            chosenShown = chosenShown || (box_ && *box_ == block.boxes[i]);
        }
    }
    // Body boxes first, so attack ones are drawn and picked on top.
    std::stable_partition(boxes.begin(), boxes.end(), [](const PreviewBox& b) { return !b.attack; });
    if (!chosenShown) box_.reset();
    preview_->setSelectedBox(box_);
    preview_->setFrame(image(frame.group, frame.number), sprite ? QPoint(sprite->axisX, sprite->axisY) : QPoint(),
                       frame, boxes);
    boxInfo_->setText(
        !box_ ? tr("Click a box to choose it; drag it to move it, or its corner to resize it.")
        : std::any_of(boxes.begin(), boxes.end(), [&](const PreviewBox& b) { return b.line == *box_ && b.isDefault; })
            ? tr("Default box (dashed): shared by every element without boxes of its own. Own boxes copies them "
                 "to this element, to edit them for it alone.")
            : tr("This element's own box."));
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
    undo_.push(new TextEdit(this, Document::Air, label, air_.text(), after));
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

int MainWindow::currentElement() const {
    if (current_ < 0 || actions_[current_].animation.frames.empty()) return -1;
    const Animation& animation = actions_[current_].animation;
    return animation.elementAt(animation.wrap(tick_));
}

void MainWindow::chooseBox(qsizetype line) {
    if (line < 0) box_.reset();
    else box_ = static_cast<size_t>(line);
    playing_ = false;
    play_->setText(tr("Play"));
    updatePreview();
}

void MainWindow::changeBox(qsizetype line, const Box& box) {
    box_ = static_cast<size_t>(line);
    edit(tr("Change box"), [&](AirDocument& doc) { doc.setBox(static_cast<size_t>(line), box); });
}

void MainWindow::insertElement() {
    int element = currentElement();
    if (element < 0) return;
    size_t line = actions_[current_].elementLines[element];
    // A copy of the element shown, after it: its fields as written, without its comment.
    std::string text(air_.ini().lines()[line].content());
    edit(tr("Insert element"), [&](AirDocument& doc) { doc.insertElement(line, text); });
    setTick(actions_[current_].animation.startOf(element + 1));
}

void MainWindow::removeElement() {
    int element = currentElement();
    if (element < 0) return;
    size_t line = actions_[current_].elementLines[element];
    edit(tr("Remove element"), [&](AirDocument& doc) { doc.removeElement(line); });
    setTick(current_ >= 0 && element > 0 ? actions_[current_].animation.startOf(element - 1) : 0);
}

void MainWindow::moveElement(bool down) {
    int element = currentElement();
    if (element < 0) return;
    size_t line = actions_[current_].elementLines[element];
    int frames = static_cast<int>(actions_[current_].animation.frames.size());
    int to = down ? element + 1 : element - 1;
    if (to < 0 || to >= frames) return;
    bool moved = false;  // refused, the element stays where it was, and the status bar says why
    edit(down ? tr("Move element down") : tr("Move element up"), [&](AirDocument& doc) {
        doc.moveElement(line, down);
        moved = true;
    });
    setTick(actions_[current_].animation.startOf(moved ? to : element));
}

void MainWindow::addBox(bool attack) {
    int element = currentElement();
    if (element < 0) return;
    size_t line = actions_[current_].elementLines[element];
    Box box = attack ? Box{10, -70, 40, -55} : Box{-15, -80, 15, 0};
    std::optional<size_t> added;
    edit(attack ? tr("Add attack box") : tr("Add body box"),
         [&](AirDocument& doc) { added = doc.addBox(line, attack, box); });
    box_ = added;
    setTick(actions_[current_].animation.startOf(element));
}

void MainWindow::removeBox() {
    if (!box_) return;
    size_t line = *box_;
    int element = currentElement();
    box_.reset();
    edit(tr("Remove box"), [&](AirDocument& doc) { doc.removeBox(line); });
    if (element >= 0) setTick(actions_[current_].animation.startOf(element));
}

void MainWindow::ownBoxes() {
    int element = currentElement();
    if (element < 0) return;
    size_t line = actions_[current_].elementLines[element];
    // The box chosen, if it is a default one: its kind and place, to choose its copy afterwards.
    std::optional<std::pair<bool, size_t>> chosen;
    bool shared = false;
    for (const auto& block : air_.boxBlocks(line)) {
        if (!block.isDefault) continue;
        shared = true;
        for (size_t i = 0; i < block.boxes.size(); ++i)
            if (box_ && *box_ == block.boxes[i]) chosen = std::make_pair(block.attack, i);
    }
    if (!shared) {
        statusBar()->showMessage(tr("This element's boxes are its own already"), 6000);
        return;
    }
    size_t moved = line;  // the element's line once the copies are written before it
    edit(tr("Own boxes"), [&](AirDocument& doc) {
        for (bool attack : {false, true}) {
            auto blocks = doc.boxBlocks(moved);
            if (std::none_of(blocks.begin(), blocks.end(),
                             [&](const auto& b) { return b.attack == attack && b.isDefault; }))
                continue;
            size_t before = doc.ini().lines().size();
            doc.ownBoxes(moved, attack);
            moved += doc.ini().lines().size() - before;
        }
    });
    box_.reset();
    if (chosen)
        for (const auto& block : air_.boxBlocks(moved))
            if (block.attack == chosen->first && chosen->second < block.boxes.size())
                box_ = block.boxes[chosen->second];
    setTick(actions_[current_].animation.startOf(element));
}

void MainWindow::fillPalettes() {
    QSignalBlocker block(palette_);
    palette_->clear();
    std::vector<int> numbers;
    for (const auto& act : files_.acts) numbers.push_back(act.first);
    for (int choice : sprites_.paletteChoices()) numbers.push_back(choice);
    std::sort(numbers.begin(), numbers.end());
    numbers.erase(std::unique(numbers.begin(), numbers.end()), numbers.end());
    for (int number : numbers) {
        auto act = files_.acts.find(number);
        QString name = act != files_.acts.end() ? textOf(act->second.filename()) : tr("in the SFF");
        palette_->addItem(tr("%1: %2").arg(number).arg(name), number);
    }
    palette_->setCurrentIndex(palette_->findData(files_.palette));
    palette_->setEnabled(palette_->count() > 1);
}

void MainWindow::choosePalette(int number) {
    shownPalette_ = number;
    {
        QSignalBlocker block(palette_);
        palette_->setCurrentIndex(palette_->findData(number));
    }
    showSprites();
    spritesPage_->redraw();
}

StageWindow* MainWindow::openStageWindow(const QString& def) {
    auto* window = new StageWindow(this);
    window->setAttribute(Qt::WA_DeleteOnClose);
    if (!window->openStage(def)) {
        delete window;
        return nullptr;
    }
    // The character open here, standing in the stage: action 0, in the palette shown.
    for (const auto& action : actions_)
        if (action.number == 0) {
            window->setFighter(std::make_shared<SpriteFile>(sprites_), action.animation);
            break;
        }
    window->show();
    return window;
}

void MainWindow::showSprites() {
    sprites_ = sff_;
    auto act = files_.acts.find(shownPalette_);
    if (act != files_.acts.end()) sprites_.applyPalette(act->second);
    else sprites_.selectPalette(shownPalette_);
    images_.clear();
    updatePreview();
    // A sprite added or removed: which elements show nothing.
    if (!actions_.empty()) {
        airProblems_ = checkAnimations(parseIniText(air_.text()), files_.anim.filename(), &sff_);
        fillActions();
        showElements();
    }
}

void MainWindow::askNewAction() {
    int next = 0;
    for (const auto& action : actions_) next = std::max(next, action.number + 1);
    askNumber(this, tr("Add action"), tr("Action number:"), next, [this](int number) { addAction(number); });
}

void MainWindow::addAction(int number) {
    for (const auto& action : actions_)
        if (action.number == number) {
            // The game would only ever play the first of the two.
            statusBar()->showMessage(tr("Action %1 is already there").arg(number), 6000);
            return;
        }
    // In number order: before the first action with a higher number, otherwise at the end.
    std::optional<size_t> before;
    for (const auto& action : actions_)
        if (action.number > number) {
            before = action.line;
            break;
        }
    edit(tr("Add action"), [&](AirDocument& doc) {
        size_t line = doc.addAction(number, before);
        doc.addElement(line, "0,0, 0,0, -1");
    });
    for (int i = static_cast<int>(actions_.size()) - 1; i >= 0; --i)
        if (actions_[i].number == number) {
            actionList_->setCurrentRow(i);
            break;
        }
}

void MainWindow::removeAction() {
    if (current_ < 0) return;
    size_t line = actions_[current_].line;
    int index = current_;
    edit(tr("Remove action"), [&](AirDocument& doc) { doc.removeAction(line); });
    // The row may keep its number, which wouldn't tell the list's signal: show the action in it here.
    int row = std::min(index, static_cast<int>(actions_.size()) - 1);
    {
        QSignalBlocker block(actionList_);
        actionList_->setCurrentRow(row);
    }
    current_ = -2;
    showAction(row);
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

// The DEF's fields the game reads, as written: quotes and all, so that nothing is lost on the way.
namespace {
const char* const infoKeys[] = {"name",   "displayname",  "versiondate", "mugenversion",
                                "author", "pal.defaults", "localcoord"};
const char* const fileKeys[] = {"cmd", "cns", "st", "stcommon", "sprite", "anim", "sound", "lua"};
// [Arcade]: the storyboards the game plays before a character's first arcade fight and after its last.
const char* const arcadeKeys[] = {"intro.storyboard", "ending.storyboard"};
}  // namespace

QWidget* MainWindow::buildCharacterPage() {
    auto* page = new QWidget;
    auto* columns = new QHBoxLayout(page);
    auto field = [this](QFormLayout* form, const QString& section, const QString& key, bool file) {
        auto* line = new QLineEdit;
        line->setObjectName("def/" + section + "/" + key);
        connect(line, &QLineEdit::editingFinished, this, [this, section, key] { editDef(section, key); });
        defFields_[section + "/" + key] = line;
        if (!file) {
            form->addRow(key, line);
            return;
        }
        auto* status = new QLabel;
        status->setObjectName("def/" + section + "/" + key + "/status");
        fileStatus_[section + "/" + key] = status;
        auto* row = new QHBoxLayout;
        row->addWidget(line, 1);
        row->addWidget(status);
        form->addRow(key, row);
    };
    auto* info = new QGroupBox("[Info]");
    auto* infoForm = new QFormLayout(info);
    for (const char* key : infoKeys) field(infoForm, "info", key, false);
    infoForm->addRow(
        new QLabel(tr("Values as written, with their quotes. sprite and anim take effect when the "
                      "character is opened again; the palettes at once.")));
    auto* files = new QGroupBox("[Files]");
    auto* filesForm = new QFormLayout(files);
    for (const char* key : fileKeys) field(filesForm, "files", key, true);
    auto* palettes = new QGroupBox(tr("[Files] palettes"));
    auto* palettesForm = new QFormLayout(palettes);
    for (int number = 1; number <= 12; ++number) field(palettesForm, "files", "pal" + QString::number(number), true);
    auto* arcade = new QGroupBox("[Arcade]");
    auto* arcadeForm = new QFormLayout(arcade);
    for (const char* key : arcadeKeys) field(arcadeForm, "arcade", key, true);
    arcadeForm->addRow(new QLabel(tr("Storyboards played before the first arcade fight and after the last.")));
    auto* left = new QVBoxLayout;
    left->addWidget(info);
    left->addWidget(files);
    left->addStretch();
    columns->addLayout(left, 1);
    auto* right = new QVBoxLayout;
    right->addWidget(palettes);
    right->addWidget(arcade);
    right->addStretch();
    columns->addLayout(right, 1);
    return page;
}

void MainWindow::fillCharacter() {
    for (auto it = defFields_.begin(); it != defFields_.end(); ++it) {
        QStringList parts = it.key().split('/');
        auto value = def_.get(parts[0].toStdString(), parts[1].toStdString());
        QSignalBlocker block(it.value());
        it.value()->setText(value ? QString::fromStdString(*value) : QString());
    }
    // Whether each file is there, found as the game finds it.
    std::filesystem::path base = files_.def.parent_path();
    for (auto it = fileStatus_.begin(); it != fileStatus_.end(); ++it) {
        QStringList parts = it.key().split('/');
        std::string section = parts[0].toStdString(), key = parts[1].toStdString();
        auto value = def_.get(section, key);
        // The game takes the storyboards' names without their quotes, and the other files' as written.
        if (value && section == "arcade") value = unquote(*value);
        bool required = section == "files" && (key == "sprite" || key == "anim" || key == "cmd" || key == "cns");
        QString text;
        QString color;
        if (!value || value->empty()) {
            text = required ? tr("required") : QString();
            color = "#c03030";
        } else if (std::filesystem::exists(resolveFile(base, *value))) {
            text = tr("found");
            color = "#308030";
        } else if (key == "stcommon") {
            text = tr("not in the character's folder: the game also looks in its data folders");
            color = "#a07000";
        } else {
            text = tr("not found");
            color = "#c03030";
        }
        it.value()->setText(text);
        it.value()->setStyleSheet("color: " + color);
    }
}

void MainWindow::editDef(const QString& section, const QString& key) {
    QLineEdit* line = defFields_[section + "/" + key];
    std::string text = line->text().trimmed().toStdString();
    std::string s = section.toStdString(), k = key.toStdString();
    auto value = def_.get(s, k);
    if (value ? *value == text : text.empty()) return;
    if (text.find(';') != std::string::npos) {
        // The game would take it as the start of a comment, and read the value cut there.
        statusBar()->showMessage(tr("Not changed: a value can't hold ';'"), 6000);
        fillCharacter();
        return;
    }
    IniDocument changed = def_;
    changed.set(s, k, text);
    undo_.push(new TextEdit(this, Document::Def, tr("Edit %1").arg(key), def_.text(), changed.text()));
}

bool MainWindow::saveScreenshot(const QString& file) { return grab().save(file); }

void MainWindow::showState(int number) {
    states_->showState(number);
    tabs_->setCurrentWidget(states_);
}

void MainWindow::showTab(const QString& name) {
    tabs_->setCurrentIndex(name == "character"   ? 1
                           : name == "states"    ? 2
                           : name == "commands"  ? 3
                           : name == "constants" ? 4
                           : name == "sprites"   ? 5
                           : name == "sounds"    ? 6
                                                 : 0);
}

}
