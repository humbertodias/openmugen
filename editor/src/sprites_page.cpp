// SPDX-License-Identifier: MIT

#include "sprites_page.hpp"

#include <QBuffer>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPainter>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QSplitter>
#include <QTableWidget>
#include <QUndoStack>
#include <QVBoxLayout>
#include <algorithm>
#include <map>

#include "call_edit.hpp"

namespace om::editor {

namespace {

uint32_t rgbOf(uint32_t color) { return color & 0xFFFFFF; }

// The SFF's fields: group and number are 16 bits without sign, the axis 16 bits with one.
bool fits(int column, int value) {
    if (column == SpritesPage::Group || column == SpritesPage::Number) return value >= 0 && value <= 65535;
    return value >= -32768 && value <= 32767;
}

}

std::optional<Sprite> spriteFromImage(const QImage& source, const std::shared_ptr<Palette>& shared, int version,
                                      QString& error) {
    if (source.isNull() || source.width() <= 0 || source.height() <= 0) {
        error = QObject::tr("The file isn't an image the editor can read.");
        return std::nullopt;
    }
    if (source.width() > 65535 || source.height() > 65535) {
        error = QObject::tr("The image is larger than an SFF holds (65535 pixels a side).");
        return std::nullopt;
    }
    Sprite sprite;
    sprite.width = source.width();
    sprite.height = source.height();
    sprite.axisX = sprite.width / 2;
    sprite.axisY = sprite.height;
    sprite.pixels.assign(static_cast<size_t>(sprite.width) * sprite.height, 0);
    auto ownPalette = [] {
        auto palette = std::make_shared<Palette>();
        palette->fill(0);  // index 0, and those unused: transparent
        return palette;
    };

    if (source.format() == QImage::Format_Indexed8) {
        // The indices as they are, so that a sprite saved as PNG comes back the same.
        const QList<QRgb> table = source.colorTable();
        bool same = shared != nullptr;
        for (int y = 0; y < sprite.height; ++y) {
            const uchar* row = source.constScanLine(y);
            for (int x = 0; x < sprite.width; ++x) {
                uint8_t index = row[x];
                if (index >= table.size() || qAlpha(table[index]) < 128) index = 0;
                sprite.pixels[static_cast<size_t>(y) * sprite.width + x] = index;
                if (index && same && rgbOf(table[index]) != rgbOf((*shared)[index])) same = false;
            }
        }
        if (same) {
            sprite.shared = true;
            sprite.palette = shared;
        } else {
            sprite.palette = ownPalette();
            for (int i = 1; i < std::min<int>(256, static_cast<int>(table.size())); ++i)
                (*sprite.palette)[i] = 0xFF000000u | rgbOf(table[i]);
        }
        return sprite;
    }

    QImage image = source.convertToFormat(QImage::Format_ARGB32);
    std::map<uint32_t, uint8_t> inShared;  // a color's first index in the shared palette, past index 0
    if (shared)
        for (int i = 255; i >= 1; --i) inShared[rgbOf((*shared)[i])] = static_cast<uint8_t>(i);
    bool allShared = shared != nullptr;
    std::map<uint32_t, int> own;  // each color's index in a palette of the sprite's own, in the order first seen
    for (int y = 0; y < sprite.height; ++y) {
        const auto* row = reinterpret_cast<const uint32_t*>(image.constScanLine(y));
        for (int x = 0; x < sprite.width; ++x) {
            if (qAlpha(row[x]) < 128) continue;
            uint32_t color = rgbOf(row[x]);
            if (allShared && !inShared.contains(color)) allShared = false;
            if (own.size() <= 255 && !own.contains(color)) own.emplace(color, static_cast<int>(own.size()) + 1);
        }
    }
    if (allShared || own.size() <= 255) {
        if (allShared) {
            sprite.shared = true;
            sprite.palette = shared;
        } else {
            sprite.palette = ownPalette();
            for (const auto& [color, index] : own) (*sprite.palette)[index] = 0xFF000000u | color;
        }
        for (int y = 0; y < sprite.height; ++y) {
            const auto* row = reinterpret_cast<const uint32_t*>(image.constScanLine(y));
            for (int x = 0; x < sprite.width; ++x) {
                if (qAlpha(row[x]) < 128) continue;
                uint32_t color = rgbOf(row[x]);
                sprite.pixels[static_cast<size_t>(y) * sprite.width + x] =
                    allShared ? inShared[color] : static_cast<uint8_t>(own[color]);
            }
        }
        return sprite;
    }
    if (version != 2) {
        error = QObject::tr("The image has more than 255 colors: an SFF v1 holds sprites of 255 colors at most.");
        return std::nullopt;
    }
    sprite.pixels.clear();
    sprite.rgba.resize(static_cast<size_t>(sprite.width) * sprite.height);
    for (int y = 0; y < sprite.height; ++y)
        std::copy_n(reinterpret_cast<const uint32_t*>(image.constScanLine(y)), sprite.width,
                    sprite.rgba.begin() + static_cast<std::ptrdiff_t>(y) * sprite.width);
    return sprite;
}

std::shared_ptr<Palette> sharedPalette(const SpriteFile& sprites) {
    for (const Sprite& sprite : sprites.sprites())
        if (sprite.shared && sprite.palette) return sprite.palette;
    return nullptr;
}

SpritesPage::SpritesPage(SpriteFile* sprites, const SpriteFile* shown, QUndoStack* undo, QWidget* parent)
    : QWidget(parent), sprites_(sprites), shown_(shown), undo_(undo) {
    table_ = new QTableWidget(0, 7);
    table_->setObjectName("sprites");
    table_->setHorizontalHeaderLabels(
        {tr("Group"), tr("Number"), tr("Width"), tr("Height"), tr("Axis X"), tr("Axis Y"), tr("Colors")});
    table_->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    table_->horizontalHeader()->setStretchLastSection(true);
    table_->verticalHeader()->hide();
    table_->setMinimumWidth(460);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    connect(table_, &QTableWidget::cellChanged, this, &SpritesPage::editCell);
    connect(table_, &QTableWidget::currentCellChanged, this, [this] { showChosen(); });

    picture_ = new QLabel;
    picture_->setObjectName("spritePicture");
    picture_->setAlignment(Qt::AlignCenter);
    auto* scroll = new QScrollArea;
    scroll->setWidget(picture_);
    scroll->setWidgetResizable(true);
    info_ = new QLabel;
    info_->setObjectName("spriteInfo");
    info_->setWordWrap(true);

    newGroup_ = new QSpinBox;
    newGroup_->setRange(0, 65535);
    newNumber_ = new QSpinBox;
    newNumber_->setRange(0, 65535);
    auto* add = new QPushButton(tr("Add from image…"));
    connect(add, &QPushButton::clicked, this, [this] { chooseImage(false); });
    replace_ = new QPushButton(tr("Replace from image…"));
    connect(replace_, &QPushButton::clicked, this, [this] { chooseImage(true); });
    export_ = new QPushButton(tr("Save as PNG…"));
    connect(export_, &QPushButton::clicked, this, &SpritesPage::exportImage);
    remove_ = new QPushButton(tr("Remove"));
    connect(remove_, &QPushButton::clicked, this, &SpritesPage::removeSprite);

    auto* adding = new QHBoxLayout;
    adding->addWidget(new QLabel(tr("Group")));
    adding->addWidget(newGroup_);
    adding->addWidget(new QLabel(tr("Number")));
    adding->addWidget(newNumber_);
    adding->addWidget(add);
    adding->addStretch();
    auto* chosen = new QHBoxLayout;
    chosen->addWidget(replace_);
    chosen->addWidget(export_);
    chosen->addWidget(remove_);
    chosen->addStretch();

    auto* right = new QWidget;
    auto* rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->addWidget(scroll, 1);
    rightLayout->addWidget(info_);
    rightLayout->addLayout(chosen);
    auto* split = new QSplitter;
    split->addWidget(table_);
    split->addWidget(right);
    split->setStretchFactor(1, 1);
    split->setSizes({520, 600});
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(split, 1);
    layout->addLayout(adding);
    layout->addWidget(
        new QLabel(tr("Images become sprites in the character's palette when their colors are in it "
                      "(shared, recolored by its palettes), and bring their own otherwise.")));
}

void SpritesPage::open() {
    state_ = saved_ = next_ = 0;
    fill(std::nullopt);
    if (table_->rowCount() > 0) table_->setCurrentCell(0, Group);
}

void SpritesPage::redraw() { showChosen(); }

void SpritesPage::fill(std::optional<std::pair<int, int>> select) {
    filling_ = true;
    const auto& sprites = sprites_->sprites();
    table_->setRowCount(static_cast<int>(sprites.size()));
    int chosenRow = -1;
    for (int row = 0; row < static_cast<int>(sprites.size()); ++row) {
        const Sprite& sprite = sprites[row];
        auto put = [&](int column, const QString& text, bool editable) {
            auto* item = new QTableWidgetItem(text);
            if (!editable) item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            table_->setItem(row, column, item);
        };
        put(Group, QString::number(sprite.group), true);
        put(Number, QString::number(sprite.number), true);
        put(Width, QString::number(sprite.width), false);
        put(Height, QString::number(sprite.height), false);
        put(AxisX, QString::number(sprite.axisX), true);
        put(AxisY, QString::number(sprite.axisY), true);
        put(Colors, sprite.truecolor() ? tr("Its own (PNG)") : sprite.shared ? tr("Shared") : tr("Own palette"), false);
        if (select && select->first == sprite.group && select->second == sprite.number) chosenRow = row;
    }
    filling_ = false;
    if (chosenRow >= 0) {
        table_->setCurrentCell(chosenRow, Group);
        table_->scrollToItem(table_->item(chosenRow, Group));
    }
    showChosen();
}

const Sprite* SpritesPage::chosen() const {
    int row = table_->currentRow();
    const auto& sprites = sprites_->sprites();
    return row >= 0 && row < static_cast<int>(sprites.size()) ? &sprites[row] : nullptr;
}

QImage SpritesPage::image(int group, int number) const {
    const Sprite* sprite = shown_->find(group, number);
    if (!sprite || sprite->width <= 0 || sprite->height <= 0) return {};
    std::vector<uint32_t> colors = spriteColors(*sprite);
    if (colors.empty()) return {};
    return QImage(reinterpret_cast<const uchar*>(colors.data()), sprite->width, sprite->height, sprite->width * 4,
                  QImage::Format_ARGB32)
        .copy();
}

void SpritesPage::showChosen() {
    const Sprite* sprite = chosen();
    replace_->setEnabled(sprite);
    export_->setEnabled(sprite);
    remove_->setEnabled(sprite);
    if (!sprite) {
        picture_->clear();
        info_->setText(sprites_->size() ? tr("No sprite chosen.") : tr("The SFF has no sprites."));
        return;
    }
    QImage made = image(sprite->group, sprite->number);
    if (made.isNull()) {
        picture_->setText(tr("This sprite can't be drawn."));
    } else {
        // Larger, in whole pixels, with the axis: where the sprite's position is.
        int scale = std::clamp(320 / std::max(made.width(), made.height()), 1, 4);
        int margin = 8;
        QImage canvas(made.width() * scale + 2 * margin, made.height() * scale + 2 * margin,
                      QImage::Format_ARGB32_Premultiplied);
        canvas.fill(QColor(48, 48, 56));
        QPainter paint(&canvas);
        paint.drawImage(QRect(margin, margin, made.width() * scale, made.height() * scale), made);
        paint.setPen(QColor(255, 80, 80));
        int ax = margin + sprite->axisX * scale;
        int ay = margin + sprite->axisY * scale;
        paint.drawLine(ax - 6, ay, ax + 6, ay);
        paint.drawLine(ax, ay - 6, ax, ay + 6);
        paint.end();
        picture_->setPixmap(QPixmap::fromImage(canvas));
    }
    QString text =
        tr("Sprite %1,%2: %3×%4.").arg(sprite->group).arg(sprite->number).arg(sprite->width).arg(sprite->height);
    if (usage_) {
        std::vector<int> actions = usage_(sprite->group, sprite->number);
        QStringList names;
        for (int action : actions) names << QString::number(action);
        text += " " + (actions.empty() ? tr("No action shows it.") : tr("Shown by actions %1.").arg(names.join(", ")));
    }
    info_->setText(text);
}

void SpritesPage::select(int group, int number) { fill(std::make_pair(group, number)); }

void SpritesPage::change(const QString& label, size_t position, std::optional<Sprite> before,
                         std::optional<Sprite> after) {
    int id = ++next_;
    int previous = state_;
    auto apply = [this, position](const std::optional<Sprite>& out, const std::optional<Sprite>& in, int state) {
        if (out) sprites_->remove(out->group, out->number);
        if (in) sprites_->insert(position, *in);
        state_ = state;
        emit spritesChanged();
        // The sprite put in, otherwise the one now where it was.
        std::optional<std::pair<int, int>> select;
        if (in) select = std::make_pair(in->group, in->number);
        else if (position < sprites_->size())
            select = std::make_pair(sprites_->sprites()[position].group, sprites_->sprites()[position].number);
        else if (sprites_->size())
            select = std::make_pair(sprites_->sprites().back().group, sprites_->sprites().back().number);
        fill(select);
        emit edited();
    };
    undo_->push(new CallEdit(label, [=] { apply(before, after, id); }, [=] { apply(after, before, previous); }));
}

bool SpritesPage::importImage(const QImage& image, int group, int number, QString& error) {
    std::optional<Sprite> sprite = spriteFromImage(image, sharedPalette(*sprites_), sprites_->version(), error);
    if (!sprite) return false;
    sprite->group = group;
    sprite->number = number;
    const Sprite* old = sprites_->find(group, number);
    if (old) {
        sprite->axisX = old->axisX;
        sprite->axisY = old->axisY;
        size_t position = static_cast<size_t>(old - sprites_->sprites().data());
        change(tr("Replace sprite %1,%2").arg(group).arg(number), position, *old, std::move(sprite));
    } else {
        change(tr("Add sprite %1,%2").arg(group).arg(number), sprites_->size(), std::nullopt, std::move(sprite));
        newNumber_->setValue(std::min(65535, number + 1));
    }
    return true;
}

void SpritesPage::removeSprite() {
    const Sprite* sprite = chosen();
    if (!sprite) return;
    std::vector<int> actions = usage_ ? usage_(sprite->group, sprite->number) : std::vector<int>();
    if (!actions.empty())
        emit message(tr("Sprite %1,%2 is still shown by %n action(s).", nullptr, static_cast<int>(actions.size()))
                         .arg(sprite->group)
                         .arg(sprite->number));
    size_t position = static_cast<size_t>(sprite - sprites_->sprites().data());
    change(tr("Remove sprite %1,%2").arg(sprite->group).arg(sprite->number), position, *sprite, std::nullopt);
}

void SpritesPage::editCell(int row, int column) {
    if (filling_) return;
    const auto& sprites = sprites_->sprites();
    if (row < 0 || row >= static_cast<int>(sprites.size())) return;
    const Sprite& sprite = sprites[row];
    auto restore = [&] { fill(std::make_pair(sprite.group, sprite.number)); };
    bool ok = false;
    int value = table_->item(row, column)->text().trimmed().toInt(&ok);
    if (!ok || !fits(column, value)) {
        emit message(tr("Not a number the SFF holds there."));
        return restore();
    }
    Sprite changed = sprite;
    if (column == Group) changed.group = value;
    else if (column == Number) changed.number = value;
    else if (column == AxisX) changed.axisX = value;
    else if (column == AxisY) changed.axisY = value;
    else return;
    if (changed.group == sprite.group && changed.number == sprite.number && changed.axisX == sprite.axisX &&
        changed.axisY == sprite.axisY)
        return restore();
    if ((changed.group != sprite.group || changed.number != sprite.number) &&
        sprites_->find(changed.group, changed.number)) {
        emit message(tr("There is a sprite %1,%2 already.").arg(changed.group).arg(changed.number));
        return restore();
    }
    QString label = column == AxisX || column == AxisY
                        ? tr("Move the axis of sprite %1,%2").arg(sprite.group).arg(sprite.number)
                        : tr("Renumber sprite %1,%2").arg(sprite.group).arg(sprite.number);
    change(label, static_cast<size_t>(row), sprite, std::move(changed));
}

void SpritesPage::chooseImage(bool replace) {
    int group = newGroup_->value();
    int number = newNumber_->value();
    if (replace) {
        const Sprite* sprite = chosen();
        if (!sprite) return;
        group = sprite->group;
        number = sprite->number;
    }
    // Reads the file's bytes, on every system alike: in the browser, the file comes from the user's computer.
    QFileDialog::getOpenFileContent(tr("Images (*.png *.bmp *.gif)"),
                                    [this, group, number](const QString& name, const QByteArray& content) {
                                        if (name.isEmpty()) return;
                                        QString error;
                                        if (!importImage(QImage::fromData(content), group, number, error))
                                            emit message(tr("%1: %2").arg(name, error));
                                    });
}

void SpritesPage::exportImage() {
    const Sprite* sprite = chosen();
    if (!sprite) return;
    // A palette sprite as a paletted PNG in the SFF's own colors, so that adding it back gives the same sprite.
    QImage out;
    if (sprite->truecolor() || !sprite->palette) {
        out = image(sprite->group, sprite->number);
    } else {
        out = QImage(sprite->width, sprite->height, QImage::Format_Indexed8);
        QList<QRgb> table;
        for (int i = 0; i < 256; ++i) table << (i ? (*sprite->palette)[i] | 0xFF000000u : 0u);
        out.setColorTable(table);
        for (int y = 0; y < sprite->height; ++y)
            std::copy_n(sprite->pixels.begin() + static_cast<std::ptrdiff_t>(y) * sprite->width, sprite->width,
                        out.scanLine(y));
    }
    if (out.isNull()) return;
    QByteArray bytes;
    QBuffer buffer(&bytes);
    buffer.open(QIODevice::WriteOnly);
    out.save(&buffer, "PNG");
    QFileDialog::saveFileContent(bytes, QString("%1-%2.png").arg(sprite->group).arg(sprite->number));
}

}
