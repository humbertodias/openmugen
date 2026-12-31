// SPDX-License-Identifier: MIT

#include "stage_window.hpp"

#include <QCheckBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFormLayout>
#include <QListWidget>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QSlider>
#include <QVBoxLayout>
#include <cmath>

#include <mugen/document/stage.hpp>

#include "paths.hpp"
#include "stage_view.hpp"

namespace om::editor {

StageWindow::StageWindow(QWidget* parent) : QMainWindow(parent) {
    QMenu* file = menuBar()->addMenu(tr("&File"));
    file->addAction(tr("&Open stage..."), QKeySequence::Open, this, &StageWindow::open);
    file->addAction(tr("&Close"), QKeySequence::Close, this, &QWidget::close);

    view_ = new StageView;
    layers_ = new QListWidget;
    auto* dock = new QDockWidget(tr("Layers"), this);
    dock->setFeatures(QDockWidget::NoDockWidgetFeatures);
    dock->setWidget(layers_);
    addDockWidget(Qt::LeftDockWidgetArea, dock);

    cameraX_ = new QSlider(Qt::Horizontal);
    cameraY_ = new QSlider(Qt::Horizontal);
    play_ = new QPushButton(tr("Play"));
    play_->setCheckable(true);
    auto* guides = new QCheckBox(tr("Ground and start positions"));
    guides->setChecked(true);

    auto* controls = new QFormLayout;
    controls->addRow(tr("Camera X"), cameraX_);
    controls->addRow(tr("Camera Y"), cameraY_);
    controls->addRow(play_, guides);
    auto* central = new QWidget;
    auto* column = new QVBoxLayout(central);
    column->addWidget(view_, 1);
    column->addLayout(controls);
    setCentralWidget(central);

    connect(cameraX_, &QSlider::valueChanged, this, [this] { moveCamera(); });
    connect(cameraY_, &QSlider::valueChanged, this, [this] { moveCamera(); });
    connect(guides, &QCheckBox::toggled, this, [this](bool on) { view_->setGuides(on); });
    connect(play_, &QPushButton::toggled, this, [this](bool on) {
        if (on) timer_.start(1000 / 60);
        else timer_.stop();
    });
    connect(&timer_, &QTimer::timeout, this, [this] { view_->setTick(view_->tick() + 1); });
    connect(layers_, &QListWidget::itemChanged, this, [this](QListWidgetItem* item) {
        view_->setLayerShown(layers_->row(item), item->checkState() == Qt::Checked);
    });
    setWindowTitle(tr("Stage - OpenMugen Editor"));
}

bool StageWindow::openStage(const QString& def) {
    try {
        const StageDocument document = StageDocument::load(pathOf(def));
        if (!document.isStage()) throw std::runtime_error("not a stage");
        auto stage = std::make_unique<Stage>();
        stage->load(pathOf(def));
        const auto written = document.layers();
        play_->setChecked(false);
        layers_->clear();
        cameraX_->setRange(static_cast<int>(std::floor(stage->bounds.left)),
                           static_cast<int>(std::ceil(stage->bounds.right)));
        cameraY_->setRange(static_cast<int>(std::floor(std::min(0.0, stage->boundHigh))), 0);
        cameraX_->setValue(0);
        cameraY_->setValue(0);
        const QString name = QString::fromStdString(stage->name);
        view_->setStage(std::move(stage));
        for (const auto& layer : written) {
            auto* item = new QListWidgetItem(
                QString("%1 (%2)").arg(QString::fromStdString(layer.name), QString::fromStdString(layer.type)),
                layers_);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Checked);
        }
        setWindowTitle(name + " - OpenMugen Editor");
        return true;
    } catch (const std::exception& e) {
        QMessageBox::warning(this, tr("Open stage"), tr("Can't open %1:\n%2").arg(def, e.what()));
        return false;
    }
}

void StageWindow::setTick(int tick) { view_->setTick(tick); }

bool StageWindow::saveScreenshot(const QString& file) { return grab().save(file, "PNG"); }

void StageWindow::open() {
    const QString def = QFileDialog::getOpenFileName(this, tr("Open stage"), {}, tr("Stage (*.def)"));
    if (!def.isEmpty()) openStage(def);
}

void StageWindow::moveCamera() { view_->setCamera(cameraX_->value(), cameraY_->value()); }

}
