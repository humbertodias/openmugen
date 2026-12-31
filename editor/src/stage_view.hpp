// SPDX-License-Identifier: MIT

#pragma once

#include <QImage>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QWidget>
#include <memory>

#include <mugen/game/stage.hpp>

namespace om::editor {

class StageView : public QWidget {
    Q_OBJECT

public:
    explicit StageView(QWidget* parent = nullptr);

    void setStage(std::unique_ptr<Stage> stage);
    const Stage* stage() const { return stage_.get(); }
    void setCamera(int x, int y);
    void setTick(int tick);
    int tick() const { return tick_; }
    void setLayerShown(int layer, bool shown);
    void setGuides(bool shown);
    QImage render();

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    std::unique_ptr<Stage> stage_;
    QMap<QPair<const Sprite*, bool>, QImage> images_;
    QSet<int> hidden_;
    int cameraX_ = 0;
    int cameraY_ = 0;
    int tick_ = 0;
    bool guides_ = true;

    QImage image(const Sprite& sprite, bool masked);
    void drawLayer(QImage& canvas, const Layer& layer);
};

}
