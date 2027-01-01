// SPDX-License-Identifier: MIT

#pragma once

#include <QList>
#include <QMainWindow>
#include <QSet>
#include <QTimer>
#include <QUndoStack>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <mugen/document/stage.hpp>
#include <mugen/formats/formats.hpp>

class QImage;
class QCheckBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSlider;

namespace om::editor {

class SpritesPage;
class StageAnimations;
class StageView;

// The stage DEFs in a folder or the folders in it, in path order.
std::vector<std::filesystem::path> findStages(const std::filesystem::path& folder);
// Asks for a stage to open, and calls then with its DEF: a file chosen, or in the browser a folder uploaded and, if it
// has more than one, the stage chosen in it. Not when the user cancels, nor, after telling why, with no stage in it.
void chooseStage(QWidget* parent, std::function<void(const QString&)> then);
// Makes a stage from an image: def, and next to it an SFF of the same name with the image as sprite 0,0 (SFF v1, or v2
// for an image of more than 255 colors), shown by one layer (StageDocument::create). Neither file may be there yet.
// Returns false, with error, when it can't.
bool makeStage(const QImage& image, const std::filesystem::path& def, QString& error);
// Asks for an image and, on the desktop, where to put the stage; in the browser the files go to the page's own and both
// are downloaded. Then calls then with the DEF.
void newStage(QWidget* parent, std::function<void(const QString&)> then);

class StageWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit StageWindow(QWidget* parent = nullptr);
    ~StageWindow() override;

    bool openStage(const QString& def);
    void selectLayer(int index);
    void setTick(int tick);
    bool saveScreenshot(const QString& file);
    bool save();
    void addLayer(const QString& name);
    void removeLayer();
    void moveLayer(bool down);
    void moveOffset(int dx, int dy);
    const StageDocument& document() const { return document_; }
    SpritesPage* spritesPage() const { return spritesPage_; }
    StageAnimations* animations() const { return animations_; }
    const SpriteFile& sprites() const { return sff_; }
    // The character drawn standing at the start positions, with its shadow and reflection, while Fighters is ticked:
    // its sprites as shown and the animation it stands in (action 0).
    void setFighter(std::shared_ptr<const SpriteFile> sprites, const Animation& standing);
    QUndoStack& undoStack() { return undo_; }

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    StageDocument document_;
    SpriteFile sff_;                  // the stage's SFF as edited, which the view shows
    std::filesystem::path sffFile_;   // where it is; empty before it is read, or without one
    SpritesPage* spritesPage_ = nullptr;
    StageAnimations* animations_ = nullptr;
    QString def_;
    std::string saved_;
    QUndoStack undo_;
    QSet<size_t> hidden_;
    QTimer timer_;
    bool filling_ = false;

    StageView* view_ = nullptr;
    QListWidget* layers_ = nullptr;
    QSlider* cameraX_ = nullptr;
    QSlider* cameraY_ = nullptr;
    QSlider* zoom_ = nullptr;  // in percent, between the stage's zoomout and zoomin
    QLabel* zoomText_ = nullptr;
    QCheckBox* fighters_ = nullptr;
    QPushButton* play_ = nullptr;
    QList<QLineEdit*> layerFields_;
    QList<QLineEdit*> stageFields_;

    void open();
    void askNewLayer();
    // Calls then once the changes, if any, are saved or dropped, as the user chooses; not when they cancel.
    void whenSaved(std::function<void()> then);
    bool closing_ = false;  // the user chose to close without saving, or saved
    bool unsaved() const;   // the DEF or the SFF
    bool reload(int layer);
    void fillLayerFields();
    void fillStageFields();
    void editLayerField(int field);
    void editStageField(int field);
    bool edit(const QString& label, const StageDocument& changed, int layer);
    void moveCamera();
    void fitCamera();  // the camera's range at the zoom shown, as the game keeps it from the stage's edges
    void updateTitle();
    int currentLayer() const;

    friend class StageEdit;
    void setText(const std::string& text, int layer);
};

}
