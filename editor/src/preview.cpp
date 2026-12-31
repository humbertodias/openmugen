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
    setMouseTracking(false);
}

void Preview::setFrame(const QImage& sprite, QPoint axis, const Frame& frame, const std::vector<PreviewBox>& boxes) {
    sprite_ = sprite;
    axis_ = axis;
    frame_ = frame;
    if (drag_ == Drag::None) boxes_ = boxes;
    hasFrame_ = true;
    update();
}

void Preview::clear() {
    hasFrame_ = false;
    boxes_.clear();
    update();
}

void Preview::setShowBoxes(bool show) {
    showBoxes_ = show;
    update();
}

void Preview::setSelectedBox(std::optional<size_t> line) {
    selected_ = line;
    update();
}

QPointF Preview::origin() const { return {width() / 2.0, height() * 0.75}; }

QPointF Preview::toCharacter(QPointF widget) const { return (widget - origin()) / zoom_; }

QRectF Preview::shown(const Box& b) const {
    double flip = frame_.flipH ? -1 : 1;
    double a = b.x1 * flip;
    double c = b.x2 * flip;
    return QRectF(QPointF(std::min(a, c), b.y1), QPointF(std::max(a, c), b.y2));
}

QRectF Preview::draggedRect() const {
    QRectF r = dragged_;
    if (drag_ == Drag::Move) return r.translated(moved_);
    QPointF corner = (corner_ & 1 ? QPointF(r.right(), 0) : QPointF(r.left(), 0)) +
                     (corner_ & 2 ? QPointF(0, r.bottom()) : QPointF(0, r.top())) + QPointF(moved_);
    QPointF other = QPointF(corner_ & 1 ? r.left() : r.right(), corner_ & 2 ? r.top() : r.bottom());
    return QRectF(corner, other).normalized();
}

void blendLayer(QImage& target, const QImage& layer, const Frame& frame) {
    const int alpha = std::clamp(frame.alpha, 0, 255);
    for (int y = 0; y < std::min(target.height(), layer.height()); ++y) {
        auto* out = reinterpret_cast<QRgb*>(target.scanLine(y));
        const auto* in = reinterpret_cast<const QRgb*>(layer.constScanLine(y));
        for (int x = 0; x < std::min(target.width(), layer.width()); ++x) {
            int covered = qAlpha(in[x]);
            if (covered == 0) continue;
            // A pixel the sprite covers in part (a turned edge) counts as that much less alpha.
            QRgb color = covered == 255 ? in[x] : qUnpremultiply(in[x]);
            int a = alpha * covered / 255;
            if (!frame.additive && !frame.subtractive && a >= 255) {
                out[x] = color | 0xFF000000u;
                continue;
            }
            // As Video::plot: the source weighed by alpha, then added, subtracted or mixed with what is there.
            auto channel = [&](int source, int target) {
                source = source * a / 255;
                int value = frame.additive      ? target + source
                            : frame.subtractive ? target - source
                                                : source + target * (255 - a) / 255;
                return std::clamp(value, 0, 255);
            };
            out[x] = qRgb(channel(qRed(color), qRed(out[x])), channel(qGreen(color), qGreen(out[x])),
                          channel(qBlue(color), qBlue(out[x])));
        }
    }
}

void Preview::paintEvent(QPaintEvent*) {
    // The background and the sprite are put together in an image first: the sprite is blended onto what is
    // under it as the game blends it, subtracting included, which QPainter has no mode for.
    const qreal ratio = devicePixelRatioF();
    QImage canvas(size() * ratio, QImage::Format_ARGB32_Premultiplied);
    canvas.setDevicePixelRatio(ratio);
    QPointF o = origin();
    {
        QPainter c(&canvas);
        c.fillRect(rect(), QColor(40, 42, 48));
        c.setPen(QColor(90, 94, 104));
        c.drawLine(QPointF(0, o.y()), QPointF(width(), o.y()));
        c.drawLine(QPointF(o.x(), 0), QPointF(o.x(), height()));
    }
    if (hasFrame_ && !sprite_.isNull()) {
        QImage layer(canvas.size(), QImage::Format_ARGB32_Premultiplied);
        layer.setDevicePixelRatio(ratio);
        layer.fill(Qt::transparent);
        {
            QPainter l(&layer);
            l.translate(o);
            l.scale(zoom_, zoom_);
            // As Video::draw: the axis lands on the position plus the offset, flips mirror around it, and a
            // positive angle turns counterclockwise on screen.
            QPoint offset = drag_ == Drag::Sprite ? moved_ : QPoint();
            l.translate(frame_.x + offset.x(), frame_.y + offset.y());
            l.rotate(-frame_.angle);
            l.scale(frame_.scaleX * (frame_.flipH ? -1 : 1), frame_.scaleY * (frame_.flipV ? -1 : 1));
            l.drawImage(QPointF(-axis_.x(), -axis_.y()), sprite_);
        }
        blendLayer(canvas, layer, frame_);
    }
    QPainter p(this);
    p.drawImage(QPointF(0, 0), canvas);
    if (!hasFrame_) return;

    p.translate(o);
    p.scale(zoom_, zoom_);
    if (!showBoxes_) return;
    // As the match places them: around the position, not the offset, mirrored by the element's H flip.
    for (size_t i = 0; i < boxes_.size(); ++i) {
        const PreviewBox& b = boxes_[i];
        QColor color = b.attack ? QColor(255, 70, 70) : QColor(70, 140, 255);
        QColor fill = color;
        fill.setAlpha(b.isDefault ? 35 : 60);
        bool chosen = selected_ && *selected_ == b.line;
        QPen pen(chosen ? Qt::white : color, chosen ? 2 : 1, b.isDefault ? Qt::DashLine : Qt::SolidLine);
        pen.setCosmetic(true);
        p.setPen(pen);
        p.setBrush(fill);
        p.drawRect(static_cast<int>(i) == box_ && drag_ != Drag::None ? draggedRect() : shown(b.box));
    }
}

void Preview::wheelEvent(QWheelEvent* event) {
    zoom_ = std::clamp(zoom_ * (event->angleDelta().y() > 0 ? 1.25 : 0.8), 0.5, 12.0);
    update();
}

void Preview::mousePressEvent(QMouseEvent* event) {
    if (event->button() != Qt::LeftButton || !hasFrame_) return;
    dragStart_ = toCharacter(event->position());
    moved_ = {};
    box_ = -1;
    drag_ = Drag::Sprite;
    if (showBoxes_) {
        double reach = 4 / zoom_;  // 4 screen pixels around a corner
        // The last drawn is on top: attack boxes come after body ones.
        for (int i = static_cast<int>(boxes_.size()) - 1; i >= 0 && box_ < 0; --i) {
            QRectF r = shown(boxes_[i].box);
            QPointF corners[] = {r.topLeft(), r.topRight(), r.bottomLeft(), r.bottomRight()};
            for (int c = 0; c < 4; ++c)
                if (std::abs(corners[c].x() - dragStart_.x()) <= reach &&
                    std::abs(corners[c].y() - dragStart_.y()) <= reach) {
                    box_ = i;
                    corner_ = c;
                    drag_ = Drag::Corner;
                    break;
                }
            if (box_ < 0 && r.adjusted(-reach, -reach, reach, reach).contains(dragStart_)) {
                box_ = i;
                drag_ = Drag::Move;
            }
        }
    }
    if (box_ >= 0) {
        dragged_ = shown(boxes_[box_].box);
        selected_ = boxes_[box_].line;
        emit boxSelected(static_cast<qsizetype>(boxes_[box_].line));
    } else {
        selected_.reset();
        emit boxSelected(-1);
    }
    update();
}

void Preview::mouseMoveEvent(QMouseEvent* event) {
    if (drag_ == Drag::None) return;
    QPointF moved = toCharacter(event->position()) - dragStart_;
    moved_ = QPoint(static_cast<int>(std::lround(moved.x())), static_cast<int>(std::lround(moved.y())));
    update();
}

void Preview::mouseReleaseEvent(QMouseEvent* event) {
    if (drag_ == Drag::None || event->button() != Qt::LeftButton) return;
    Drag was = drag_;
    QPoint moved = moved_;
    QRectF r = box_ >= 0 ? draggedRect() : QRectF();
    int box = box_;
    drag_ = Drag::None;
    moved_ = {};
    box_ = -1;
    if (moved != QPoint()) {
        if (was == Drag::Sprite) {
            emit offsetDragged(moved.x(), moved.y());
        } else if (box >= 0) {
            // Back to the file's coordinates: undo the H flip's mirroring.
            double flip = frame_.flipH ? -1 : 1;
            double a = r.left() * flip;
            double c = r.right() * flip;
            emit boxChanged(static_cast<qsizetype>(boxes_[box].line),
                            Box{std::min(a, c), r.top(), std::max(a, c), r.bottom()});
        }
    }
    update();
}

}
