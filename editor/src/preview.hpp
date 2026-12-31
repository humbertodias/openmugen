// SPDX-License-Identifier: MIT

#pragma once

#include <QImage>
#include <QPointF>
#include <QWidget>

#include <mugen/formats/formats.hpp>

namespace om::editor {

// Draws one frame of an action: its sprite placed by its axis and offset, flipped, scaled and turned as the game
// does, and its collision boxes, around the character's position (the cross on the ground line). Dragging the
// sprite moves its offset; the wheel zooms.
class Preview : public QWidget {
    Q_OBJECT

public:
    explicit Preview(QWidget* parent = nullptr);

    void setFrame(const QImage& sprite, QPoint axis, const Frame& frame);  // a null image: no sprite
    void clear();
    void setShowBoxes(bool show);

signals:
    // The sprite was dragged by (dx, dy) character pixels.
    void offsetDragged(int dx, int dy);

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    QImage sprite_;
    QPoint axis_;
    Frame frame_;
    bool hasFrame_ = false;
    bool showBoxes_ = true;
    double zoom_ = 2;
    bool dragging_ = false;
    QPointF dragStart_;
    QPoint drag_;  // character pixels moved so far

    QPointF origin() const;
};

}
