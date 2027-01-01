// SPDX-License-Identifier: MIT

#pragma once

#include <QHash>
#include <QImage>
#include <QMainWindow>
#include <QMap>
#include <QPair>
#include <QTimer>
#include <QUndoStack>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include <mugen/document/air.hpp>
#include <mugen/formats/formats.hpp>

#include "character_files.hpp"

class QCheckBox;
class QComboBox;
class QLineEdit;
class QTabWidget;

namespace om::editor {
class CommandsPage;
class ConstantsPage;
class SoundsPage;
class SpritesPage;
class StatesPage;
class TextFiles;
}
class QLabel;
class QListWidget;
class QPushButton;
class QTableWidget;

namespace om::editor {

class Preview;

// The character editor: a character's actions on the left, the one chosen playing in the middle, and its elements
// below, whose fields can be edited in the table or, for the offset, by dragging the sprite. Edits go to the AIR
// file as written (AirDocument) and can be undone; Save writes it.
class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    // A stage's window, with the character open standing in it; null when the stage can't be opened.
    class StageWindow* openStageWindow(const QString& def);
    // Asks for each file in turn, writing the one chosen where the DEF names it, then calls then.
    void fetchFiles(const std::filesystem::path& def, std::vector<MissingFile> missing, std::function<void()> then);
    MainWindow();
    ~MainWindow() override;

    // Opens a character's DEF; false, after telling why, when it can't be read.
    bool openCharacter(const QString& def);
    void selectAction(int number);  // the first action of that number, if any
    void addAction(int number);     // a new, empty action, chosen: in number order, before the first one higher
    void choosePalette(int number);  // as the game: the DEF's palN ACT, otherwise the SFF's palette number
    SpritesPage* spritesPage() const { return spritesPage_; }
    SoundsPage* soundsPage() const { return soundsPage_; }
    void setTick(int tick);
    bool saveScreenshot(const QString& file);
    // animations, character, states, commands, constants, sprites or sounds
    void showTab(const QString& name);
    void showState(int number);         // in the States tab

protected:
    void closeEvent(QCloseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    CharacterFiles files_;
    SpriteFile sff_;      // the SFF as edited and saved, in its own palettes
    SpriteFile sprites_;  // the same sprites as shown: the shared ones in the palette chosen
    int shownPalette_ = 1;
    SoundFile snd_;
    AirDocument air_;
    IniDocument def_;      // the DEF, edited as written
    std::string savedDef_;  // its text as last read or saved: it is only written when it differs
    std::string savedAir_;  // the same for the AIR
    bool closing_ = false;  // the user chose to close without saving, or saved
    std::vector<AirDocument::Action> actions_;
    std::vector<Diagnostic> airProblems_;  // checkAnimations of air_, with sff_'s sprites
    QHash<QPair<int, int>, QImage> images_;
    int current_ = -1;  // in actions_
    int tick_ = 0;
    std::optional<size_t> box_;  // the line of the box chosen in the preview
    bool playing_ = true;
    bool filling_ = false;  // the table is being filled: its changes are not edits
    QUndoStack undo_;
    QTimer timer_;

    QListWidget* actionList_ = nullptr;
    QTableWidget* elements_ = nullptr;
    Preview* preview_ = nullptr;
    QPushButton* play_ = nullptr;
    QCheckBox* boxes_ = nullptr;
    QComboBox* palette_ = nullptr;
    QLabel* position_ = nullptr;
    QLabel* boxInfo_ = nullptr;
    QTabWidget* tabs_ = nullptr;
    StatesPage* states_ = nullptr;
    CommandsPage* commands_ = nullptr;
    ConstantsPage* constants_ = nullptr;
    SpritesPage* spritesPage_ = nullptr;
    SoundsPage* soundsPage_ = nullptr;
    TextFiles* sources_ = nullptr;  // the CNS, ST and CMD files, which the States and Commands tabs share
    QMap<QString, QLineEdit*> defFields_;  // "section/key"
    QMap<QString, QLabel*> fileStatus_;    // "section/key": [Files] and [Arcade]

    void buildUi();
    QWidget* buildCharacterPage();
    void fillCharacter();      // the DEF's fields, and whether the files they name are there
    void editDef(const QString& section, const QString& key);
    void open();
    bool save();
    // Calls then once the changes, if any, are saved or dropped, as the user chooses; not when they cancel.
    void whenSaved(std::function<void()> then);
    void updateTitle();
    void showSprites();  // sprites_ made again from sff_, in the palette shown
    // What the game would skip or not find in the AIR's lines from first to last (from 1), one per line.
    QString airProblems(int first, int last) const;

    void refresh();  // after the document changed
    void fillActions();
    void showAction(int index);
    void showElements();
    void updatePreview();
    void step(int elements);
    void togglePlay();
    QImage image(int group, int number);

    // Applies an edit to a copy of the document and, if it works, puts it on the undo stack.
    void edit(const QString& label, const std::function<void(AirDocument&)>& change);
    void editCell(int row, int column);
    void dragOffset(int dx, int dy);
    void chooseBox(qsizetype line);
    void changeBox(qsizetype line, const Box& box);
    void insertElement();
    void removeElement();
    void moveElement(bool down);
    void addBox(bool attack);
    void removeBox();
    void ownBoxes();
    void fillPalettes();
    void askNewAction();
    void removeAction();
    int currentElement() const;  // -1 without one

    friend class TextEdit;
    enum class Document { Air, Def };
    void setText(Document document, const std::string& text);
};

}
