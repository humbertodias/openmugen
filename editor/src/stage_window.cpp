// SPDX-License-Identifier: MIT

#include "stage_window.hpp"

#include <QCheckBox>
#include <QCloseEvent>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenuBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSlider>
#include <QStatusBar>
#include <QUndoCommand>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

#include <mugen/formats/text.hpp>

#include "dialogs.hpp"
#include "paths.hpp"
#include "sprites_page.hpp"
#include "stage_animations.hpp"
#include "stage_view.hpp"
#ifdef Q_OS_WASM
#include "web_files.hpp"
#endif

namespace om::editor {

namespace {

struct Field {
    const char* section;
    const char* key;
    const char* label;
};

const Field layerKeys[] = {
    {"", "type", "Type"},
    {"", "spriteno", "Sprite (group, number)"},
    {"", "actionno", "Action"},
    {"", "start", "Start (x, y)"},
    {"", "delta", "Delta (x, y)"},
    {"", "tile", "Tile (x, y)"},
    {"", "tilespacing", "Tile spacing"},
    {"", "velocity", "Velocity"},
    {"", "layerno", "Layer (-1 far back, 0 back, 1 front)"},
    {"", "mask", "Mask"},
    {"", "trans", "Transparency"},
    {"", "alpha", "Alpha"},
    {"", "window", "Window"},
    {"", "width", "Width (parallax)"},
    {"", "xscale", "X scale (parallax)"},
    {"", "yscalestart", "Y scale start"},
    {"", "yscaledelta", "Y scale delta"},
};

const Field stageKeys[] = {
    {"info", "name", "Name"},
    {"camera", "boundleft", "Camera left"},
    {"camera", "boundright", "Camera right"},
    {"camera", "boundhigh", "Camera high"},
    {"camera", "verticalfollow", "Vertical follow"},
    {"camera", "floortension", "Floor tension"},
    {"camera", "startzoom", "Start zoom"},
    {"camera", "zoomin", "Zoom in"},
    {"camera", "zoomout", "Zoom out"},
    {"playerinfo", "p1startx", "Player 1 start"},
    {"playerinfo", "p2startx", "Player 2 start"},
    {"stageinfo", "zoffset", "Ground"},
    {"shadow", "intensity", "Shadow intensity"},
    {"shadow", "yscale", "Shadow Y scale"},
    {"reflection", "intensity", "Reflection"},
    {"music", "bgmusic", "Music"},
};

}

class StageEdit : public QUndoCommand {
public:
    StageEdit(StageWindow& window, const QString& label, std::string before, std::string after, int layerBefore,
              int layerAfter)
        : QUndoCommand(label), window_(window), before_(std::move(before)), after_(std::move(after)),
          layerBefore_(layerBefore), layerAfter_(layerAfter) {}
    void undo() override { window_.setText(before_, layerBefore_); }
    void redo() override { window_.setText(after_, layerAfter_); }

private:
    StageWindow& window_;
    std::string before_, after_;
    int layerBefore_, layerAfter_;
};

std::vector<std::filesystem::path> findStages(const std::filesystem::path& folder) {
    std::vector<std::filesystem::path> found;
    std::error_code error;
    for (auto it = std::filesystem::recursive_directory_iterator(folder, error);
         !error && it != std::filesystem::recursive_directory_iterator(); it.increment(error)) {
        if (!it->is_regular_file() || lower(it->path().extension().string()) != ".def") continue;
        try {
            if (StageDocument::load(it->path()).isStage()) found.push_back(it->path());
        } catch (const std::exception&) {
        }
    }
    std::sort(found.begin(), found.end());
    return found;
}

void chooseStage(QWidget* parent, std::function<void(const QString&)> then) {
#ifdef Q_OS_WASM
    // The user's files aren't the page's: the folder with the stage is uploaded. Its sprites are looked for next to
    // it and in the folder above, as the game does, so a stages folder with both works.
    chooseFolder([parent, then = std::move(then)](const std::filesystem::path& folder) {
        std::vector<std::filesystem::path> stages = findStages(folder);
        if (stages.empty()) return warn(parent, QObject::tr("Open stage"), QObject::tr("The folder has no stage DEF."));
        if (stages.size() == 1) return then(textOf(stages.front()));
        QStringList names;
        for (const auto& stage : stages) names << textOf(stage.lexically_relative(folder));
        askChoice(parent, QObject::tr("Open stage"), QObject::tr("Stage:"), names, [stages, then](int index) {
            if (index >= 0) then(textOf(stages[static_cast<size_t>(index)]));
        });
    });
#else
    const QString def =
        QFileDialog::getOpenFileName(parent, QObject::tr("Open stage"), {}, QObject::tr("Stage (*.def)"));
    if (!def.isEmpty()) then(def);
#endif
}

bool makeStage(const QImage& image, const std::filesystem::path& def, QString& error) {
    const std::filesystem::path sff = std::filesystem::path(def).replace_extension(".sff");
    for (const auto& file : {def, sff})
        if (std::filesystem::exists(file)) {
            error = QObject::tr("%1 is already there.").arg(textOf(file));
            return false;
        }
    // SFF v1 when the image fits in a palette of its own, otherwise v2, which keeps its colors.
    int version = 1;
    QString ignored;
    std::optional<Sprite> sprite = spriteFromImage(image, nullptr, 1, ignored);
    if (!sprite) {
        version = 2;
        sprite = spriteFromImage(image, nullptr, 2, error);
        if (!sprite) return false;
    }
    sprite->group = sprite->number = 0;
    sprite->axisY = 0;  // drawn from the top of the screen
    const int width = sprite->width;
    try {
        SpriteFile sprites;
        sprites.insert(0, std::move(*sprite));
        sprites.save(sff, version);
        StageDocument::create(def.stem().string(), sff.filename().string(), width).save(def);
    } catch (const std::exception& e) {
        std::filesystem::remove(sff);
        error = QString::fromUtf8(e.what());
        return false;
    }
    return true;
}

void newStage(QWidget* parent, std::function<void(const QString&)> then) {
    QFileDialog::getOpenFileContent(QObject::tr("Images (*.png *.bmp *.gif)"),
                                    [parent, then = std::move(then)](const QString& name, const QByteArray& content) {
                                        if (name.isEmpty()) return;
                                        const QImage image = QImage::fromData(content);
#ifdef Q_OS_WASM
                                        // In the page's files, in a folder of its own.
                                        const std::filesystem::path folder = "/newstage";
                                        std::filesystem::remove_all(folder);
                                        std::filesystem::create_directories(folder);
                                        std::filesystem::path def =
                                            folder / pathOf(QFileInfo(name).completeBaseName() + ".def");
#else
            const QString chosen = QFileDialog::getSaveFileName(
                parent, QObject::tr("New stage"), QFileInfo(name).completeBaseName() + ".def",
                QObject::tr("Stage (*.def)"), nullptr, QFileDialog::DontConfirmOverwrite);
            if (chosen.isEmpty()) return;
            std::filesystem::path def = pathOf(chosen);
            if (def.extension() != ".def") def += ".def";
#endif
                                        QString error;
                                        if (!makeStage(image, def, error))
                                            return warn(parent, QObject::tr("New stage"), error);
#ifdef Q_OS_WASM
                                        // Both go to the user now, to put in a folder of their own; Save downloads the
                                        // DEF again.
                                        download(std::filesystem::path(def).replace_extension(".sff"));
                                        download(def);
#endif
                                        then(textOf(def));
                                    });
}

StageWindow::~StageWindow() {
#ifdef Q_OS_WASM
    setUnsaved(this, false);
#endif
}

StageWindow::StageWindow(QWidget* parent) : QMainWindow(parent) {
    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&New stage..."), this,
                    [this] { whenSaved([this] { newStage(this, [this](const QString& def) { openStage(def); }); }); });
    file->addAction(tr("&Open stage..."), QKeySequence::Open, this, &StageWindow::open);
    file->addAction(tr("&Save"), QKeySequence::Save, this, &StageWindow::save);
    file->addAction(tr("&Close"), QKeySequence::Close, this, &QWidget::close);
    QMenu* editMenu = menuBar()->addMenu(tr("&Edit"));
    QAction* undo = undo_.createUndoAction(this);
    undo->setShortcut(QKeySequence::Undo);
    QAction* redo = undo_.createRedoAction(this);
    redo->setShortcut(QKeySequence::Redo);
    editMenu->addActions({undo, redo});

    view_ = new StageView;
    layers_ = new QListWidget;
    auto* left = new QWidget;
    auto* leftColumn = new QVBoxLayout(left);
    leftColumn->addWidget(layers_);
    auto* buttons = new QHBoxLayout;
    const auto button = [&](const QString& text, auto slot) {
        auto* b = new QPushButton(text);
        connect(b, &QPushButton::clicked, this, slot);
        buttons->addWidget(b);
    };
    button(tr("Add"), [this] { askNewLayer(); });
    button(tr("Remove"), [this] { removeLayer(); });
    button(tr("Up"), [this] { moveLayer(false); });
    button(tr("Down"), [this] { moveLayer(true); });
    leftColumn->addLayout(buttons);
    auto* leftDock = new QDockWidget(tr("Layers"), this);
    leftDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    leftDock->setWidget(left);
    addDockWidget(Qt::LeftDockWidgetArea, leftDock);

    auto* right = new QWidget;
    auto* rightColumn = new QVBoxLayout(right);
    const auto form = [&](const QString& title, const Field* fields, int count, QList<QLineEdit*>& edits, bool layer) {
        auto* group = new QFormLayout;
        group->addRow(new QLabel("<b>" + title + "</b>"));
        for (int i = 0; i < count; ++i) {
            auto* line = new QLineEdit;
            line->setObjectName(QString("%1/%2").arg(layer ? "layer" : fields[i].section, fields[i].key));
            connect(line, &QLineEdit::editingFinished, this, [this, i, layer] {
                if (layer) editLayerField(i);
                else editStageField(i);
            });
            group->addRow(tr(fields[i].label), line);
            edits.append(line);
        }
        rightColumn->addLayout(group);
    };
    form(tr("Layer"), layerKeys, std::size(layerKeys), layerFields_, true);
    form(tr("Stage"), stageKeys, std::size(stageKeys), stageFields_, false);
    rightColumn->addStretch();
    auto* scroll = new QScrollArea;
    scroll->setWidget(right);
    scroll->setWidgetResizable(true);
    scroll->setMinimumWidth(320);
    auto* rightDock = new QDockWidget(tr("Properties"), this);
    rightDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    rightDock->setWidget(scroll);
    addDockWidget(Qt::RightDockWidgetArea, rightDock);
    // The stage's SFF, as a character's Sprites tab shows it; a stage's sprites aren't recolored.
    spritesPage_ = new SpritesPage(&sff_, &sff_, &undo_);
    spritesPage_->setUsage([this](int group, int number) {
        QStringList out;
        const Stage* stage = view_->stage();
        if (!stage) return out;
        // The layers that show it themselves, then the actions whose elements do (shown by layers with that action).
        const auto written = document_.layers();
        for (size_t i = 0; i < stage->layers.size() && i < written.size(); ++i)
            if (stage->layers[i].anim < 0 && stage->layers[i].group == group && stage->layers[i].number == number)
                out << tr("layer %1").arg(QString::fromStdString(written[i].name));
        for (const auto& [action, animation] : stage->animations)
            for (const Frame& frame : animation.frames)
                if (frame.group == group && frame.number == number) {
                    out << tr("action %1").arg(action);
                    break;
                }
        return out;
    });
    connect(spritesPage_, &SpritesPage::message, this,
            [this](const QString& text) { statusBar()->showMessage(text, 6000); });
    connect(spritesPage_, &SpritesPage::spritesChanged, this, [this] {
        reload(currentLayer());
        updateTitle();
    });
    auto* spritesDock = new QDockWidget(tr("Sprites"), this);
    spritesDock->setObjectName("spritesDock");
    spritesDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    spritesDock->setWidget(spritesPage_);
    addDockWidget(Qt::RightDockWidgetArea, spritesDock);
    tabifyDockWidget(rightDock, spritesDock);
    // The stage's [Begin Action n], edited in the DEF's text like the layers.
    animations_ = new StageAnimations;
    animations_->setEdit([this](const QString& label, const std::string& text) {
        edit(label, StageDocument::parse(text), currentLayer());
    });
    connect(animations_, &StageAnimations::message, this,
            [this](const QString& text) { statusBar()->showMessage(text, 6000); });
    auto* animationsDock = new QDockWidget(tr("Animations"), this);
    animationsDock->setObjectName("animationsDock");
    animationsDock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    animationsDock->setWidget(animations_);
    addDockWidget(Qt::RightDockWidgetArea, animationsDock);
    tabifyDockWidget(spritesDock, animationsDock);
    rightDock->raise();
    connect(spritesPage_, &SpritesPage::edited, spritesDock, &QDockWidget::raise);

    cameraX_ = new QSlider(Qt::Horizontal);
    cameraX_->setObjectName("cameraX");
    cameraY_ = new QSlider(Qt::Horizontal);
    zoom_ = new QSlider(Qt::Horizontal);
    zoom_->setObjectName("zoom");
    zoomText_ = new QLabel;
    play_ = new QPushButton(tr("Play"));
    play_->setCheckable(true);
    auto* guides = new QCheckBox(tr("Ground and start positions"));
    guides->setObjectName("guides");
    fighters_ = new QCheckBox(tr("Fighters"));
    fighters_->setObjectName("fighters");
    fighters_->setEnabled(false);
    fighters_->setToolTip(tr("Open the stage from a character's window to see that character here."));
    connect(fighters_, &QCheckBox::toggled, this, [this](bool on) { view_->setFightersShown(on); });
    guides->setChecked(true);

    auto* controls = new QFormLayout;
    controls->addRow(tr("Camera X"), cameraX_);
    controls->addRow(tr("Camera Y"), cameraY_);
    auto* zoomRow = new QHBoxLayout;
    zoomRow->addWidget(zoom_, 1);
    zoomRow->addWidget(zoomText_);
    controls->addRow(tr("Zoom"), zoomRow);
    auto* shown = new QHBoxLayout;
    shown->addWidget(guides);
    shown->addWidget(fighters_);
    shown->addStretch();
    controls->addRow(play_, shown);
    auto* central = new QWidget;
    auto* column = new QVBoxLayout(central);
    column->addWidget(view_, 1);
    column->addLayout(controls);
    setCentralWidget(central);
    statusBar();

    connect(cameraX_, &QSlider::valueChanged, this, [this] { moveCamera(); });
    connect(cameraY_, &QSlider::valueChanged, this, [this] { moveCamera(); });
    connect(zoom_, &QSlider::valueChanged, this, [this] {
        view_->setZoom(zoom_->value() / 100.0);
        zoomText_->setText(QString::number(zoom_->value() / 100.0, 'f', 2));
        fitCamera();
    });
    connect(guides, &QCheckBox::toggled, this, [this](bool on) { view_->setGuides(on); });
    connect(play_, &QPushButton::toggled, this, [this](bool on) {
        if (on) timer_.start(1000 / 60);
        else timer_.stop();
    });
    connect(&timer_, &QTimer::timeout, this, [this] { view_->setTick(view_->tick() + 1); });
    connect(layers_, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        if (filling_) return;
        const int row = layers_->row(item);
        const bool shown = item->checkState() == Qt::Checked;
        if (shown) hidden_.remove(row);
        else hidden_.insert(row);
        view_->setLayerShown(row, shown);
    });
    connect(layers_, &QListWidget::currentRowChanged, this, [this] {
        if (!filling_) fillLayerFields();
    });
    connect(view_, &StageView::dragged, this, &StageWindow::moveOffset);
    connect(&undo_, &QUndoStack::cleanChanged, this, [this] { updateTitle(); });
    updateTitle();
}

bool StageWindow::openStage(const QString& def) {
    try {
        StageDocument document = StageDocument::load(pathOf(def));
        if (!document.isStage()) throw std::runtime_error("not a stage");
        const QString previous = def_;
        const StageDocument before = document_;
        def_ = def;
        document_ = document;
        hidden_.clear();
        play_->setChecked(false);
        sffFile_.clear();  // read again from the stage's SFF
        spritesPage_->setSaved();
        if (!reload(0)) {
            def_ = previous;
            document_ = before;
            return false;
        }
        saved_ = document_.text();
        undo_.clear();
        zoom_->setValue(static_cast<int>(std::lround(view_->stage()->bounds.startZoom * 100)));
        cameraX_->setValue(0);
        cameraY_->setValue(0);
        updateTitle();
        return true;
    } catch (const std::exception& e) {
        warn(this, tr("Open stage"), tr("Can't open %1:\n%2").arg(def, e.what()));
        return false;
    }
}

bool StageWindow::reload(int layer) {
    auto stage = std::make_unique<Stage>();
    try {
        stage->load(pathOf(def_), document_.text());
    } catch (const std::exception& e) {
        warn(this, tr("Stage"), tr("Can't read the stage:\n%1").arg(e.what()));
        return false;
    }
    bool read = false;  // the SFF was read again: the panel shows it once the view has the stage
    // The SFF as edited, while the stage names the same one; another one named, when nothing is left to save, is read.
    if (stage->spritesFile == sffFile_ && !sffFile_.empty()) {
        stage->sprites = sff_;
    } else if (!spritesPage_->changed()) {
        sff_ = stage->sprites;
        sffFile_ = stage->spritesFile;
        read = true;
    }
    const int tick = view_->tick();
    cameraY_->blockSignals(true);
    cameraY_->setRange(static_cast<int>(std::floor(std::min(0.0, stage->boundHigh))), 0);
    cameraY_->blockSignals(false);
    {
        // The zoom as the game keeps it: between zoomout and zoomin, starting at startzoom.
        QSignalBlocker block(zoom_);
        zoom_->setRange(static_cast<int>(std::lround(stage->bounds.zoomOut * 100)),
                        static_cast<int>(std::lround(stage->bounds.zoomIn * 100)));
        zoom_->setEnabled(zoom_->minimum() < zoom_->maximum());
    }
    view_->setStage(std::move(stage));
    view_->setZoom(zoom_->value() / 100.0);
    zoomText_->setText(QString::number(zoom_->value() / 100.0, 'f', 2));
    fitCamera();
    view_->setTick(tick);
    animations_->setText(document_.text());
    if (read) spritesPage_->open();
    moveCamera();

    filling_ = true;
    layers_->clear();
    const auto written = document_.layers();
    for (size_t i = 0; i < written.size(); ++i) {
        auto* item = new QListWidgetItem(
            QString("%1 (%2)").arg(QString::fromStdString(written[i].name), QString::fromStdString(written[i].type)),
            layers_);
        item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
        item->setCheckState(hidden_.contains(i) ? Qt::Unchecked : Qt::Checked);
        view_->setLayerShown(static_cast<int>(i), !hidden_.contains(i));
    }
    layers_->setCurrentRow(std::min(layer, layers_->count() - 1));
    filling_ = false;
    fillLayerFields();
    fillStageFields();
    return true;
}

int StageWindow::currentLayer() const { return layers_->currentRow(); }

void StageWindow::selectLayer(int index) { layers_->setCurrentRow(index); }

void StageWindow::fillLayerFields() {
    const auto written = document_.layers();
    const int row = currentLayer();
    const bool some = row >= 0 && row < static_cast<int>(written.size());
    const auto& ini = document_.ini();
    for (int i = 0; i < layerFields_.size(); ++i) {
        QString value;
        if (some)
            if (auto entry = ini.findEntry(written[row].line, layerKeys[i].key))
                value = QString::fromStdString(std::string(ini.lines()[*entry].value()));
        layerFields_[i]->setText(value);
        layerFields_[i]->setEnabled(some);
    }
}

void StageWindow::fillStageFields() {
    for (int i = 0; i < stageFields_.size(); ++i) {
        const auto value = document_.ini().get(stageKeys[i].section, stageKeys[i].key);
        stageFields_[i]->setText(QString::fromStdString(value.value_or("")));
    }
}

void StageWindow::editLayerField(int field) {
    const auto written = document_.layers();
    const int row = currentLayer();
    if (row < 0 || row >= static_cast<int>(written.size())) return;
    const size_t header = written[row].line;
    const std::string value = trim(layerFields_[field]->text().toStdString());
    const auto entry = document_.ini().findEntry(header, layerKeys[field].key);
    const std::string old = entry ? std::string(document_.ini().lines()[*entry].value()) : "";
    if (value == old) return;
    StageDocument changed = document_;
    try {
        if (value.empty()) changed.ini().remove(*entry);
        else changed.set(header, layerKeys[field].key, value);
    } catch (const std::exception& e) {
        statusBar()->showMessage(e.what(), 5000);
        fillLayerFields();
        return;
    }
    edit(tr("Edit layer"), changed, row);
}

void StageWindow::editStageField(int field) {
    const Field& key = stageKeys[field];
    const std::string value = trim(stageFields_[field]->text().toStdString());
    const std::string old = document_.ini().get(key.section, key.key).value_or("");
    if (value == old) return;
    StageDocument changed = document_;
    if (value.find(';') != std::string::npos) {
        statusBar()->showMessage(tr("A value can't hold ';'"), 5000);
        fillStageFields();
        return;
    }
    if (value.empty()) {
        const auto section = changed.ini().findSection(key.section);
        changed.ini().remove(*changed.ini().findEntry(*section, key.key));
    } else {
        changed.ini().set(key.section, key.key, value);
    }
    edit(tr("Edit stage"), changed, currentLayer());
}

bool StageWindow::edit(const QString& label, const StageDocument& changed, int layer) {
    if (changed.text() == document_.text()) return false;
    Stage check;
    try {
        check.load(pathOf(def_), changed.text());
    } catch (const std::exception& e) {
        statusBar()->showMessage(e.what(), 5000);
        fillLayerFields();
        fillStageFields();
        return false;
    }
    undo_.push(new StageEdit(*this, label, document_.text(), changed.text(), currentLayer(), layer));
    return true;
}

void StageWindow::setText(const std::string& text, int layer) {
    document_ = StageDocument::parse(text);
    reload(layer);
}

void StageWindow::askNewLayer() {
    askText(this, tr("Add layer"), tr("Name of the new layer:"), {}, [this](const QString& name) {
        if (!name.isEmpty()) addLayer(name);
    });
}

void StageWindow::addLayer(const QString& name) {
    StageDocument changed = document_;
    try {
        changed.addLayer(name.toStdString());
    } catch (const std::exception& e) {
        statusBar()->showMessage(e.what(), 5000);
        return;
    }
    edit(tr("Add layer"), changed, static_cast<int>(changed.layers().size()) - 1);
}

void StageWindow::removeLayer() {
    const auto written = document_.layers();
    const int row = currentLayer();
    if (row < 0 || row >= static_cast<int>(written.size())) return;
    StageDocument changed = document_;
    changed.removeLayer(written[row].line);
    hidden_.clear();
    edit(tr("Remove layer"), changed, std::max(0, row - 1));
}

void StageWindow::moveLayer(bool down) {
    const auto written = document_.layers();
    const int row = currentLayer();
    const int other = row + (down ? 1 : -1);
    if (row < 0 || other < 0 || other >= static_cast<int>(written.size())) return;
    StageDocument changed = document_;
    changed.moveLayer(written[row].line, down);
    hidden_.clear();
    edit(tr("Move layer"), changed, other);
}

void StageWindow::moveOffset(int dx, int dy) {
    const auto written = document_.layers();
    const int row = currentLayer();
    if (row < 0 || row >= static_cast<int>(written.size()) || (dx == 0 && dy == 0)) return;
    const auto parts = splitList(
        document_.ini().findEntry(written[row].line, "start")
            ? std::string(document_.ini().lines()[*document_.ini().findEntry(written[row].line, "start")].value())
            : std::string());
    const auto moved = [&](size_t at, int by) { return QString::number(numberAt(parts, at, 0) + by).toStdString(); };
    StageDocument changed = document_;
    changed.set(written[row].line, "start", moved(0, dx) + ", " + moved(1, dy));
    edit(tr("Move layer"), changed, row);
}

void StageWindow::setTick(int tick) { view_->setTick(tick); }

bool StageWindow::saveScreenshot(const QString& file) { return grab().save(file, "PNG"); }

bool StageWindow::save() {
    if (def_.isEmpty()) return false;
    try {
        document_.save(pathOf(def_));
        // In the version it was read in, as a character's.
        if (spritesPage_->changed() && sffFile_.empty())
            throw std::runtime_error(
                tr("The stage names no SFF ([BGdef] spr): its sprites can't be saved.").toStdString());
        if (spritesPage_->changed()) {
            sff_.save(sffFile_, sff_.version());
            spritesPage_->setSaved();
#ifdef Q_OS_WASM
            download(sffFile_);
#endif
        }
    } catch (const std::exception& e) {
        warn(this, tr("Save"), e.what());
        return false;
    }
#ifdef Q_OS_WASM
    // Saved in the page's files: the browser downloads it, for the user to put back in the stage's folder.
    download(pathOf(def_));
#endif
    saved_ = document_.text();
    undo_.setClean();
    updateTitle();
    statusBar()->showMessage(tr("Saved"), 3000);
    return true;
}

void StageWindow::whenSaved(std::function<void()> then) {
    if (!unsaved()) return then();
    askToSave(this, tr("Save the changes to the stage?"), [this, then = std::move(then)](bool keep) {
        if (!keep || save()) then();
    });
}

bool StageWindow::unsaved() const { return document_.text() != saved_ || spritesPage_->changed(); }

void StageWindow::closeEvent(QCloseEvent* event) {
    if (closing_ || !unsaved()) return event->accept();
    event->ignore();
    whenSaved([this] {
        closing_ = true;
        close();
    });
}

void StageWindow::open() {
    whenSaved([this] { chooseStage(this, [this](const QString& def) { openStage(def); }); });
}

void StageWindow::setFighter(std::shared_ptr<const SpriteFile> sprites, const Animation& standing) {
    const bool has = sprites != nullptr;
    view_->setFighter(std::move(sprites), standing);
    fighters_->setEnabled(has);
    fighters_->setChecked(has);
    fighters_->setToolTip(has ? tr("The character open in the editor, standing at the start positions, with the "
                                   "stage's shadow and reflection.")
                              : fighters_->toolTip());
}

void StageWindow::fitCamera() {
    const Stage* stage = view_->stage();
    if (!stage) return;
    const Bounds& bounds = stage->bounds;
    const double half = bounds.halfScreen / view_->zoom();
    double low = bounds.left - bounds.halfScreen + half;
    double high = bounds.right + bounds.halfScreen - half;
    if (low > high) low = high = (low + high) / 2;
    QSignalBlocker block(cameraX_);
    cameraX_->setRange(static_cast<int>(std::ceil(low)), static_cast<int>(std::floor(high)));
    moveCamera();
}

void StageWindow::moveCamera() { view_->setCamera(cameraX_->value(), cameraY_->value()); }

void StageWindow::updateTitle() {
    const QString name = view_ && view_->stage() ? QString::fromStdString(view_->stage()->name) : tr("Stage");
    setWindowTitle(name + (unsaved() ? " *" : "") + " - OpenMugen Editor");
#ifdef Q_OS_WASM
    setUnsaved(this, unsaved());
#endif
}

}
