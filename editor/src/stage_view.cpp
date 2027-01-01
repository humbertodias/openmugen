// SPDX-License-Identifier: MIT

#include "stage_view.hpp"

#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>

#include "preview.hpp"

namespace om::editor {

namespace {

constexpr int screenHeight = 240;

void parallax(QImage& target, const QImage& sprite, QPoint axis, const Layer& layer, double x, double y, double cameraX,
              double cameraY, int tick, QRect clip) {
    const double scale = layer.scale;
    const double tall = std::max(0.01, (layer.yScaleStart + layer.yScaleDelta * cameraY) / 100.0) * scale;
    const int rows = std::max(1, static_cast<int>(std::lround(sprite.height() * tall)));
    const int top = static_cast<int>(std::floor(y - axis.y() * tall));
    const bool byWidth = layer.widthTop > 0 && layer.widthBottom > 0;
    for (int row = 0; row < rows; ++row) {
        const int py = top + row;
        if (py < clip.top() || py > clip.bottom()) continue;
        const int sy = std::min(sprite.height() - 1, static_cast<int>(row / tall));
        const double part = rows > 1 ? row / static_cast<double>(rows - 1) : 0;
        const double factor = byWidth ? (layer.widthTop + (layer.widthBottom - layer.widthTop) * part) / sprite.width()
                                      : layer.scaleTop + (layer.scaleBottom - layer.scaleTop) * part;
        const double stretch = byWidth ? factor : scale;
        const double motion = byWidth ? factor / scale : factor;
        const double scroll = layer.velocityX * tick * (byWidth ? motion : 1.0) - cameraX * layer.deltaX * motion;
        const double start = x + scroll - axis.x() * stretch;
        const double period = (sprite.width() + layer.spacingX / scale) * stretch;
        const auto* in = reinterpret_cast<const QRgb*>(sprite.constScanLine(sy));
        auto* out = reinterpret_cast<QRgb*>(target.scanLine(py));
        for (int px = clip.left(); px <= clip.right(); ++px) {
            double offset = px + 0.5 - start;
            if (layer.tileX) {
                offset = std::fmod(offset, period);
                if (offset < 0) offset += period;
            }
            const int sx = static_cast<int>(std::floor(offset / stretch));
            if (sx >= 0 && sx < sprite.width()) out[px] = in[sx];
        }
    }
}

}

StageView::StageView(QWidget* parent) : QWidget(parent) { setMinimumSize(640, 480); }

void StageView::setStage(std::unique_ptr<Stage> stage) {
    images_.clear();
    hidden_.clear();
    stage_ = std::move(stage);
    cameraX_ = cameraY_ = tick_ = 0;
    update();
}

void StageView::setCamera(int x, int y) {
    cameraX_ = x;
    cameraY_ = y;
    update();
}

void StageView::setTick(int tick) {
    tick_ = tick;
    update();
}

void StageView::setLayerShown(int layer, bool shown) {
    if (shown) hidden_.remove(layer);
    else hidden_.insert(layer);
    update();
}

void StageView::setZoom(double zoom) {
    zoom_ = zoom > 0 ? zoom : 1;
    update();
}

void StageView::setFighter(std::shared_ptr<const SpriteFile> sprites, const Animation& standing) {
    fighterSprites_ = std::move(sprites);
    standing_ = standing;
    fighterImages_.clear();
    update();
}

void StageView::setFightersShown(bool shown) {
    fightersShown_ = shown;
    update();
}

// As the game's drawCast: each at its start position, facing the other; their reflections and shadows first, then
// them. A shadow is the sprite upside down and black, squashed to the stage's shadow scale; a reflection upside down.
void StageView::drawFighters(QImage& canvas, double lift) {
    if (!fighterSprites_ || !fightersShown_ || standing_.frames.empty()) return;
    const Frame frame = standing_.sample(tick_);
    const Sprite* sprite = fighterSprites_->find(frame.group, frame.number);
    if (!sprite) return;
    QImage source = fighterImages_.value(sprite);
    if (source.isNull()) {
        std::vector<uint32_t> colors = spriteColors(*sprite);
        if (colors.empty()) return;
        source = QImage(reinterpret_cast<const uchar*>(colors.data()), sprite->width, sprite->height, sprite->width * 4,
                        QImage::Format_ARGB32)
                     .convertToFormat(QImage::Format_ARGB32_Premultiplied);
        fighterImages_.insert(sprite, source);
    }
    QImage black = source;
    {
        QPainter tint(&black);
        tint.setCompositionMode(QPainter::CompositionMode_SourceIn);
        tint.fillRect(black.rect(), Qt::black);
    }
    const double originX = canvas.width() / 2.0 - cameraX_;
    const double originY = stage_->ground - cameraY_ + lift;
    QPainter painter(&canvas);
    // cast: a shadow or reflection, upside down at scale (drawCast); otherwise the fighter (drawFighter). Alpha is
    // the game's, 255 opaque.
    auto draw = [&](const QImage& image, double x, int facing, bool cast, double scale, int alpha) {
        if (scale == 0 || alpha <= 0) return;
        const bool flipH = (facing < 0) != frame.flipH;
        const bool flipV = cast ? (scale > 0) != frame.flipV : frame.flipV;
        const double y = cast ? originY - frame.y * scale : originY + frame.y;
        painter.save();
        painter.setOpacity(std::min(255, alpha) / 255.0);
        painter.translate(originX + x + frame.x * facing, y);
        painter.scale(flipH ? -1 : 1, (flipV ? -1 : 1) * std::fabs(scale));
        painter.drawImage(QPointF(-sprite->axisX, -sprite->axisY), image);
        painter.restore();
    };
    const std::pair<double, int> fighters[] = {{stage_->bounds.startLeft, 1}, {stage_->bounds.startRight, -1}};
    for (const auto& [x, facing] : fighters) {
        draw(source, x, facing, true, 1.0, stage_->reflection * 255 / 256);
        draw(black, x, facing, true, stage_->shadowScale, stage_->shadowAlpha);
    }
    for (const auto& [x, facing] : fighters) draw(source, x, facing, false, 1.0, 255);
}

void StageView::setGuides(bool shown) {
    guides_ = shown;
    update();
}

QImage StageView::image(const Sprite& sprite, bool masked) {
    const auto key = qMakePair(&sprite, masked);
    if (auto found = images_.find(key); found != images_.end()) return *found;
    QImage made;
    std::vector<uint32_t> colors = spriteColors(sprite);
    if (!colors.empty() && sprite.width > 0 && sprite.height > 0) {
        if (!masked)
            for (uint32_t& color : colors) color |= 0xFF000000u;
        made = QImage(reinterpret_cast<const uchar*>(colors.data()), sprite.width, sprite.height, sprite.width * 4,
                      QImage::Format_ARGB32)
                   .convertToFormat(QImage::Format_ARGB32_Premultiplied);
    }
    images_.insert(key, made);
    return made;
}

void StageView::drawLayer(QImage& canvas, const Layer& layer, double lift) {
    const Sprite* sprite = nullptr;
    double offsetX = 0;
    double offsetY = 0;
    if (layer.anim >= 0) {
        auto found = stage_->animations.find(layer.anim);
        if (found == stage_->animations.end()) return;
        const Frame frame = found->second.sample(tick_);
        sprite = stage_->sprites.find(frame.group, frame.number);
        offsetX = frame.x * layer.scale;
        offsetY = frame.y * layer.scale;
    } else {
        sprite = stage_->sprites.find(layer.group, layer.number);
    }
    if (!sprite) return;
    const QImage source = image(*sprite, layer.masked || layer.blend != 0);
    if (source.isNull()) return;

    double x = canvas.width() / 2.0 + layer.startX + offsetX;
    const double y = layer.startY - cameraY_ * layer.deltaY + layer.velocityY * tick_ + offsetY + lift;
    QRect clip = canvas.rect();
    if (layer.windowed) {
        const int widen = canvas.width() / 2 - stage_->screenWidth / 2;
        clip &= QRect(static_cast<int>(layer.window[0]) + widen, static_cast<int>(layer.window[1] + lift),
                      static_cast<int>(layer.window[2] - layer.window[0] + 1),
                      static_cast<int>(layer.window[3] - layer.window[1] + 1));
    }
    if (clip.isEmpty()) return;

    QImage drawn(canvas.size(), QImage::Format_ARGB32_Premultiplied);
    drawn.fill(Qt::transparent);
    if (layer.parallax) {
        parallax(drawn, source, {sprite->axisX, sprite->axisY}, layer, x, y, cameraX_, cameraY_, tick_, clip);
    } else {
        x += layer.velocityX * tick_ - cameraX_ * layer.deltaX;
        const double scale = layer.scale;
        const double axisX = sprite->axisX * scale;
        const double axisY = sprite->axisY * scale;
        const double stepX = std::max(1.0, sprite->width * scale + layer.spacingX);
        const double stepY = std::max(1.0, sprite->height * scale + layer.spacingY);
        double firstX = x;
        double firstY = y;
        if (layer.tileX == 1) {
            firstX = std::fmod(x - axisX, stepX);
            if (firstX > 0) firstX -= stepX;
            firstX += axisX;
        }
        if (layer.tileY == 1) {
            firstY = std::fmod(y - axisY, stepY);
            if (firstY > 0) firstY -= stepY;
            firstY += axisY;
        }
        const int copiesX = layer.tileX == 0 ? 1 : layer.tileX == 1 ? 1 << 20 : layer.tileX;
        const int copiesY = layer.tileY == 0 ? 1 : layer.tileY == 1 ? 1 << 20 : layer.tileY;
        QPainter painter(&drawn);
        painter.setClipRect(clip);
        double py = firstY;
        for (int row = 0; row < copiesY && py < canvas.height() + axisY; ++row, py += stepY) {
            double px = firstX;
            for (int column = 0; column < copiesX && px < canvas.width() + axisX; ++column, px += stepX)
                painter.drawImage(QRectF(px - axisX, py - axisY, sprite->width * scale, sprite->height * scale),
                                  source);
        }
    }
    Frame look;
    look.alpha = layer.alpha;
    look.additive = layer.blend == 1;
    look.subtractive = layer.blend == 2;
    blendLayer(canvas, drawn, look);
}

QImage StageView::render() {
    if (!stage_) return {};
    // As the game draws a zoomed scene: a canvas of the screen's size over the zoom, the ground line lifted to stay at
    // the same height of the screen, then scaled to the screen.
    const int wide = 2 * static_cast<int>(std::ceil(stage_->screenWidth / 2.0 / zoom_));
    const int tall = static_cast<int>(std::ceil(screenHeight / zoom_));
    const double lift = stage_->ground / zoom_ - stage_->ground;
    QImage canvas(wide, tall, QImage::Format_ARGB32_Premultiplied);
    canvas.fill(Qt::black);
    // As the game: layerno -1, then 0, the fighters, then 1.
    auto drawn = [&](const Layer& layer, int pass) {
        return pass == 0 ? layer.under && !layer.front : pass == 1 ? !layer.under && !layer.front : layer.front;
    };
    for (int pass = 0; pass < 3; ++pass) {
        for (size_t i = 0; i < stage_->layers.size(); ++i)
            if (drawn(stage_->layers[i], pass) && !hidden_.contains(static_cast<int>(i)))
                drawLayer(canvas, stage_->layers[i], lift);
        if (pass == 1) drawFighters(canvas, lift);
    }
    if (zoom_ != 1)
        canvas = canvas.scaled(stage_->screenWidth, screenHeight, Qt::IgnoreAspectRatio, Qt::FastTransformation);
    // Drawn on the screen, not the zoomed scene, so that they stay a pixel wide: the ground line at its place in the
    // scene, brought to the screen's scale.
    if (guides_) {
        QPainter painter(&canvas);
        const double middle = canvas.width() / 2.0 - cameraX_ * zoom_;
        const double ground = std::floor((stage_->ground - cameraY_ + lift) * zoom_) + 0.5;
        painter.setPen(QColor(255, 255, 255, 140));
        painter.drawLine(QPointF(0, ground), QPointF(canvas.width(), ground));
        const std::pair<double, QColor> starts[] = {{stage_->bounds.startLeft, QColor(80, 160, 255)},
                                                    {stage_->bounds.startRight, QColor(255, 90, 90)}};
        for (const auto& [x, color] : starts) {
            const double at = middle + x * zoom_;
            painter.setPen(color);
            painter.drawLine(QPointF(at - 5, ground), QPointF(at + 5, ground));
            painter.drawLine(QPointF(at, ground - 10), QPointF(at, ground));
        }
    }
    return canvas;
}

double StageView::shownScale() const {
    if (!stage_) return 1;
    return std::min(width() / static_cast<double>(stage_->screenWidth), height() / static_cast<double>(screenHeight));
}

void StageView::mousePressEvent(QMouseEvent* event) {
    if (event->button() == Qt::LeftButton) pressed_ = event->position();
}

void StageView::mouseReleaseEvent(QMouseEvent* event) {
    if (!pressed_ || !stage_) return;
    const QPointF moved = (event->position() - *pressed_) / (shownScale() * zoom_ * stage_->unit);
    pressed_.reset();
    emit dragged(static_cast<int>(std::lround(moved.x())), static_cast<int>(std::lround(moved.y())));
}

void StageView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.fillRect(rect(), QColor(40, 40, 40));
    const QImage canvas = render();
    if (canvas.isNull()) return;
    const QSize size = canvas.size().scaled(this->size(), Qt::KeepAspectRatio);
    painter.drawImage(QRect({(width() - size.width()) / 2, (height() - size.height()) / 2}, size), canvas);
}

}
