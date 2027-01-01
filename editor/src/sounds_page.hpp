// SPDX-License-Identifier: MIT

#pragma once

#include <QByteArray>
#include <QString>
#include <QWidget>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

#include <mugen/formats/formats.hpp>

class QLabel;
class QPushButton;
class QSpinBox;
class QTableWidget;
class QUndoStack;

namespace om::editor {

// What a WAV file's fmt chunk says, and how long its data plays.
struct WaveInfo {
    int format = 0;  // 1: PCM, 3: float, others compressed (as WAVE_FORMAT_EXTENSIBLE's subformat)
    int channels = 0;
    int rate = 0;
    int bits = 0;
    double seconds = 0;
};
// Nothing when the bytes aren't a RIFF WAVE file with a fmt and a data chunk.
std::optional<WaveInfo> waveInfo(const std::vector<uint8_t>& bytes);

// The Sounds tab: the character's SND, a sound per row in group and number order, with each WAV's format and length.
// Sounds are added or replaced from WAV files, saved as WAV and removed; their group and number are edited in the
// table. Edits go on the window's undo stack; Save writes the SND.
class SoundsPage : public QWidget {
    Q_OBJECT

public:
    SoundsPage(SoundFile* sounds, QUndoStack* undo, QWidget* parent = nullptr);

    // After a character was opened; without an SND (the DEF names none, or it isn't there) the tab only says so.
    void open(bool hasFile);
    // Adds the WAV as sound group,number, or replaces that sound; false, with the reason in error, when it isn't a WAV.
    bool importWave(const QByteArray& wav, int group, int number, QString& error);
    void removeSound();  // the one chosen
    void select(int group, int number);
    bool changed() const { return state_ != saved_; }
    void setSaved() { saved_ = state_; }

    enum Column { Group, Number, Format, Length };

signals:
    void message(const QString& text);
    void edited();  // an edit was applied, undone or redone: the window shows this tab

private:
    using Key = std::pair<int, int>;
    using Wave = std::pair<Key, std::vector<uint8_t>>;
    SoundFile* sounds_;
    QUndoStack* undo_;
    bool filling_ = false;
    std::vector<Key> rows_;
    int state_ = 0;  // as SpritesPage's
    int saved_ = 0;
    int next_ = 0;

    QTableWidget* table_ = nullptr;
    QLabel* note_ = nullptr;
    QSpinBox* newGroup_ = nullptr;
    QSpinBox* newNumber_ = nullptr;
    QWidget* controls_ = nullptr;
    QPushButton* replace_ = nullptr;
    QPushButton* export_ = nullptr;
    QPushButton* remove_ = nullptr;

    void fill(std::optional<Key> select);
    std::optional<Key> chosen() const;
    void change(const QString& label, std::optional<Wave> before, std::optional<Wave> after);
    void editCell(int row, int column);
    void chooseWave(bool replace);
    void exportWave();
    void updateButtons();
};

}
