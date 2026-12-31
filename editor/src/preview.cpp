// SPDX-License-Identifier: MIT

#include "preview.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

namespace om::editor {

Preview::Preview(QWidget* parent) : QWidget(parent) {
    setMinimumSize(320, 240);
    setAutoFillBackground(false);
}

void Preview::setFrame(const QImage& sprite, QPoint axis, const Frame& frame) {
    sprite_ = sprite;
    axis_ = axis;
    frame_ = frame;
    hasFrame_ = true;
    update();
}

void Preview::clear() {
    hasFrame_ = false;
    update();
}

void Preview::setShowBoxes(bool show) {
    showBoxes_ = show;
    update();
}

QPointF Preview::origin() const { return {width() / 2.0, height() * 0.75}; }

void Preview::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.fillRect(rect(), QColor(40, 42, 48));
    QPointF o = origin();
    p.setPen(QColor(90, 94, 104));
    p.drawLine(QPointF(0, o.y()), QPointF(width(), o.y()));
    p.drawLine(QPointF(o.x(), 0), QPointF(o.x(), height()));
    if (!hasFrame_) return;

    p.translate(o);
    p.scale(zoom_, zoom_);
    if (!sprite_.isNull()) {
        p.save();
        // As Video::draw: the axis lands on the position plus the offset, flips mirror around it, and a positive
        // angle turns counterclockwise on screen.
        p.translate(frame_.x + drag_.x(), frame_.y + drag_.y());
        p.rotate(-frame_.angle);
        p.scale(frame_.scaleX * (frame_.flipH ? -1 : 1), frame_.scaleY * (frame_.flipV ? -1 : 1));
        if (frame_.additive) p.setCompositionMode(QPainter::CompositionMode_Plus);
        p.setOpacity(std::clamp(frame_.alpha, 0, 255) / 255.0);
        p.drawImage(QPointF(-axis_.x(), -axis_.y()), sprite_);
        p.restore();
    }
    if (showBoxes_) {
        // As the match places them: around the position, not the offset, mirrored by the element's H flip.
        auto boxes = [&](const std::vector<Box>& list, QColor color) {
            QColor fill = color;
            fill.setAlpha(60);
            QPen pen(color);
            pen.setCosmetic(true);
            p.setPen(pen);
            p.setBrush(fill);
            double flip = frame_.flipH ? -1 : 1;
            for (const Box& b : list) {
                double a = b.x1 * flip;
                double c = b.x2 * flip;
                p.drawRect(QRectF(QPointF(std::min(a, c), b.y1), QPointF(std::max(a, c), b.y2)));
            }
        };
        boxes(frame_.body, QColor(70, 140, 255));
        boxes(frame_.attack, QColor(255, 70, 70));
    }
}

void Preview::wheelEvent(QWheelEvent* event) {
    zoom_ = std::clamp(zoom_ * (event->angleDelta().y() > 0 ? 1.25 : 0.8), 0.5, 12.0);
    update();
}

void Preview::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || !hasFrame_) return;
    dragging_ = true;
    dragStart_ = event->position();
    drag_ = {};
}

void Preview::mouseMoveEvent(QMouseEvent* event) {
    if (!dragging_) return;
    QPointF moved = (event->position() - dragStart_) / zoom_;
    drag_ = QPoint(static_cast<int>(std::lround(moved.x())), static_cast<int>(std::lround(moved.y())));
    update();
}

void Preview::mouseReleaseEvent(QMouseEvent* event) {
    if (!dragging_ || event->button() != Qt::LeftButton) return;
    dragging_ = false;
    QPoint moved = drag_;
    drag_ = {};
    if (moved != QPoint()) emit offsetDragged(moved.x(), moved.y());
    update();
}

}
