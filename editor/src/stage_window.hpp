// SPDX-License-Identifier: MIT

#pragma once

#include <QMainWindow>
#include <QTimer>

class QListWidget;
class QPushButton;
class QSlider;

namespace om::editor {

class StageView;

class StageWindow : public QMainWindow {
public:
    explicit StageWindow(QWidget* parent = nullptr);

    bool openStage(const QString& def);
    void setTick(int tick);
    bool saveScreenshot(const QString& file);

private:
    StageView* view_ = nullptr;
    QListWidget* layers_ = nullptr;
    QSlider* cameraX_ = nullptr;
    QSlider* cameraY_ = nullptr;
    QPushButton* play_ = nullptr;
    QTimer timer_;

    void open();
    void moveCamera();
};

}
