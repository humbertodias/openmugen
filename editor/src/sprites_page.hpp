// SPDX-License-Identifier: MIT

#pragma once

#include <QImage>
#include <QString>
#include <QWidget>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include <mugen/formats/formats.hpp>

class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QUndoStack;

namespace om::editor {

// An image as a sprite an SFF of that version holds, its axis at the middle of its bottom edge; nothing, with the
// reason in error, when it can't be one. Transparent pixels (alpha below 128) become index 0. A paletted image keeps
// its indices: it is shared (recolored by the character's palettes) when its colors are the shared palette's, and
// otherwise brings its own palette. Other images are shared when every color is in the shared palette, bring a
// palette of their own with 255 colors at most, and keep their colors in an SFF v2 beyond that (SFF v1 can't).
std::optional<Sprite> spriteFromImage(const QImage& image, const std::shared_ptr<Palette>& shared, int version,
                                      QString& error);
// The palette the shared sprites have, as the SFF brings it: null when none is shared.
std::shared_ptr<Palette> sharedPalette(const SpriteFile& sprites);

// The Sprites tab: the character's SFF, a sprite per row in the file's order, and the one chosen drawn with its axis.
// Sprites are added or replaced from images, saved as PNG and removed; their group, number and axis are edited in
// the table. Edits go on the window's undo stack; Save writes the SFF in the version it had.
class SpritesPage : public QWidget {
    Q_OBJECT

public:
    // sprites: the SFF as edited and saved. shown: the same sprites in the palette the window shows, which the window
    // makes again from sprites on spritesChanged.
    SpritesPage(SpriteFile* sprites, const SpriteFile* shown, QUndoStack* undo, QWidget* parent = nullptr);

    void open();    // after a character was opened
    void redraw();  // after the palette shown changed
    // What shows a sprite, named for the user ("action 200", "layer Sky"), for the window to give.
    void setUsage(std::function<QStringList(int group, int number)> usage) { usage_ = std::move(usage); }

    // Adds the image as sprite group,number at the end, or replaces that sprite in place, keeping its axis; false,
    // with the reason in error, when it can't be a sprite.
    bool importImage(const QImage& image, int group, int number, QString& error);
    void removeSprite();  // the one chosen
    void select(int group, int number);
    QImage image(int group, int number) const;  // in the palette shown; null when there is none
    bool changed() const { return state_ != saved_; }
    void setSaved() { saved_ = state_; }

    enum Column { Group, Number, Width, Height, AxisX, AxisY, Colors };

signals:
    void message(const QString& text);
    void edited();          // an edit was applied, undone or redone: the window shows this tab
    void spritesChanged();  // the window makes shown again

private:
    SpriteFile* sprites_;
    const SpriteFile* shown_;
    QUndoStack* undo_;
    std::function<QStringList(int, int)> usage_;
    bool filling_ = false;
    // Which edit the SFF is at: each edit has a number of its own, so that an edit undone and another made don't look
    // like the state saved.
    int state_ = 0;
    int saved_ = 0;
    int next_ = 0;

    QTableWidget* table_ = nullptr;
    QLabel* picture_ = nullptr;
    QLabel* info_ = nullptr;
    QSpinBox* newGroup_ = nullptr;
    QSpinBox* newNumber_ = nullptr;
    QPushButton* replace_ = nullptr;
    QPushButton* export_ = nullptr;
    QPushButton* remove_ = nullptr;

    void fill(std::optional<std::pair<int, int>> select);
    void showChosen();
    const Sprite* chosen() const;
    // Puts on the undo stack: at position, before (if any) taken out and after (if any) put in.
    void change(const QString& label, size_t position, std::optional<Sprite> before, std::optional<Sprite> after);
    void editCell(int row, int column);
    void chooseImage(bool replace);
    void exportImage();
};

}
