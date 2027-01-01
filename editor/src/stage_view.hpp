// SPDX-License-Identifier: MIT

#pragma once

#include <QImage>
#include <QMap>
#include <QPair>
#include <QPointF>
#include <QSet>
#include <QWidget>
#include <memory>
#include <optional>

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
    // As the game zooms: 1 or less shows more of the stage, more than 1 less, around the same ground line.
    void setZoom(double zoom);
    double zoom() const { return zoom_; }
    // A character standing at both start positions, facing each other, with the shadow and reflection the stage gives
    // them, as the game draws them: its sprites and the animation it stands in. Null sprites: none.
    void setFighter(std::shared_ptr<const SpriteFile> sprites, const Animation& standing);
    void setFightersShown(bool shown);
    bool hasFighter() const { return fighterSprites_ != nullptr; }
    QImage render();

signals:
    void dragged(int dx, int dy);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    std::unique_ptr<Stage> stage_;
    QMap<QPair<const Sprite*, bool>, QImage> images_;
    QSet<int> hidden_;
    int cameraX_ = 0;
    int cameraY_ = 0;
    int tick_ = 0;
    bool guides_ = true;
    double zoom_ = 1;
    std::shared_ptr<const SpriteFile> fighterSprites_;
    Animation standing_;
    bool fightersShown_ = true;
    QMap<const Sprite*, QImage> fighterImages_;
    void drawFighters(QImage& canvas, double lift);
    std::optional<QPointF> pressed_;

    double shownScale() const;

    QImage image(const Sprite& sprite, bool masked);
    void drawLayer(QImage& canvas, const Layer& layer, double lift);
};

}
