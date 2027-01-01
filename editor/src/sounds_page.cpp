// SPDX-License-Identifier: MIT

#include "sounds_page.hpp"

#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QTableWidget>
#include <QUndoStack>
#include <QVBoxLayout>

#include "call_edit.hpp"

namespace om::editor {

namespace {

uint32_t little(const std::vector<uint8_t>& b, size_t at, int bytes) {
    uint32_t value = 0;
    for (int i = 0; i < bytes; ++i) value |= static_cast<uint32_t>(b[at + i]) << (8 * i);
    return value;
}

QString formatName(const WaveInfo& info) {
    QString kind = info.format == 1    ? QObject::tr("PCM")
                   : info.format == 3  ? QObject::tr("float")
                   : info.format == 2  ? QObject::tr("MS ADPCM")
                   : info.format == 17 ? QObject::tr("IMA ADPCM")
                                       : QObject::tr("format %1").arg(info.format);
    QString channels = info.channels == 1   ? QObject::tr("mono")
                       : info.channels == 2 ? QObject::tr("stereo")
                                            : QObject::tr("%1 channels").arg(info.channels);
    return QObject::tr("%1 %2-bit, %3 Hz, %4").arg(kind).arg(info.bits).arg(info.rate).arg(channels);
}

}

std::optional<WaveInfo> waveInfo(const std::vector<uint8_t>& b) {
    if (b.size() < 12 || std::string(b.begin(), b.begin() + 4) != "RIFF" ||
        std::string(b.begin() + 8, b.begin() + 12) != "WAVE")
        return std::nullopt;
    WaveInfo info;
    bool hasFormat = false;
    size_t at = 12;
    while (at + 8 <= b.size()) {
        std::string id(b.begin() + static_cast<std::ptrdiff_t>(at), b.begin() + static_cast<std::ptrdiff_t>(at) + 4);
        size_t size = little(b, at + 4, 4);
        size_t body = at + 8;
        if (id == "fmt " && size >= 16 && body + 16 <= b.size()) {
            info.format = static_cast<int>(little(b, body, 2));
            info.channels = static_cast<int>(little(b, body + 2, 2));
            info.rate = static_cast<int>(little(b, body + 4, 4));
            uint32_t perSecond = little(b, body + 8, 4);
            info.bits = static_cast<int>(little(b, body + 14, 2));
            if (info.format == 0xFFFE && size >= 26 && body + 26 <= b.size())
                info.format = static_cast<int>(little(b, body + 24, 2));
            hasFormat = info.channels > 0 && info.rate > 0;
            info.seconds = perSecond;  // the data's length is divided by it below
        } else if (id == "data") {
            if (!hasFormat) return std::nullopt;
            size_t length = std::min(size, b.size() - body);
            info.seconds = info.seconds > 0 ? length / info.seconds : 0;
            return info;
        }
        at = body + size + (size & 1);
    }
    return std::nullopt;
}

SoundsPage::SoundsPage(SoundFile* sounds, QUndoStack* undo, QWidget* parent)
    : QWidget(parent), sounds_(sounds), undo_(undo) {
    table_ = new QTableWidget(0, 4);
    table_->setObjectName("sounds");
    table_->setHorizontalHeaderLabels({tr("Group"), tr("Number"), tr("Format"), tr("Length")});
    table_->horizontalHeader()->setSectionResizeMode(Format, QHeaderView::Stretch);
    table_->verticalHeader()->hide();
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    connect(table_, &QTableWidget::cellChanged, this, &SoundsPage::editCell);
    connect(table_, &QTableWidget::currentCellChanged, this, &SoundsPage::updateButtons);
    note_ = new QLabel;
    note_->setObjectName("soundsNote");

    newGroup_ = new QSpinBox;
    newGroup_->setRange(0, 2147483647);
    newNumber_ = new QSpinBox;
    newNumber_->setRange(0, 2147483647);
    auto* add = new QPushButton(tr("Add from WAV…"));
    connect(add, &QPushButton::clicked, this, [this] { chooseWave(false); });
    replace_ = new QPushButton(tr("Replace from WAV…"));
    connect(replace_, &QPushButton::clicked, this, [this] { chooseWave(true); });
    export_ = new QPushButton(tr("Save as WAV…"));
    connect(export_, &QPushButton::clicked, this, &SoundsPage::exportWave);
    remove_ = new QPushButton(tr("Remove"));
    connect(remove_, &QPushButton::clicked, this, &SoundsPage::removeSound);

    controls_ = new QWidget;
    auto* buttons = new QHBoxLayout(controls_);
    buttons->setContentsMargins(0, 0, 0, 0);
    buttons->addWidget(new QLabel(tr("Group")));
    buttons->addWidget(newGroup_);
    buttons->addWidget(new QLabel(tr("Number")));
    buttons->addWidget(newNumber_);
    buttons->addWidget(add);
    buttons->addSpacing(16);
    buttons->addWidget(replace_);
    buttons->addWidget(export_);
    buttons->addWidget(remove_);
    buttons->addStretch();
    auto* layout = new QVBoxLayout(this);
    layout->addWidget(note_);
    layout->addWidget(table_, 1);
    layout->addWidget(controls_);
}

void SoundsPage::open(bool hasFile) {
    state_ = saved_ = next_ = 0;
    note_->setVisible(!hasFile);
    note_->setText(tr("The character's DEF names no sound file that is there, in [Files] sound."));
    table_->setEnabled(hasFile);
    controls_->setEnabled(hasFile);
    fill(std::nullopt);
    if (table_->rowCount() > 0) table_->setCurrentCell(0, Group);
}

void SoundsPage::fill(std::optional<Key> select) {
    filling_ = true;
    rows_.clear();
    table_->setRowCount(static_cast<int>(sounds_->waves.size()));
    int chosenRow = -1;
    int row = 0;
    for (const auto& [key, bytes] : sounds_->waves) {
        rows_.push_back(key);
        auto put = [&](int column, const QString& text, bool editable) {
            auto* item = new QTableWidgetItem(text);
            if (!editable) item->setFlags(item->flags() & ~Qt::ItemIsEditable);
            table_->setItem(row, column, item);
        };
        std::optional<WaveInfo> info = waveInfo(bytes);
        put(Group, QString::number(key.first), true);
        put(Number, QString::number(key.second), true);
        put(Format, info ? formatName(*info) : tr("Not a WAV file"), false);
        put(Length, info ? tr("%1 s").arg(info->seconds, 0, 'f', 2) : QString(), false);
        if (select && *select == key) chosenRow = row;
        ++row;
    }
    filling_ = false;
    if (chosenRow >= 0) {
        table_->setCurrentCell(chosenRow, Group);
        table_->scrollToItem(table_->item(chosenRow, Group));
    }
    updateButtons();
}

std::optional<SoundsPage::Key> SoundsPage::chosen() const {
    int row = table_->currentRow();
    if (row < 0 || row >= static_cast<int>(rows_.size())) return std::nullopt;
    return rows_[row];
}

void SoundsPage::updateButtons() {
    bool any = chosen().has_value();
    replace_->setEnabled(any);
    export_->setEnabled(any);
    remove_->setEnabled(any);
}

void SoundsPage::select(int group, int number) { fill(Key(group, number)); }

void SoundsPage::change(const QString& label, std::optional<Wave> before, std::optional<Wave> after) {
    int id = ++next_;
    int previous = state_;
    auto apply = [this](const std::optional<Wave>& out, const std::optional<Wave>& in, int state) {
        std::optional<Key> nextTo;  // after a removal, the sound after it
        if (out) {
            auto it = sounds_->waves.find(out->first);
            if (it != sounds_->waves.end()) {
                auto following = sounds_->waves.erase(it);
                if (following != sounds_->waves.end()) nextTo = following->first;
                else if (!sounds_->waves.empty()) nextTo = sounds_->waves.rbegin()->first;
            }
        }
        if (in) sounds_->waves[in->first] = in->second;
        state_ = state;
        fill(in ? std::optional<Key>(in->first) : nextTo);
        emit edited();
    };
    undo_->push(new CallEdit(label, [=] { apply(before, after, id); }, [=] { apply(after, before, previous); }));
}

bool SoundsPage::importWave(const QByteArray& wav, int group, int number, QString& error) {
    std::vector<uint8_t> bytes(wav.begin(), wav.end());
    if (!waveInfo(bytes)) {
        error = tr("Not a WAV file: an SND holds RIFF WAVE sounds.");
        return false;
    }
    Key key(group, number);
    auto old = sounds_->waves.find(key);
    std::optional<Wave> before;
    if (old != sounds_->waves.end()) before = Wave(key, old->second);
    QString label =
        before ? tr("Replace sound %1,%2").arg(group).arg(number) : tr("Add sound %1,%2").arg(group).arg(number);
    if (!before) newNumber_->setValue(number + 1);
    change(label, std::move(before), Wave(key, std::move(bytes)));
    return true;
}

void SoundsPage::removeSound() {
    std::optional<Key> key = chosen();
    if (!key) return;
    change(tr("Remove sound %1,%2").arg(key->first).arg(key->second), Wave(*key, sounds_->waves.at(*key)),
           std::nullopt);
}

void SoundsPage::editCell(int row, int column) {
    if (filling_ || row < 0 || row >= static_cast<int>(rows_.size())) return;
    Key key = rows_[row];
    bool ok = false;
    int value = table_->item(row, column)->text().trimmed().toInt(&ok);
    if (!ok || value < 0) {
        emit message(tr("Groups and numbers are numbers from 0."));
        return fill(key);
    }
    Key moved = column == Group ? Key(value, key.second) : Key(key.first, value);
    if (moved == key) return fill(key);
    if (sounds_->waves.contains(moved)) {
        emit message(tr("There is a sound %1,%2 already.").arg(moved.first).arg(moved.second));
        return fill(key);
    }
    const std::vector<uint8_t>& bytes = sounds_->waves.at(key);
    change(tr("Renumber sound %1,%2").arg(key.first).arg(key.second), Wave(key, bytes), Wave(moved, bytes));
}

void SoundsPage::chooseWave(bool replace) {
    Key key(newGroup_->value(), newNumber_->value());
    if (replace) {
        std::optional<Key> current = chosen();
        if (!current) return;
        key = *current;
    }
    QFileDialog::getOpenFileContent(tr("Sounds (*.wav)"), [this, key](const QString& name, const QByteArray& content) {
        if (name.isEmpty()) return;
        QString error;
        if (!importWave(content, key.first, key.second, error)) emit message(tr("%1: %2").arg(name, error));
    });
}

void SoundsPage::exportWave() {
    std::optional<Key> key = chosen();
    if (!key) return;
    const std::vector<uint8_t>& bytes = sounds_->waves.at(*key);
    QFileDialog::saveFileContent(
        QByteArray(reinterpret_cast<const char*>(bytes.data()), static_cast<qsizetype>(bytes.size())),
        QString("%1-%2.wav").arg(key->first).arg(key->second));
}

}
