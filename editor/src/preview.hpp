// SPDX-License-Identifier: MIT

#pragma once

#include <QImage>
#include <QPointF>
#include <QRectF>
#include <QWidget>
#include <cstddef>
#include <optional>
#include <vector>

#include <mugen/formats/formats.hpp>

namespace om::editor {

// A collision box shown in the preview, with the line it is written on.
struct PreviewBox {
    Box box;
    bool attack = false;
    bool isDefault = false;  // from a ClsnNDefault: block, shared with other elements
    size_t line = 0;
};

// Puts the pixels a sprite covers in layer onto target as the game does (Video::plot): with the frame's alpha,
// added, subtracted or mixed. Both are QImage::Format_ARGB32_Premultiplied; target is opaque.
void blendLayer(QImage& target, const QImage& layer, const Frame& frame);

// Draws one frame of an action: its sprite placed by its axis and offset, flipped, scaled and turned as the game
// does, and its collision boxes, around the character's position (the cross on the ground line). Clicking a box
// selects it; dragging it moves it, and dragging its corner resizes it. Dragging the sprite elsewhere moves its
// offset; the wheel zooms.
class Preview : public QWidget {
    Q_OBJECT

public:
    explicit Preview(QWidget* parent = nullptr);

    // A null image: no sprite.
    void setFrame(const QImage& sprite, QPoint axis, const Frame& frame, const std::vector<PreviewBox>& boxes);
    void clear();
    void setShowBoxes(bool show);
    void setSelectedBox(std::optional<size_t> line);

signals:
    // The sprite was dragged by (dx, dy) character pixels.
    void offsetDragged(int dx, int dy);
    // A box was clicked (line), or the click missed every box (-1).
    void boxSelected(qsizetype line);
    // A box was moved or resized to box, in the file's coordinates.
    void boxChanged(qsizetype line, const om::Box& box);

protected:
    void paintEvent(QPaintEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    enum class Drag { None, Sprite, Move, Corner };

    QImage sprite_;
    QPoint axis_;
    Frame frame_;
    std::vector<PreviewBox> boxes_;
    bool hasFrame_ = false;
    bool showBoxes_ = true;
    std::optional<size_t> selected_;
    double zoom_ = 2;

    Drag drag_ = Drag::None;
    QPointF dragStart_;     // in character pixels
    QPoint moved_;          // character pixels moved so far
    int box_ = -1;          // in boxes_, while dragging one
    int corner_ = 0;        // 0 top left, 1 top right, 2 bottom left, 3 bottom right
    QRectF dragged_;        // the box being dragged, as shown

    QPointF origin() const;
    QPointF toCharacter(QPointF widget) const;
    QRectF shown(const Box& box) const;  // mirrored by the element's H flip, as the match places it
    QRectF draggedRect() const;
};

}
