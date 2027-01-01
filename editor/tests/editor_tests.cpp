// SPDX-License-Identifier: MIT

// The editor driven as a person would: edits in the table and by dragging, undo, redo and save, on a copy of
// Kung Fu Man.

#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPushButton>
#include <QSignalSpy>
#include <QSlider>
#include <QStatusBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTest>
#include <QTimer>
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include <mugen/document/air.hpp>
#include <mugen/document/states.hpp>
#include <mugen/formats/text.hpp>
#include <mugen/game/character.hpp>
#include <mugen/game/stage.hpp>

#include "commands_page.hpp"
#include "constants_page.hpp"
#include "dialogs.hpp"
#include "main_window.hpp"
#include "openmugen_version.hpp"
#include "paths.hpp"
#include "preview.hpp"
#include "sounds_page.hpp"
#include "sprites_page.hpp"
#include "stage_animations.hpp"
#include "stage_view.hpp"
#include "stage_window.hpp"
#include "states_page.hpp"

namespace {

// A left-button drag in the widget, from one point to another, as the mouse sends it.
void drag(QWidget& widget, QPointF from, QPointF to) {
    QMouseEvent press(QEvent::MouseButtonPress, from, widget.mapToGlobal(from), Qt::LeftButton, Qt::LeftButton,
                      Qt::NoModifier);
    QMouseEvent move(QEvent::MouseMove, to, widget.mapToGlobal(to), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QMouseEvent release(QEvent::MouseButtonRelease, to, widget.mapToGlobal(to), Qt::LeftButton, Qt::NoButton,
                        Qt::NoModifier);
    QCoreApplication::sendEvent(&widget, &press);
    QCoreApplication::sendEvent(&widget, &move);
    QCoreApplication::sendEvent(&widget, &release);
}

QAction* actionWith(QWidget& window, QKeySequence::StandardKey key) {
    for (QAction* action : window.findChildren<QAction*>())
        if (action->shortcut() == QKeySequence(key)) return action;
    return nullptr;
}

// A sprite's colors as an image.
QImage imageOf(const om::Sprite& sprite) {
    std::vector<uint32_t> colors = om::spriteColors(sprite);
    return QImage(reinterpret_cast<const uchar*>(colors.data()), sprite.width, sprite.height, sprite.width * 4,
                  QImage::Format_ARGB32)
        .copy();
}

// An image of width × height in count colors, none of them in a character's palette (their green is odd) and the
// first column transparent.
QImage manyColors(int width, int height, int count) {
    QImage image(width, height, QImage::Format_ARGB32);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x) {
            int c = (y * width + x) % count;
            image.setPixel(x, y, x == 0 ? 0u : qRgba(c % 256, 1 + 2 * (c / 256), 77, 255));
        }
    return image;
}

// A PCM WAV of 16-bit mono samples.
QByteArray wave(int rate, int samples) {
    QByteArray out;
    auto u32 = [&](uint32_t v) {
        for (int i = 0; i < 4; ++i) out.append(static_cast<char>(v >> (8 * i)));
    };
    auto u16 = [&](uint16_t v) {
        out.append(static_cast<char>(v));
        out.append(static_cast<char>(v >> 8));
    };
    out.append("RIFF");
    u32(36 + samples * 2);
    out.append("WAVEfmt ");
    u32(16);
    u16(1);
    u16(1);
    u32(rate);
    u32(rate * 2);
    u16(2);
    u16(16);
    out.append("data");
    u32(samples * 2);
    for (int i = 0; i < samples; ++i) u16(static_cast<uint16_t>(i * 97));
    return out;
}

int differentLines(const std::string& a, const std::string& b) {
    auto lines = [](const std::string& s) { return om::IniDocument::parse(s).lines(); };
    auto x = lines(a);
    auto y = lines(b);
    if (x.size() != y.size()) return -1;
    int count = 0;
    for (size_t i = 0; i < x.size(); ++i) count += x[i].text != y[i].text || x[i].end != y[i].end;
    return count;
}

}

class EditorTests : public QObject {
    Q_OBJECT

    std::filesystem::path folder_ = std::filesystem::temp_directory_path() / "om_editor_kfm";

private slots:
    void editsAStage() {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_stage";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/stages", folder, std::filesystem::copy_options::recursive);
        om::editor::StageWindow window;
        QVERIFY(window.openStage(QString::fromStdString((folder / "dojo.def").string())));
        const std::string original = om::readFile(folder / "dojo.def");
        window.selectLayer(2);
        auto* start = window.findChild<QLineEdit*>("layer/start");
        QCOMPARE(start->text(), QString("0, 196"));
        start->setText("10, 190");
        emit start->editingFinished();
        QCOMPARE(differentLines(original, window.document().text()), 1);
        window.undoStack().undo();
        QCOMPARE(window.document().text(), original);
        window.moveOffset(5, -6);
        QCOMPARE(window.findChild<QLineEdit*>("layer/start")->text(), QString("5, 190"));
        window.undoStack().undo();
        window.moveLayer(false);
        QCOMPARE(window.document().layers()[1].name, std::string("Wall"));
        window.addLayer("Fog");
        QCOMPARE(window.document().layers().size(), size_t(5));
        window.removeLayer();
        QCOMPARE(window.document().layers().size(), size_t(4));
        auto* ground = window.findChild<QLineEdit*>("stageinfo/zoffset");
        ground->setText("200");
        emit ground->editingFinished();
        QVERIFY(window.save());
        QCOMPARE(om::readFile(folder / "dojo.def"), window.document().text());
        while (window.undoStack().canUndo()) window.undoStack().undo();
        QCOMPARE(window.document().text(), original);
        QVERIFY(window.save());
        std::filesystem::remove_all(folder);
    }

    void editsAStagesSprites() {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_stage_sprites";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/stages", folder, std::filesystem::copy_options::recursive);
        const std::string def = om::readFile(folder / "dojo.def");
        const std::string sff = om::readFile(folder / "dojo.sff");
        om::editor::StageWindow window;
        QVERIFY(window.openStage(QString::fromStdString((folder / "dojo.def").string())));
        auto* view = window.findChild<om::editor::StageView*>();
        const size_t count = window.sprites().sprites().size();
        QVERIFY(count > 0 && view->stage()->sprites.sprites().size() == count);
        // What shows the sprite chosen: the sky's layer.
        window.spritesPage()->select(0, 0);
        QVERIFY(window.spritesPage()->findChild<QLabel*>("spriteInfo")->text().contains("layer Sky"));

        // A sprite added shows in the view's stage at once, and is saved with the SFF.
        QImage image(16, 8, QImage::Format_RGB32);
        image.fill(qRgb(200, 40, 40));
        QString error;
        QVERIFY2(window.spritesPage()->importImage(image, 9, 0, error), qPrintable(error));
        QVERIFY(view->stage()->sprites.find(9, 0));
        QVERIFY(window.windowTitle().contains("*"));
        QVERIFY(window.save());
        QVERIFY(!window.windowTitle().contains("*"));
        om::SpriteFile saved;
        saved.load(folder / "dojo.sff");
        QCOMPARE(saved.sprites().size(), count + 1);
        QVERIFY(saved.find(9, 0) && saved.find(9, 0)->width == 16);
        QCOMPARE(om::readFile(folder / "dojo.def"), def);

        // Undone and saved: the same sprites as before (the writer's bytes, not the original file's).
        window.undoStack().undo();
        QVERIFY(!view->stage()->sprites.find(9, 0));
        QVERIFY(window.save());
        om::SpriteFile original, again;
        original.parse(sff);
        again.load(folder / "dojo.sff");
        QCOMPARE(again.sprites().size(), original.sprites().size());
        for (size_t i = 0; i < original.sprites().size(); ++i) {
            const om::Sprite& a = original.sprites()[i];
            const om::Sprite& b = again.sprites()[i];
            QVERIFY(a.group == b.group && a.number == b.number && a.axisX == b.axisX && a.axisY == b.axisY);
            QVERIFY(om::spriteColors(a) == om::spriteColors(b));
        }
        std::filesystem::remove_all(folder);
    }

    void editsAStagesAnimations() {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_stage_animations";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/stages", folder, std::filesystem::copy_options::recursive);
        om::editor::StageWindow window;
        QVERIFY(window.openStage(QString::fromStdString((folder / "dojo.def").string())));
        const std::string original = window.document().text();
        auto* view = window.findChild<om::editor::StageView*>();
        auto* panel = window.animations();
        auto* actions = panel->findChild<QListWidget*>("stageActions");
        auto* elements = panel->findChild<QTableWidget*>("stageElements");
        QCOMPARE(actions->count(), 0);

        // An action with one element, in the DEF and in the stage the view draws.
        panel->addAction(10);
        QCOMPARE(actions->count(), 1);
        QCOMPARE(panel->currentAction(), 10);
        QVERIFY(window.document().text().find("[Begin Action 10]") != std::string::npos);
        QCOMPARE(view->stage()->animations.at(10).frames.size(), size_t(1));
        panel->addAction(10);  // refused: the game would only play the first
        QCOMPARE(actions->count(), 1);

        // A field edited in its cell, a copy of the element inserted after it, one removed.
        elements->item(0, om::editor::StageAnimations::Number)->setText("2");
        QCOMPARE(view->stage()->animations.at(10).frames[0].number, 2);
        elements->setCurrentCell(0, 0);
        panel->insertElement();
        QCOMPARE(elements->rowCount(), 2);
        QCOMPARE(view->stage()->animations.at(10).frames[1].number, 2);
        elements->item(1, om::editor::StageAnimations::Time)->setText("7");
        QCOMPARE(view->stage()->animations.at(10).frames[1].time, 7);
        elements->item(1, om::editor::StageAnimations::Time)->setText("1,2");  // would split the field: refused
        QCOMPARE(view->stage()->animations.at(10).frames[1].time, 7);
        QCOMPARE(elements->item(1, om::editor::StageAnimations::Time)->text(), QString("7"));
        elements->setCurrentCell(0, 0);
        panel->removeElement();
        QCOMPARE(view->stage()->animations.at(10).frames.size(), size_t(1));
        QCOMPARE(view->stage()->animations.at(10).frames[0].time, 7);

        // Saved, then every edit undone: the DEF as it was.
        QVERIFY(window.save());
        QCOMPARE(om::readFile(folder / "dojo.def"), window.document().text());
        while (window.undoStack().canUndo()) window.undoStack().undo();
        QCOMPARE(window.document().text(), original);
        QCOMPARE(actions->count(), 0);
        std::filesystem::remove_all(folder);
    }

    void zoomsAStage() {
        om::editor::StageWindow window;
        QVERIFY(window.openStage("data/stages/dojo.def"));
        auto* view = window.findChild<om::editor::StageView*>();
        auto* zoom = window.findChild<QSlider*>("zoom");
        // The dojo's zoomout 0.8, zoomin 1.1 and startzoom 1.
        QCOMPARE(zoom->minimum(), 80);
        QCOMPARE(zoom->maximum(), 110);
        QCOMPARE(zoom->value(), 100);
        auto* cameraX = window.findChild<QSlider*>("cameraX");
        QCOMPARE(cameraX->minimum(), -160);
        QCOMPARE(cameraX->maximum(), 160);
        const QImage near = view->render();

        // Zoomed out, the camera goes less far (the screen shows 200 each side of it, of the stage's 320), and the
        // picture is still the screen's size, showing more of the stage.
        zoom->setValue(80);
        QCOMPARE(view->zoom(), 0.8);
        QCOMPARE(cameraX->minimum(), -120);
        QCOMPARE(cameraX->maximum(), 120);
        const QImage far = view->render();
        QCOMPARE(far.size(), near.size());
        QVERIFY(far != near);
        // The ground line stays at the same height of the screen, as in the game: the one row the guides change.
        auto guideRows = [&] {
            window.findChild<QCheckBox*>("guides")->setChecked(false);
            const QImage without = view->render();
            window.findChild<QCheckBox*>("guides")->setChecked(true);
            const QImage with = view->render();
            QList<int> rows;
            for (int y = 0; y < with.height(); ++y)
                if (with.pixel(10, y) != without.pixel(10, y)) rows << y;  // x 10: away from the start markers
            return rows;
        };
        const QList<int> farRows = guideRows();
        zoom->setValue(100);
        QCOMPARE(farRows, guideRows());
        QCOMPARE(farRows, QList<int>{static_cast<int>(view->stage()->ground)});
    }

    void drawsLayerNoMinusOneUnderTheOthers() {
        // The dojo with two layers at the same place: the floor (layerno 0), then the sky (layerno -1 or 0).
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_under";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        std::filesystem::copy_file("data/stages/dojo.sff", folder / "dojo.sff");
        std::string def = om::readFile("data/stages/dojo.def");
        def = def.substr(0, def.find("[BG Sky]"));
        auto render = [&](const std::string& name, const std::string& layers) {
            std::ofstream(folder / name, std::ios::binary) << def << layers;
            om::editor::StageWindow window;
            [&] { QVERIFY(window.openStage(QString::fromStdString((folder / name).string()))); }();
            window.findChild<QCheckBox*>("guides")->setChecked(false);
            return window.findChild<om::editor::StageView*>()->render();
        };
        const std::string floor =
            "[BG Floor]\ntype = normal\nspriteno = 0, 3\nstart = 0, 186\ndelta = 1, 1\ntile = 1, 0\n";
        auto sky = [](int layerNo) {
            return "[BG Sky]\ntype = normal\nspriteno = 0, 0\nstart = 0, 186\ndelta = 1, 1\ntile = 1, 0\nlayerno = " +
                   std::to_string(layerNo) + "\n";
        };
        const QImage alone = render("alone.def", floor);
        const QImage under = render("under.def", floor + sky(-1));
        const QImage over = render("over.def", floor + sky(0));
        auto sameFloor = [&](const QImage& image) {
            for (int y = 190; y < 230; ++y)
                for (int x = 0; x < image.width(); ++x)
                    if (image.pixel(x, y) != alone.pixel(x, y)) return false;
            return true;
        };
        QVERIFY(!sameFloor(over));  // after the floor in the file, on layer 0, the sky covers it
        QVERIFY(sameFloor(under));  // on layer -1 it is drawn first, whatever its place
        std::filesystem::remove_all(folder);
    }

    void showsFightersInAStage() {
        om::editor::StageWindow window;
        QVERIFY(window.openStage("data/stages/dojo.def"));
        auto* view = window.findChild<om::editor::StageView*>();
        auto* fighters = window.findChild<QCheckBox*>("fighters");
        QVERIFY(!fighters->isEnabled());
        window.findChild<QCheckBox*>("guides")->setChecked(false);
        const QImage empty = view->render();

        // Kung Fu Man standing (action 0) at the dojo's start positions, -70 and 70 around the middle, on its ground.
        auto sprites = std::make_shared<om::SpriteFile>();
        sprites->load("data/chars/kfm/kfm.sff");
        window.setFighter(sprites, om::loadAnimations("data/chars/kfm/kfm.air").at(0));
        QVERIFY(fighters->isEnabled() && fighters->isChecked());
        const QImage shown = view->render();
        const int ground = static_cast<int>(view->stage()->ground);
        // What changed in a box around a point, and how bright it is on average, before and after.
        auto changed = [&](int x, int top, int bottom) {
            int count = 0;
            for (int y = top; y < bottom; ++y)
                for (int px = x - 20; px <= x + 20; ++px) count += shown.pixel(px, y) != empty.pixel(px, y);
            return count;
        };
        auto brightness = [&](const QImage& image, int x, int top, int bottom) {
            double sum = 0;
            for (int y = top; y < bottom; ++y)
                for (int px = x - 20; px <= x + 20; ++px) sum += QColor(image.pixel(px, y)).value();
            return sum;
        };
        for (int x : {160 - 70, 160 + 70}) {
            QVERIFY(changed(x, ground - 90, ground) > 600);  // its body
            // Its shadow, under its feet: the floor darker.
            QVERIFY(brightness(shown, x, ground + 1, ground + 20) < brightness(empty, x, ground + 1, ground + 20));
        }
        QCOMPARE(changed(30, ground - 90, ground + 20), 0);  // nowhere else

        fighters->setChecked(false);
        QCOMPARE(view->render(), empty);
    }

    void findsFilesOutsideTheFolder() {
        const std::filesystem::path root = std::filesystem::temp_directory_path() / "om_editor_missing";
        std::filesystem::remove_all(root);
        std::filesystem::create_directories(root);
        std::filesystem::copy("data/chars/kfm", root / "kfm", std::filesystem::copy_options::recursive);
        // The sprites in a folder beside the character's, and a palette that is nowhere.
        std::filesystem::create_directories(root / "shared");
        std::filesystem::rename(root / "kfm" / "kfm.sff", root / "shared" / "kfm.sff");
        std::string def = om::readFile(root / "kfm" / "kfm.def");
        auto replace = [&](const std::string& from, const std::string& to) {
            const size_t at = def.find(from);
            QVERIFY(at != std::string::npos);
            def.replace(at, from.size(), to);
        };
        replace("sprite  = kfm.sff", "sprite  = ../shared/kfm.sff");
        replace("kfm2.act", "gone.act");
        std::ofstream(root / "kfm" / "kfm.def", std::ios::binary) << def;

        const auto doc = om::IniDocument::load(root / "kfm" / "kfm.def");
        std::vector<om::editor::MissingFile> missing = om::editor::missingFiles(root / "kfm" / "kfm.def", doc);
        QCOMPARE(missing.size(), size_t(1));  // the SFF beside the folder is there: only the palette is missing
        QCOMPARE(missing[0].key, std::string("pal3"));
        std::filesystem::rename(root / "shared" / "kfm.sff", root / "kfm.sff.away");
        missing = om::editor::missingFiles(root / "kfm" / "kfm.def", doc);
        QCOMPARE(missing.size(), size_t(2));
        QCOMPARE(missing[0].key, std::string("sprite"));
        QCOMPARE(missing[0].written, std::string("../shared/kfm.sff"));
        QCOMPARE(missing[0].path, (root / "shared" / "kfm.sff").lexically_normal());
        QCOMPARE(missing[1].key, std::string("pal3"));

        // Asked for in turn: each skipped, then the rest goes on.
        om::editor::MainWindow window;
        bool done = false;
        window.fetchFiles(root / "kfm" / "kfm.def", missing, [&] { done = true; });
        for (int asked = 0; asked < 2; ++asked) {
            QMessageBox* box = nullptr;
            QTRY_VERIFY((box = window.findChild<QMessageBox*>()) != nullptr);
            QVERIFY(box->text().contains(asked == 0 ? "../shared/kfm.sff" : "gone.act"));
            for (QAbstractButton* button : box->buttons())
                if (button->text() == "Skip") button->click();
            QTRY_VERIFY(!window.findChild<QMessageBox*>() || window.findChild<QMessageBox*>() != box);
        }
        QVERIFY(done);
        std::filesystem::remove_all(root);
    }

    void makesAStage() {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_new_stage";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        // Four colors, 480 wide: an SFF v1 sprite with a palette of its own, and a camera that goes 80 each way.
        QImage few(480, 240, QImage::Format_RGB32);
        for (int y = 0; y < few.height(); ++y)
            for (int x = 0; x < few.width(); ++x) few.setPixel(x, y, qRgb(x < 240 ? 200 : 20, y < 120 ? 100 : 50, 30));
        QString error;
        QVERIFY(om::editor::makeStage(few, folder / "field.def", error));
        om::Stage stage;
        stage.load(folder / "field.def");
        QCOMPARE(stage.name, std::string("field"));
        QCOMPARE(stage.layers.size(), size_t(1));
        const om::Sprite* sprite = stage.sprites.find(0, 0);
        QVERIFY(sprite && sprite->width == 480 && sprite->height == 240 && sprite->axisX == 240 && sprite->axisY == 0);
        QCOMPARE(stage.sprites.version(), 1);
        QCOMPARE(stage.bounds.left, -80.0);
        QCOMPARE(stage.bounds.right, 80.0);
        QCOMPARE(stage.ground, 200.0);
        // The stage window opens it.
        om::editor::StageWindow window;
        QVERIFY(window.openStage(QString::fromStdString((folder / "field.def").string())));
        QCOMPARE(window.document().layers().size(), size_t(1));

        // Its files are already there: nothing is written over.
        QVERIFY(!om::editor::makeStage(few, folder / "field.def", error));
        QVERIFY(error.contains("already there"));

        // Every color different: an SFF v2 sprite, which keeps them; no wider than the screen, so the camera stays.
        QImage many(256, 256, QImage::Format_RGB32);
        for (int y = 0; y < many.height(); ++y)
            for (int x = 0; x < many.width(); ++x) many.setPixel(x, y, qRgb(x, y, (x + y) & 255));
        QVERIFY(om::editor::makeStage(many, folder / "many.def", error));
        om::Stage colorful;
        colorful.load(folder / "many.def");
        QCOMPARE(colorful.sprites.version(), 2);
        QCOMPARE(colorful.bounds.left, 0.0);
        std::filesystem::remove_all(folder);
    }

    void asksBeforeDroppingStageChanges() {
        const std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_stage_close";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/stages", folder, std::filesystem::copy_options::recursive);
        const std::string original = om::readFile(folder / "dojo.def");
        om::editor::StageWindow window;
        window.show();
        QVERIFY(window.openStage(QString::fromStdString((folder / "dojo.def").string())));
        window.addLayer("Fog");
        // The question doesn't block: Cancel keeps the window, Discard closes it and leaves the file as it was.
        auto answer = [&](QMessageBox::StandardButton button) {
            QMessageBox* box = nullptr;
            for (QWidget* w : QApplication::topLevelWidgets())
                if (auto* found = qobject_cast<QMessageBox*>(w); found && found->isVisible()) box = found;
            QVERIFY(box);
            QVERIFY(box->text().contains("stage"));
            box->button(button)->click();
        };
        QVERIFY(!window.close());
        answer(QMessageBox::Cancel);
        QVERIFY(window.isVisible());
        QVERIFY(!window.close());
        answer(QMessageBox::Discard);
        QVERIFY(!window.isVisible());
        QCOMPARE(om::readFile(folder / "dojo.def"), original);
        std::filesystem::remove_all(folder);
    }

    void viewsAStage() {
        om::editor::StageWindow window;
        QVERIFY(window.openStage("data/stages/dojo.def"));
        auto* layers = window.findChild<QListWidget*>();
        auto* view = window.findChild<om::editor::StageView*>();
        QCOMPARE(layers->count(), 4);
        const QImage whole = view->render();
        QCOMPARE(whole.size(), QSize(320, 240));
        layers->item(2)->setCheckState(Qt::Unchecked);
        QVERIFY(view->render() != whole);
        layers->item(2)->setCheckState(Qt::Checked);
        QCOMPARE(view->render(), whole);
        window.findChildren<QSlider*>().first()->setValue(80);
        QVERIFY(view->render() != whole);
    }

    void initTestCase() {
        std::filesystem::remove_all(folder_);
        std::filesystem::copy("data/chars/kfm", folder_, std::filesystem::copy_options::recursive);
    }
    void cleanupTestCase() { std::filesystem::remove_all(folder_); }

    void editsAndSaves() {
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(QString::fromStdString((folder_ / "kfm.def").string())));
        const std::string original = om::readFile(folder_ / "kfm.air");
        auto* table = window.findChild<QTableWidget*>("elements");
        QVERIFY(table);
        window.selectAction(200);
        QCOMPARE(table->rowCount(), 5);
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("4"));
        QVERIFY(!window.windowTitle().contains('*'));

        // An edit in the table.
        table->item(2, om::AirDocument::Time)->setText("9");
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("9"));
        QVERIFY(window.windowTitle().contains('*'));

        // Undo and redo.
        QAction* undo = actionWith(window, QKeySequence::Undo);
        QAction* redo = actionWith(window, QKeySequence::Redo);
        QVERIFY(undo && redo);
        undo->trigger();
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("4"));
        QVERIFY(!window.windowTitle().contains('*'));
        redo->trigger();
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("9"));

        // A value that would break the line is refused and the cell goes back.
        table->item(2, om::AirDocument::Time)->setText("1,2");
        QCOMPARE(table->item(2, om::AirDocument::Time)->text(), QString("9"));

        // Dragging the sprite moves the element shown.
        window.setTick(0);
        auto* preview = window.findChild<om::editor::Preview*>();
        QVERIFY(preview);
        emit preview->offsetDragged(5, -2);
        QCOMPARE(table->item(0, om::AirDocument::X)->text(), QString("5"));
        QCOMPARE(table->item(0, om::AirDocument::Y)->text(), QString("-2"));

        // Saving writes only the two lines changed, which the engine reads.
        QAction* save = actionWith(window, QKeySequence::Save);
        QVERIFY(save);
        save->trigger();
        QVERIFY(!window.windowTitle().contains('*'));
        const std::string saved = om::readFile(folder_ / "kfm.air");
        QCOMPARE(differentLines(original, saved), 2);
        const om::Animation punch = om::loadAnimations(folder_ / "kfm.air").at(200);
        QCOMPARE(punch.frames[2].time, 9);
        QCOMPARE(punch.frames[0].x, 5);
        QCOMPARE(punch.frames[0].y, -2);
    }

    void editsElementsBoxesAndActions() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_boxes";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(QString::fromStdString((folder / "kfm.def").string())));
        const std::string original = om::readFile(folder / "kfm.air");
        const om::AirDocument::Action punch = *om::AirDocument::parse(original).action(200);
        auto* table = window.findChild<QTableWidget*>("elements");
        auto* actions = window.findChild<QListWidget*>("actions");
        auto click = [&](const char* name) {
            auto* button = window.findChild<QPushButton*>(name);
            QVERIFY2(button, name);
            button->click();
        };
        auto saved = [&] {
            actionWith(window, QKeySequence::Save)->trigger();
            return om::loadAnimations(folder / "kfm.air").at(200);
        };

        // Elements: a copy of the one shown goes after it, and goes away again.
        window.selectAction(200);
        window.setTick(punch.animation.startOf(2));
        click("insertElement");
        QCOMPARE(table->rowCount(), 6);
        QCOMPARE(table->item(3, om::AirDocument::Number)->text(), QString("2"));
        click("removeElement");
        QCOMPARE(table->rowCount(), 5);

        // Boxes: one added to the default block reaches every element sharing it, and the chosen one goes.
        window.setTick(0);
        click("addBodyBox");
        om::Animation added = saved();
        QCOMPARE(added.frames[0].body.size(), size_t(3));
        QCOMPARE(added.frames[4].body.size(), size_t(3));
        QCOMPARE(added.frames[2].body.size(), size_t(3));  // its own boxes, as before
        click("removeBox");
        QCOMPARE(saved().frames[0].body.size(), size_t(2));

        // A box dragged in the preview.
        size_t hit = om::AirDocument::parse(original).boxBlocks(punch.elementLines[2])[0].boxes[0];
        window.setTick(punch.animation.startOf(2));
        emit window.findChild<om::editor::Preview*>()->boxChanged(static_cast<qsizetype>(hit),
                                                                  om::Box{20, -85, 70, -70});

        // Actions: one added and chosen, a number already used refused, and the added one removed.
        int count = actions->count();
        window.addAction(9999);
        QCOMPARE(actions->count(), count + 1);
        QVERIFY(actions->currentItem()->text().startsWith("9999"));
        window.addAction(200);
        QCOMPARE(actions->count(), count + 1);
        click("removeAction");
        QCOMPARE(actions->count(), count);
        QVERIFY(actions->currentRow() >= 0);

        // In the end only the dragged box's line differs.
        om::Animation last = saved();
        QCOMPARE(differentLines(original, om::readFile(folder / "kfm.air")), 1);
        QCOMPARE(last.frames[2].attack.size(), size_t(1));
        QVERIFY(last.frames[2].attack[0] == (om::Box{20, -85, 70, -70}));
        std::filesystem::remove_all(folder);
    }

    void choosesPalettesAndOwnBoxes() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_palettes";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(QString::fromStdString((folder / "kfm.def").string())));
        window.selectAction(0);
        auto* preview = window.findChild<om::editor::Preview*>();
        auto* palettes = window.findChild<QComboBox*>("palette");
        QCOMPARE(palettes->count(), 6);  // pal1 to pal6 of kfm.def
        QCOMPARE(palettes->currentData().toInt(), 6);  // pal.defaults' first

        // Another palette draws the sprite in other colors.
        QImage before = preview->grab().toImage();
        window.choosePalette(3);
        QCOMPARE(palettes->currentData().toInt(), 3);
        QVERIFY(preview->grab().toImage() != before);

        // Own boxes: the first element of action 200 gets a copy of the default boxes, which the game reads the same.
        const std::string original = om::readFile(folder / "kfm.air");
        const om::AirDocument::Action punch = *om::AirDocument::parse(original).action(200);
        window.selectAction(200);
        window.setTick(0);
        window.findChild<QPushButton*>("ownBoxes")->click();
        actionWith(window, QKeySequence::Save)->trigger();
        om::AirDocument saved = om::AirDocument::parse(om::readFile(folder / "kfm.air"));
        std::optional<om::AirDocument::Action> after = saved.action(200);
        QVERIFY(after->animation == punch.animation);
        QVERIFY(!saved.boxBlocks(after->elementLines[0])[0].isDefault);
        QVERIFY(saved.boxBlocks(after->elementLines[1])[0].isDefault);
        actionWith(window, QKeySequence::Undo)->trigger();
        actionWith(window, QKeySequence::Save)->trigger();
        QCOMPARE(om::readFile(folder / "kfm.air"), original);
        std::filesystem::remove_all(folder);
    }

    void picksBoxesWithTheMouse() {
        // At 400 x 300 the character's position is at (200, 225), and a character pixel is 2 screen pixels.
        om::editor::Preview preview;
        preview.resize(400, 300);
        auto at = [](double x, double y) { return QPointF(200 + 2 * x, 225 + 2 * y); };
        const om::Box body{-15, -80, 15, 0}, attack{10, -70, 40, -55};
        auto show = [&](bool flipH) {
            om::Frame frame;
            frame.flipH = flipH;
            preview.setFrame(QImage(), QPoint(), frame, {{body, false, true, 10}, {attack, true, false, 20}});
        };
        show(false);
        QSignalSpy selected(&preview, &om::editor::Preview::boxSelected);
        QSignalSpy changed(&preview, &om::editor::Preview::boxChanged);
        QSignalSpy offset(&preview, &om::editor::Preview::offsetDragged);
        auto lastChange = [&] {
            return std::make_pair(changed.last().at(0).value<qsizetype>(), changed.last().at(1).value<om::Box>());
        };

        // Inside the attack box, which overlaps the body one and is drawn on top: it moves.
        drag(preview, at(25, -62), at(35, -58));
        QCOMPARE(selected.last().at(0).value<qsizetype>(), qsizetype(20));
        QCOMPARE(lastChange().first, qsizetype(20));
        QVERIFY(lastChange().second == (om::Box{20, -66, 50, -51}));
        drag(preview, at(12, -60), at(12, -60));  // where both are: the attack box, and no change without moving
        QCOMPARE(selected.last().at(0).value<qsizetype>(), qsizetype(20));
        QCOMPARE(changed.count(), 1);

        // A corner resizes, the opposite one staying.
        drag(preview, at(41, -54), at(46, -49));  // a pixel off the corner still takes it
        QVERIFY(lastChange().second == (om::Box{10, -70, 45, -50}));
        drag(preview, at(-15, -80), at(-20, -90));  // the body box's top left corner
        QCOMPARE(lastChange().first, qsizetype(10));
        QVERIFY(lastChange().second == (om::Box{-20, -90, 15, 0}));

        // Missing every box drags the sprite.
        drag(preview, at(-100, -100), at(-97, -98));
        QCOMPARE(selected.last().at(0).value<qsizetype>(), qsizetype(-1));
        QCOMPARE(offset.count(), 1);
        QCOMPARE(offset.last().at(0).toInt(), 3);
        QCOMPARE(offset.last().at(1).toInt(), 2);

        // With H flip the attack box is shown mirrored, at -40 to -10, and goes back to the file's coordinates.
        show(true);
        drag(preview, at(-25, -62), at(-15, -62));
        QCOMPARE(lastChange().first, qsizetype(20));
        QVERIFY(lastChange().second == (om::Box{0, -70, 30, -55}));

        // Hidden boxes can't be picked.
        preview.setShowBoxes(false);
        int changes = changed.count();
        drag(preview, at(-25, -62), at(-20, -62));
        QCOMPARE(selected.last().at(0).value<qsizetype>(), qsizetype(-1));
        QCOMPARE(changed.count(), changes);
    }

    void movesElements() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_move";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(QString::fromStdString((folder / "kfm.def").string())));
        const std::string original = om::readFile(folder / "kfm.air");
        const om::Animation punch = om::loadAnimations(folder / "kfm.air").at(200);
        auto* table = window.findChild<QTableWidget*>("elements");
        auto save = [&] { actionWith(window, QKeySequence::Save)->trigger(); };

        // The fourth element of action 200 goes before the third, which keeps its own boxes.
        window.selectAction(200);
        window.setTick(punch.startOf(3));
        window.findChild<QPushButton*>("moveElementUp")->click();
        QCOMPARE(table->item(2, om::AirDocument::Number)->text(), QString("1"));
        QCOMPARE(table->item(3, om::AirDocument::Number)->text(), QString("2"));
        QCOMPARE(table->currentRow(), 2);  // the moved element stays shown
        save();
        om::Animation swapped = punch;
        std::swap(swapped.frames[2], swapped.frames[3]);
        QVERIFY(om::loadAnimations(folder / "kfm.air").at(200) == swapped);

        // Back down gives back the file; the first element can't go up.
        window.findChild<QPushButton*>("moveElementDown")->click();
        window.setTick(0);
        window.findChild<QPushButton*>("moveElementUp")->click();
        save();
        QCOMPARE(om::readFile(folder / "kfm.air"), original);
        std::filesystem::remove_all(folder);
    }

    void blendsAsTheGame() {
        // A 4 x 4 sprite of one color, its axis in the middle, drawn 50 pixels above the position: at 400 x 300 and
        // twice the size it covers (196, 121) to (204, 129).
        om::editor::Preview preview;
        preview.resize(400, 300);
        QImage sprite(4, 4, QImage::Format_ARGB32);
        sprite.fill(qRgb(30, 10, 20));
        const QRgb background = qRgb(40, 42, 48);
        bool backgroundKept = true;  // away from the sprite, the background as it was
        auto drawn = [&](bool additive, bool subtractive, int alpha) {
            om::Frame frame;
            frame.y = -50;
            frame.additive = additive;
            frame.subtractive = subtractive;
            frame.alpha = alpha;
            preview.setFrame(sprite, QPoint(2, 2), frame, {});
            QImage shot = preview.grab().toImage();
            backgroundKept = backgroundKept && shot.pixel(20, 20) == background;
            return shot.pixel(198, 125) & 0xFFFFFFu;  // off the vertical line through the position
        };
        // Video::plot's arithmetic, channel by channel, with the sprite's color c over the background's t.
        auto game = [&](bool additive, bool subtractive, int alpha) {
            auto channel = [&](int c, int t) {
                if (!additive && !subtractive && alpha >= 255) return c;
                int source = c * alpha / 255;
                return std::clamp(additive      ? t + source
                                  : subtractive ? t - source
                                                : source + t * (255 - alpha) / 255,
                                  0, 255);
            };
            return qRgb(channel(30, 40), channel(10, 42), channel(20, 48)) & 0xFFFFFFu;
        };
        QCOMPARE(drawn(false, false, 255), qRgb(30, 10, 20) & 0xFFFFFFu);
        QCOMPARE(drawn(true, false, 255), qRgb(70, 52, 68) & 0xFFFFFFu);
        QCOMPARE(drawn(false, true, 255), qRgb(10, 32, 28) & 0xFFFFFFu);
        QCOMPARE(drawn(false, false, 128), game(false, false, 128));
        QCOMPARE(drawn(true, false, 128), game(true, false, 128));
        QCOMPARE(drawn(false, true, 64), game(false, true, 64));
        QVERIFY(backgroundKept);
    }

    void addsActionsInNumberOrder() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_order";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(QString::fromStdString((folder / "kfm.def").string())));
        const std::string original = om::readFile(folder / "kfm.air");
        auto* actions = window.findChild<QListWidget*>("actions");

        // 106 goes before the first action numbered higher in the file, 170, after 105 and above 170's comments;
        // 99999 at the end.
        window.addAction(106);
        int row = actions->currentRow();
        QVERIFY(actions->item(row)->text().startsWith("106 "));
        QVERIFY(actions->item(row - 1)->text().startsWith("105 "));
        QVERIFY(actions->item(row + 1)->text().startsWith("170 "));
        window.addAction(99999);
        QCOMPARE(actions->currentRow(), actions->count() - 1);
        actionWith(window, QKeySequence::Save)->trigger();
        om::AirDocument saved = om::AirDocument::load(folder / "kfm.air");
        QVERIFY(saved.action(105)->line < saved.action(106)->line);
        QVERIFY(saved.action(106)->line < saved.action(170)->line);
        auto animations = saved.animations();
        QCOMPARE(animations.erase(106) + animations.erase(99999), size_t(2));
        QVERIFY(animations == om::loadAnimations("data/chars/kfm/kfm.air"));

        // Removing both gives back the file.
        window.selectAction(106);
        window.findChild<QPushButton*>("removeAction")->click();
        window.selectAction(99999);
        window.findChild<QPushButton*>("removeAction")->click();
        actionWith(window, QKeySequence::Save)->trigger();
        QCOMPARE(om::readFile(folder / "kfm.air"), original);
        std::filesystem::remove_all(folder);
    }

    void showsAirProblems() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_air_problems";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        // Action 0's first element shows a sprite that isn't there.
        std::string air = om::readFile(folder / "kfm.air");
        size_t header = air.find("[Begin Action 0]");
        size_t element = air.find("\n0,", header) + 1;
        air.replace(element, 2, "9999,");
        std::ofstream(folder / "kfm.air", std::ios::binary) << air;
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(QString::fromStdString((folder / "kfm.def").string())));
        auto* actions = window.findChild<QListWidget*>("actions");
        auto* elements = window.findChild<QTableWidget*>("elements");
        const QColor red(0xc0, 0x30, 0x30);
        window.selectAction(0);
        QListWidgetItem* item = actions->currentItem();
        QVERIFY(item->toolTip().contains("sprite 9999,"));
        QCOMPARE(item->foreground().color(), red);
        QVERIFY(elements->verticalHeaderItem(0)->toolTip().contains("isn't in the SFF"));
        QCOMPARE(elements->item(0, 0)->foreground().color(), red);
        QVERIFY(elements->verticalHeaderItem(1)->toolTip().isEmpty());
        QVERIFY(actions->item(actions->currentRow() + 1)->toolTip().isEmpty());
        std::filesystem::remove_all(folder);
    }

    void opensAFolderNamedInAnyScript() {
        // Greek and Japanese are in no Windows ANSI code page of a Western system: the folder opens all the same.
        std::filesystem::path folder = std::filesystem::temp_directory_path() / u8"om_editor_kfm_ελληνικά_テスト";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        window.selectAction(200);
        QCOMPARE(window.findChild<QTableWidget*>("elements")->rowCount(), 5);
        QVERIFY(window.statusBar()->currentMessage().contains(QString::fromUtf8("ελληνικά_テスト")));
        actionWith(window, QKeySequence::Save)->trigger();
        QCOMPARE(om::readFile(folder / "kfm.air"), om::readFile("data/chars/kfm/kfm.air"));
        std::filesystem::remove_all(folder);
    }

    void editsTheDef() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_def";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        const std::string def = om::readFile(folder / "kfm.def");
        const std::string air = om::readFile(folder / "kfm.air");
        auto field = [&](const QString& name) { return window.findChild<QLineEdit*>("def/" + name); };
        auto status = [&](const QString& key) { return window.findChild<QLabel*>("def/files/" + key + "/status"); };
        auto type = [&](const QString& name, const QString& text) {
            QLineEdit* line = field(name);
            line->setText(text);
            emit line->editingFinished();
        };
        auto save = [&] { actionWith(window, QKeySequence::Save)->trigger(); };
        auto undo = [&] { actionWith(window, QKeySequence::Undo)->trigger(); };
        auto* palettes = window.findChild<QComboBox*>("palette");

        // The fields as written, quotes and all, and the files found as the game finds them.
        QCOMPARE(field("info/name")->text(), QString("\"Kung Fu Man\""));
        QCOMPARE(field("files/pal7")->text(), QString());
        QCOMPARE(status("sprite")->text(), QString("found"));
        QVERIFY(status("stcommon")->text().startsWith("not in the character's folder"));

        // The storyboards in [Arcade], found as the game finds them: without their quotes.
        auto arcade = [&](const QString& key) { return window.findChild<QLabel*>("def/arcade/" + key + "/status"); };
        QCOMPARE(field("arcade/intro.storyboard")->text(), QString("intro.def"));
        QCOMPARE(arcade("intro.storyboard")->text(), QString("found"));
        QCOMPARE(arcade("ending.storyboard")->text(), QString("found"));
        type("arcade/ending.storyboard", "\"the end.def\"");
        QCOMPARE(arcade("ending.storyboard")->text(), QString("not found"));
        std::filesystem::copy(folder / "ending.def", folder / "the end.def");
        type("arcade/ending.storyboard", "the end.def");
        QCOMPARE(arcade("ending.storyboard")->text(), QString("found"));
        type("arcade/intro.storyboard", "");
        QCOMPARE(arcade("intro.storyboard")->text(), QString());
        undo();
        undo();
        undo();
        QCOMPARE(field("arcade/ending.storyboard")->text(), QString("ending.def"));
        QCOMPARE(field("arcade/intro.storyboard")->text(), QString("intro.def"));

        // A value changes its line only, comment kept; the AIR isn't touched.
        type("info/name", "\"Kung Fu Woman\"");
        save();
        std::string saved = om::readFile(folder / "kfm.def");
        QCOMPARE(differentLines(def, saved), 1);
        QVERIFY(saved.find("name = \"Kung Fu Woman\"        ;Name of character") != std::string::npos);
        QCOMPARE(om::readFile(folder / "kfm.air"), air);

        // Palettes follow the DEF at once: one that exists joins the list, one that doesn't is marked.
        QCOMPARE(palettes->count(), 6);
        type("files/pal7", "kfm3.act");
        QCOMPARE(status("pal7")->text(), QString("found"));
        QCOMPARE(palettes->count(), 7);
        type("files/pal8", "nowhere.act");
        QCOMPARE(status("pal8")->text(), QString("not found"));
        QCOMPARE(palettes->count(), 7);
        type("files/cmd", "");
        QCOMPARE(status("cmd")->text(), QString("required"));

        // A ';' would cut the value when the game reads it: refused, the field back as it was.
        type("info/author", "\"Elec;byte\"");
        QCOMPARE(field("info/author")->text(), QString("\"Elecbyte\""));

        // One undo stack for both files, in the order the edits were made.
        emit window.findChild<om::editor::Preview*>()->offsetDragged(3, 0);
        undo();  // the drag, the last edit: the DEF's are still there
        QCOMPARE(field("files/cmd")->text(), QString());
        QCOMPARE(palettes->count(), 7);
        undo();  // cmd
        undo();  // pal8
        undo();  // pal7
        QCOMPARE(palettes->count(), 6);
        undo();  // name
        QCOMPARE(field("info/name")->text(), QString("\"Kung Fu Man\""));
        save();
        QCOMPARE(om::readFile(folder / "kfm.def"), def);
        QCOMPARE(om::readFile(folder / "kfm.air"), air);
        std::filesystem::remove_all(folder);
    }

    void editsStates() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_states";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        const std::string cns = om::readFile(folder / "kfm.cns");
        const std::string cmd = om::readFile(folder / "kfm.cmd");
        auto* page = window.findChild<om::editor::StatesPage*>();
        auto* files = window.findChild<QComboBox*>("statesFile");
        auto* states = window.findChild<QListWidget*>("states");
        auto* controllers = window.findChild<QListWidget*>("controllers");
        auto* entries = window.findChild<QTableWidget*>("entries");
        auto* tabs = window.findChild<QTabWidget*>();
        auto click = [&](const char* name) { window.findChild<QPushButton*>(name)->click(); };
        auto save = [&] { actionWith(window, QKeySequence::Save)->trigger(); };
        auto undo = [&] { actionWith(window, QKeySequence::Undo)->trigger(); };
        auto valueOf = [&](const QString& key) {
            for (int row = 0; row < entries->rowCount(); ++row)
                if (entries->item(row, 0)->text() == key) return row;
            return -1;
        };

        // kfm.def names kfm.cns as cns and st: it is read once, then kfm.cmd.
        QCOMPARE(files->count(), 2);
        QCOMPARE(files->itemText(0), QString("kfm.cns"));
        QCOMPARE(files->itemText(1), QString("kfm.cmd"));
        QVERIFY(page->showState(200));
        int punch = states->currentRow();
        QCOMPARE(states->item(punch)->text(), QString("Statedef 200"));
        QCOMPARE(controllers->currentRow(), 1);
        QCOMPARE(controllers->count(), 4);  // the parameters, HitDef, PlaySnd, ChangeState
        QCOMPARE(controllers->item(1)->text(), QString("hitdef — 1"));
        page->selectController(2);
        QCOMPARE(entries->item(0, 0)->text(), QString("type"));

        // A value: its line only changes, and the game reads it.
        int value = valueOf("value");
        entries->item(value, 1)->setText("1, 0");
        save();
        std::string saved = om::readFile(folder / "kfm.cns");
        QCOMPARE(differentLines(cns, saved), 1);
        QVERIFY(saved.find("value = 1, 0") != std::string::npos);
        QCOMPARE(om::readFile(folder / "kfm.cmd"), cmd);

        // A ';' is refused, the value back as it was.
        entries->item(value, 1)->setText("2; 0");
        QCOMPARE(entries->item(value, 1)->text(), QString("1, 0"));

        // An entry, a controller moved and one added and removed.
        page->addEntry("triggerall", "Var(1) = 0");
        QVERIFY(valueOf("triggerall") >= 0);
        click("moveControllerDown");
        QCOMPARE(controllers->currentRow(), 3);
        QCOMPARE(controllers->item(2)->text(), QString("changestate — 7"));
        QCOMPARE(controllers->item(3)->text(), QString("playsnd — 1"));
        click("addController");
        QCOMPARE(controllers->count(), 5);
        QCOMPARE(controllers->currentRow(), 4);
        QCOMPARE(controllers->item(4)->text(), QString("null"));
        click("removeController");
        QCOMPARE(controllers->count(), 4);
        save();
        om::StatesDocument moved = om::StatesDocument::load(folder / "kfm.cns");
        auto types = [](const om::StatesDocument::State& s) {
            std::vector<std::string> out;
            for (const auto& c : s.controllers) out.push_back(c.type);
            return out;
        };
        QVERIFY(types(moved.states()[punch]) == (std::vector<std::string>{"hitdef", "changestate", "playsnd"}));

        // Undo, from another tab, goes back to this one and through the edits; the files come back.
        tabs->setCurrentIndex(0);
        undo();  // remove
        QCOMPARE(tabs->currentWidget(), static_cast<QWidget*>(page));
        QCOMPARE(controllers->count(), 5);
        undo();  // add
        undo();  // move
        undo();  // entry
        undo();  // value
        save();
        QCOMPARE(om::readFile(folder / "kfm.cns"), cns);
        QCOMPARE(om::readFile(folder / "kfm.cmd"), cmd);
        std::filesystem::remove_all(folder);
    }

    void convertsImagesToSprites() {
        om::SpriteFile sff;
        sff.load("data/chars/kfm/kfm.sff");
        std::shared_ptr<om::Palette> shared = om::editor::sharedPalette(sff);
        QVERIFY(shared);
        const om::Sprite& standing = *sff.find(0, 0);
        QString error;

        // The colors of a shared sprite, in the character's palette: shared again, the same colors.
        auto again = om::editor::spriteFromImage(imageOf(standing), shared, 1, error);
        QVERIFY(again);
        QVERIFY(again->shared && again->palette == shared);
        QCOMPARE(om::spriteColors(*again), om::spriteColors(standing));
        QCOMPARE(again->axisX, standing.width / 2);
        QCOMPARE(again->axisY, standing.height);

        // A paletted image keeps its indices.
        QImage indexed(standing.width, standing.height, QImage::Format_Indexed8);
        QList<QRgb> table;
        for (int i = 0; i < 256; ++i) table << (*shared)[i];
        indexed.setColorTable(table);
        for (int y = 0; y < standing.height; ++y)
            std::copy_n(standing.pixels.begin() + y * standing.width, standing.width, indexed.scanLine(y));
        auto same = om::editor::spriteFromImage(indexed, shared, 1, error);
        QVERIFY(same && same->shared);
        QCOMPARE(same->pixels, standing.pixels);
        uint8_t used = *std::find_if(standing.pixels.begin(), standing.pixels.end(), [](uint8_t i) { return i; });
        table[used] = qRgb(1, 2, 3);  // another color at an index used: a palette of its own
        indexed.setColorTable(table);
        auto recolored = om::editor::spriteFromImage(indexed, shared, 1, error);
        QVERIFY(recolored && !recolored->shared && recolored->palette != shared);
        QCOMPARE(recolored->pixels, standing.pixels);
        QCOMPARE((*recolored->palette)[used], 0xFF010203u);

        // Colors outside the palette: a palette of their own, up to 255, transparency kept.
        auto own = om::editor::spriteFromImage(manyColors(20, 10, 255), shared, 1, error);
        QVERIFY(own && !own->shared && !own->truecolor());
        QCOMPARE(om::spriteColors(*own),
                 om::spriteColors(*om::editor::spriteFromImage(manyColors(20, 10, 255), nullptr, 1, error)));
        QImage back = imageOf(*own);
        QCOMPARE(back.pixel(0, 0), 0u);
        QCOMPARE(back, manyColors(20, 10, 255));

        // More: SFF v2 keeps the colors, SFF v1 can't.
        QVERIFY(!om::editor::spriteFromImage(manyColors(20, 20, 300), shared, 1, error));
        QVERIFY(error.contains("255 colors"));
        auto truecolor = om::editor::spriteFromImage(manyColors(20, 20, 300), shared, 2, error);
        QVERIFY(truecolor && truecolor->truecolor());
        QCOMPARE(imageOf(*truecolor), manyColors(20, 20, 300));

        QVERIFY(!om::editor::spriteFromImage(QImage(), shared, 1, error));
    }

    void editsSprites() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_sprites";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::SpriteFile original;
        original.load(folder / "kfm.sff");
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        om::editor::SpritesPage* page = window.spritesPage();
        auto* table = page->findChild<QTableWidget*>("sprites");
        QCOMPARE(table->rowCount(), static_cast<int>(original.size()));
        QAction* undo = actionWith(window, QKeySequence::Undo);
        QAction* redo = actionWith(window, QKeySequence::Redo);

        // Added at the end; undone and redone.
        QString error;
        QVERIFY(page->importImage(manyColors(12, 8, 40), 9999, 0, error));
        QCOMPARE(table->rowCount(), static_cast<int>(original.size()) + 1);
        QCOMPARE(table->item(table->currentRow(), om::editor::SpritesPage::Group)->text(), QString("9999"));
        QVERIFY(window.windowTitle().contains('*'));
        undo->trigger();
        QCOMPARE(table->rowCount(), static_cast<int>(original.size()));
        QVERIFY(!window.windowTitle().contains('*'));
        redo->trigger();
        QCOMPARE(page->image(9999, 0), manyColors(12, 8, 40));

        // Replaced in place, keeping the axis; the Animations tab shows the new one.
        const om::Sprite& standing = *original.find(0, 0);
        QVERIFY(page->importImage(manyColors(30, 60, 5), 0, 0, error));
        int at = table->currentRow();
        QCOMPARE(at, static_cast<int>(original.find(0, 0) - original.sprites().data()));
        QCOMPARE(table->item(at, om::editor::SpritesPage::Width)->text(), QString("30"));
        QCOMPARE(table->item(at, om::editor::SpritesPage::AxisX)->text(), QString::number(standing.axisX));

        // The axis and the number in the table; a number taken is refused.
        table->item(at, om::editor::SpritesPage::AxisY)->setText("50");
        QCOMPARE(table->item(at, om::editor::SpritesPage::AxisY)->text(), QString("50"));
        int last = table->rowCount() - 1;
        table->item(last, om::editor::SpritesPage::Number)->setText("0");  // 9999,0 is itself
        table->item(last, om::editor::SpritesPage::Group)->setText("0");   // 0,0 is there
        QCOMPARE(table->item(last, om::editor::SpritesPage::Group)->text(), QString("9999"));
        table->item(last, om::editor::SpritesPage::Number)->setText("7");
        QCOMPARE(table->item(last, om::editor::SpritesPage::Number)->text(), QString("7"));
        table->item(last, om::editor::SpritesPage::AxisX)->setText("x");
        QCOMPARE(table->item(last, om::editor::SpritesPage::AxisX)->text(), QString("6"));

        // Removed, from the middle: the row after it is chosen.
        page->select(5, 0);
        int row = table->currentRow();
        QString next = table->item(row + 1, om::editor::SpritesPage::Group)->text() + "," +
                       table->item(row + 1, om::editor::SpritesPage::Number)->text();
        page->removeSprite();
        QCOMPARE(table->item(table->currentRow(), om::editor::SpritesPage::Group)->text() + "," +
                     table->item(table->currentRow(), om::editor::SpritesPage::Number)->text(),
                 next);
        undo->trigger();
        QCOMPARE(table->item(row, om::editor::SpritesPage::Group)->text(), QString("5"));
        redo->trigger();

        // Saved as SFF v1, as it was; the engine reads the sprites as edited, and the others as they were.
        actionWith(window, QKeySequence::Save)->trigger();
        QVERIFY(!window.windowTitle().contains('*'));
        om::SpriteFile saved;
        saved.load(folder / "kfm.sff");
        QCOMPARE(saved.version(), 1);
        QCOMPARE(saved.size(), original.size());  // one added, one removed
        QVERIFY(!saved.find(5, 0) && !saved.find(9999, 0));
        QCOMPARE(imageOf(*saved.find(9999, 7)), manyColors(12, 8, 40));
        QCOMPARE(saved.find(0, 0)->axisY, 50);
        QCOMPARE(imageOf(*saved.find(0, 0)), manyColors(30, 60, 5));
        for (const om::Sprite& sprite : original.sprites()) {
            if ((sprite.group == 0 && sprite.number == 0) || (sprite.group == 5 && sprite.number == 0)) continue;
            const om::Sprite* after = saved.find(sprite.group, sprite.number);
            QVERIFY(after);
            QCOMPARE(after->shared, sprite.shared);
            QCOMPARE(om::spriteColors(*after), om::spriteColors(sprite));
        }

        // An SFF v2 keeps more than 255 colors, and stays v2.
        original.save(folder / "kfm.sff", 2);
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        QVERIFY(window.spritesPage()->importImage(manyColors(20, 20, 300), 9000, 1, error));
        actionWith(window, QKeySequence::Save)->trigger();
        saved.load(folder / "kfm.sff");
        QCOMPARE(saved.version(), 2);
        QVERIFY(saved.find(9000, 1)->truecolor());
        QCOMPARE(imageOf(*saved.find(9000, 1)), manyColors(20, 20, 300));
        for (const om::Sprite& sprite : original.sprites()) {
            if (sprite.group == 9000 && sprite.number == 1) continue;
            const om::Sprite* after = saved.find(sprite.group, sprite.number);
            QVERIFY(after);
            QCOMPARE(after->shared, sprite.shared);
            QCOMPARE(om::spriteColors(*after), om::spriteColors(sprite));
        }
        std::filesystem::remove_all(folder);
    }

    void editsSounds() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_sounds";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::SoundFile original;
        original.load(folder / "kfm.snd");
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        om::editor::SoundsPage* page = window.soundsPage();
        auto* table = page->findChild<QTableWidget*>("sounds");
        QCOMPARE(table->rowCount(), static_cast<int>(original.waves.size()));

        // Each sound's format and length.
        auto info = om::editor::waveInfo(original.waves.begin()->second);
        QVERIFY(info);
        QVERIFY(info->rate > 0 && info->seconds > 0);
        QVERIFY(!om::editor::waveInfo({'R', 'I', 'F', 'F'}));

        QString error;
        QVERIFY(!page->importWave("not a wave", 99, 0, error));
        QVERIFY(page->importWave(wave(11025, 5513), 99, 0, error));
        int row = table->currentRow();
        QCOMPARE(table->item(row, om::editor::SoundsPage::Format)->text(), QString("PCM 16-bit, 11025 Hz, mono"));
        QCOMPARE(table->item(row, om::editor::SoundsPage::Length)->text(), QString("0.50 s"));
        table->item(row, om::editor::SoundsPage::Number)->setText("3");
        QCOMPARE(table->item(table->currentRow(), om::editor::SoundsPage::Number)->text(), QString("3"));
        const auto first = original.waves.begin()->first;
        page->select(first.first, first.second);
        page->removeSound();
        QCOMPARE(table->rowCount(), static_cast<int>(original.waves.size()));
        actionWith(window, QKeySequence::Undo)->trigger();
        QCOMPARE(table->rowCount(), static_cast<int>(original.waves.size()) + 1);
        actionWith(window, QKeySequence::Redo)->trigger();

        actionWith(window, QKeySequence::Save)->trigger();
        om::SoundFile saved;
        saved.load(folder / "kfm.snd");
        QByteArray made = wave(11025, 5513);
        QCOMPARE(saved.waves.at({99, 3}), std::vector<uint8_t>(made.begin(), made.end()));
        QVERIFY(!saved.waves.contains(first));
        for (const auto& [key, bytes] : original.waves)
            if (key != first) QCOMPARE(saved.waves.at(key), bytes);
        std::filesystem::remove_all(folder);
    }

    void showsTheVersion() {
        // Help > About, with the version the build describes.
        om::editor::MainWindow window;
        QAction* about = nullptr;
        for (QAction* action : window.findChildren<QAction*>())
            if (action->text().contains("About")) about = action;
        QVERIFY(about);
        about->trigger();
        auto* box = window.findChild<QMessageBox*>("about");
        QVERIFY(box);
        QVERIFY(!QString(OM_VERSION).isEmpty());
        QVERIFY(box->text().contains(OM_VERSION));
        box->close();
    }

    void findsTheStagesInAFolder() {
        // A stages folder with a character in it too, as an uploaded MUGEN folder has: only the stage is found.
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_stages";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder / "more");
        std::filesystem::copy("data/stages/dojo.def", folder / "dojo.def");
        std::filesystem::copy("data/stages/dojo.def", folder / "more" / "again.def");
        std::filesystem::copy("data/chars/kfm/kfm.def", folder / "kfm.def");
        std::filesystem::copy("data/chars/kfm/intro.def", folder / "intro.def");
        auto found = om::editor::findStages(folder);
        QCOMPARE(found.size(), size_t(2));
        QCOMPARE(found[0], folder / "dojo.def");
        QCOMPARE(found[1], folder / "more" / "again.def");
        QVERIFY(om::editor::findStages(folder / "nosuch").empty());
        std::filesystem::remove_all(folder);
    }

    void showsStateProblems() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_problems";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        auto* page = window.findChild<om::editor::StatesPage*>();
        auto* states = window.findChild<QListWidget*>("states");
        auto* controllers = window.findChild<QListWidget*>("controllers");
        auto* entries = window.findChild<QTableWidget*>("entries");
        auto undo = [&] { actionWith(window, QKeySequence::Undo)->trigger(); };
        auto rowOf = [&](const QString& key) {
            for (int row = 0; row < entries->rowCount(); ++row)
                if (entries->item(row, 0)->text() == key) return row;
            return -1;
        };
        const QColor red(0xc0, 0x30, 0x30);
        auto marked = [&](auto* item) { return item->foreground().color() == red; };

        // Kung Fu Man has none.
        QVERIFY(page->showState(200));
        int punch = states->currentRow();
        for (int i = 0; i < states->count(); ++i) QVERIFY(!marked(states->item(i)));

        // A type the game doesn't know: the controller, its statedef and the entry, with where and what.
        page->selectController(2);
        int type = rowOf("type");
        QVERIFY(type >= 0);
        entries->item(type, 1)->setText("MadeUp");
        QVERIFY(marked(states->item(punch)));
        QVERIFY(marked(controllers->item(2)));
        QVERIFY(!marked(controllers->item(1)));
        QVERIFY(marked(entries->item(type, 1)));
        QVERIFY(controllers->item(2)->toolTip().contains("unknown controller 'madeup'"));
        QVERIFY(controllers->item(2)->toolTip().startsWith("Line "));

        // A trigger the game doesn't know, in an entry of its own.
        page->addEntry("trigger2", "GameTime > 1");
        int trigger = rowOf("trigger2");
        QVERIFY(trigger >= 0);
        QVERIFY(marked(entries->item(trigger, 0)));
        QVERIFY(entries->item(trigger, 1)->toolTip().contains("unknown trigger 'gametime'"));
        QVERIFY(!marked(entries->item(rowOf("trigger1"), 1)));

        // Undone, they go.
        undo();
        undo();
        QVERIFY(!marked(states->item(punch)));
        QVERIFY(!marked(controllers->item(2)));
        std::filesystem::remove_all(folder);
    }

    void triesCommands() {
        using om::editor::activeTicks;
        using om::editor::parseTicks;
        QString error;
        QCOMPARE(parseTicks("D, DF, F, x", &error).size(), size_t(4));
        auto held = parseTicks("F*3 . x+y", &error);
        QVERIFY(error.isEmpty());
        QCOMPARE(held.size(), size_t(5));
        QCOMPARE(held[0], uint16_t(om::KeyRight));
        QCOMPARE(held[3], uint16_t(0));
        QCOMPARE(held[4], uint16_t(om::KeyX | om::KeyY));
        QVERIFY(parseTicks("D, Q", &error).empty() && error.contains("no such key"));
        QVERIFY(parseTicks("F*0", &error).empty() && error.contains("1 to 600"));

        // As the game reads them: a quarter circle fires on the button's tick only, with buffer time 1.
        auto qcf = om::parseCommand("QCF_x", "~D, DF, F, x", 15, 1);
        QCOMPARE(activeTicks(qcf, parseTicks("D, DF, F, x", &error)), std::vector<int>{4});
        QCOMPARE(activeTicks(qcf, parseTicks("D, DF, F, x*3", &error)), std::vector<int>{4});
        QCOMPARE(activeTicks(qcf, parseTicks("D, DF, B, x", &error)), std::vector<int>{});
        // A double tap needs the key let go in between; held through, it's one press.
        auto dash = om::parseCommand("FF", "F, F", 10, 1);
        QCOMPARE(activeTicks(dash, parseTicks("F . F", &error)), std::vector<int>{3});
        QCOMPARE(activeTicks(dash, parseTicks("F F", &error)), std::vector<int>{});
        QCOMPARE(activeTicks(dash, parseTicks("F .*10 F", &error)), std::vector<int>{});
        auto hold = om::parseCommand("holdfwd", "/F", 15, 1);
        std::vector<int> holding = activeTicks(hold, parseTicks("F*3 . DF", &error));
        QCOMPARE(om::editor::tickList(holding), QString("1-3"));
        QCOMPARE(om::editor::tickList({2, 4, 5, 6, 9}), QString("2, 4-6, 9"));

        // In the tab: the column tells, per command, and a key it doesn't know is said.
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter("data/chars/kfm/kfm.def"));
        auto* table = window.findChild<QTableWidget*>("commands");
        auto* keys = window.findChild<QLineEdit*>("tryKeys");
        auto* note = window.findChild<QLabel*>("tryNote");
        using Column = om::editor::CommandsPage::Column;
        auto activeOf = [&](const QString& name) {
            for (int row = 0; row < table->rowCount(); ++row)
                if (table->item(row, Column::Name)->text() == name) return table->item(row, Column::Active)->text();
            return QString("no such command");
        };
        keys->setText("D, DF, F, x");
        QCOMPARE(activeOf("QCF_x"), QString("4"));
        QCOMPARE(activeOf("x"), QString("4"));
        QCOMPARE(activeOf("FF"), QString("none"));
        QVERIFY(note->text().startsWith("4 tick"));
        keys->setText("D, DF, F, Q");
        QVERIFY(note->text().contains("no such key"));
        QCOMPARE(activeOf("QCF_x"), QString());
    }

    void editsCommands() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_commands";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        const std::filesystem::path file = folder / "kfm.cmd";
        const std::string cmd = om::readFile(file);
        auto* table = window.findChild<QTableWidget*>("commands");
        auto* defaultTime = window.findChild<QLineEdit*>("defaultTime");
        auto* states = window.findChild<om::editor::StatesPage*>();
        using Column = om::editor::CommandsPage::Column;
        auto cell = [&](int row, int column) { return table->item(row, column); };
        auto save = [&] { actionWith(window, QKeySequence::Save)->trigger(); };
        auto undo = [&] { actionWith(window, QKeySequence::Undo)->trigger(); };
        auto grey = [&](int row, int column) { return cell(row, column)->foreground().color() == QColor(Qt::gray); };

        // As the file has them: TripleKFPalm with its own time, its buffer time from [Defaults].
        QCOMPARE(table->rowCount(), static_cast<int>(om::loadCommands(file).size()));
        QCOMPARE(cell(0, Column::Name)->text(), QString("TripleKFPalm"));
        QCOMPARE(cell(0, Column::Time)->text(), QString("20"));
        QVERIFY(!grey(0, Column::Time));
        QCOMPARE(cell(0, Column::Buffer)->text(), QString("1"));
        QVERIFY(grey(0, Column::Buffer));
        QCOMPARE(defaultTime->text(), QString("15"));

        // Keys the game doesn't know: it says so. Then its own buffer time, and its time back to the default's.
        cell(0, Column::Keys)->setText("~D, DF, F, Q");
        QVERIFY(cell(0, Column::ReadAs)->text().startsWith("never fires"));
        cell(0, Column::Keys)->setText("~D, DF, F, x");
        QCOMPARE(cell(0, Column::ReadAs)->text(), QString("4 step(s)"));
        cell(0, Column::Buffer)->setText("3");
        QVERIFY(!grey(0, Column::Buffer));
        cell(0, Column::Time)->setText("");
        QCOMPARE(cell(0, Column::Time)->text(), QString("15"));
        QVERIFY(grey(0, Column::Time));
        defaultTime->setText("25");
        emit defaultTime->editingFinished();
        QCOMPARE(cell(0, Column::Time)->text(), QString("25"));
        cell(0, Column::Time)->setText("x");  // refused: not a number
        QCOMPARE(cell(0, Column::Time)->text(), QString("25"));

        // The States tab edits the same file: [Statedef -1]'s first controller. Both edits reach it.
        QVERIFY(states->showState(-1));
        auto* entries = window.findChild<QTableWidget*>("entries");
        int typeRow = -1;
        for (int row = 0; row < entries->rowCount(); ++row)
            if (entries->item(row, 0)->text().toLower() == "triggerall") typeRow = row;
        QVERIFY(typeRow >= 0);
        entries->item(typeRow, 1)->setText("command = \"TripleKFPalm\"");
        save();
        auto read = om::loadCommands(file);
        QCOMPARE(read[0].buffer, 3);
        QCOMPARE(read[0].time, 25);
        QCOMPARE(read[0].steps.size(), size_t(4));
        QVERIFY(om::readFile(file).find("triggerall = command = \"TripleKFPalm\"") != std::string::npos);

        // A command added after the last one, then removed.
        int rows = table->rowCount();
        window.findChild<QPushButton*>("addCommand")->click();
        QCOMPARE(table->rowCount(), rows + 1);
        QCOMPARE(table->currentRow(), rows);
        QCOMPARE(cell(rows, Column::Name)->text(), QString("new"));
        window.findChild<QPushButton*>("removeCommand")->click();
        QCOMPARE(table->rowCount(), rows);

        // Undo goes back through both tabs' edits; the file comes back.
        for (int i = 0; i < 8; ++i) undo();
        save();
        QCOMPARE(om::readFile(file), cmd);
        std::filesystem::remove_all(folder);
    }

    void editsConstants() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_constants";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        // The CMD, read after the CNS, sets life too: the game keeps the CNS's.
        {
            std::ofstream cmd(folder / "kfm.cmd", std::ios::app | std::ios::binary);
            cmd << "\n[Data]\nlife = 5\n";
        }
        om::editor::MainWindow window;
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        const std::filesystem::path file = folder / "kfm.cns";
        const std::string cns = om::readFile(file);
        auto* page = window.findChild<om::editor::ConstantsPage*>();
        auto* table = window.findChild<QTableWidget*>("constants");
        using Column = om::editor::ConstantsPage::Column;
        auto cell = [&](const char* key, int column) {
            int row = page->rowOf(key);
            return row < 0 ? nullptr : table->item(row, column);
        };
        auto engine = [&] {
            om::Character character;
            character.loadStates(file);
            return character.constants;
        };
        auto save = [&] { actionWith(window, QKeySequence::Save)->trigger(); };

        // As the game keeps them, with where each comes from; a constant no file sets is the game's own, in grey.
        QCOMPARE(cell("data.life", Column::Value)->text(), QString("1000"));
        QCOMPARE(cell("data.life", Column::From)->text(), QString("kfm.cns:12"));
        QCOMPARE(table->findItems("data.life", Qt::MatchExactly).size(), qsizetype(1));
        QVERIFY(page->rowOf("movement.down.bounce.groundlevel") >= 0);
        QCOMPARE(cell("movement.down.bounce.groundlevel", Column::Value)->text(), QString("12"));
        QCOMPARE(cell("movement.down.bounce.groundlevel", Column::From)->text(), QString("the game"));
        QCOMPARE(cell("movement.down.bounce.groundlevel", Column::Value)->foreground().color(), QColor(Qt::gray));

        // In place; then the game's own value written in the CNS; then a new one; then one removed.
        cell("data.life", Column::Value)->setText("900");
        cell("movement.down.bounce.groundlevel", Column::Value)->setText("14");
        QVERIFY(cell("movement.down.bounce.groundlevel", Column::From)->text().startsWith("kfm.cns:"));
        QVERIFY(cell("movement.down.bounce.groundlevel", Column::Value)->foreground().color() != QColor(Qt::gray));
        window.findChild<QLineEdit*>("newConstantKey")->setText("Data.Power");
        window.findChild<QLineEdit*>("newConstantValue")->setText("3000");
        window.findChild<QPushButton*>("setConstant")->click();
        QCOMPARE(cell("data.power", Column::Value)->text(), QString("3000"));
        QCOMPARE(table->currentRow(), page->rowOf("data.power"));
        cell("data.attack", Column::Value)->setText("");
        // Removed from the CNS, the game's own value shows again, greyed.
        QCOMPARE(cell("data.attack", Column::From)->text(), QString("the game"));
        QCOMPARE(cell("data.attack", Column::Value)->text(), QString("100"));
        // What each does, as the game reads it; a key it doesn't read says so.
        QVERIFY(cell("data.attack", Column::Use)->text().startsWith("Damage the character's hits do"));
        QVERIFY(cell("velocity.walk.fwd", Column::Use)->text().contains("state 20"));
        QVERIFY(cell("data.volume", Column::Use)->text().startsWith("Neither the game's code"));
        // Refused: not a constants section, and a value with ';'.
        page->setConstant("states.life", "1");
        cell("data.defence", Column::Value)->setText("1;2");
        QCOMPARE(cell("data.defence", Column::Value)->text(), QString("100"));

        save();
        auto read = engine();
        QCOMPARE(read["data.life"], std::string("900"));
        QCOMPARE(read["movement.down.bounce.groundlevel"], std::string("14"));
        QCOMPARE(read["data.power"], std::string("3000"));
        QVERIFY(!read.count("data.attack"));

        // Undo goes back through every edit, and the file comes back.
        for (int i = 0; i < 4; ++i) actionWith(window, QKeySequence::Undo)->trigger();
        save();
        QCOMPARE(om::readFile(file), cns);
        QCOMPARE(cell("data.attack", Column::Value)->text(), QString("100"));
        std::filesystem::remove_all(folder);
    }

    void findsTheCharacterInAFolder() {
        // As a folder uploaded in the browser: the character's DEF, not its storyboards' (which have no [Files]).
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_upload";
        std::filesystem::remove_all(folder);
        std::filesystem::create_directories(folder);
        std::filesystem::copy("data/chars/kfm", folder / "kfm", std::filesystem::copy_options::recursive);
        om::IniDocument::parse("[Files]\nanim = kfm.air\n").save(folder / "kfm" / "b.def");
        om::IniDocument::parse("[Files]\nanim =\n").save(folder / "kfm" / "a.def");
        QCOMPARE(om::editor::findCharacter(folder), folder / "kfm" / "kfm.def");
        // None named as its folder: the first DEF with an anim, in name order.
        std::filesystem::rename(folder / "kfm" / "kfm.def", folder / "kfm" / "zz.def");
        QCOMPARE(om::editor::findCharacter(folder), folder / "kfm" / "b.def");
        QVERIFY(om::editor::findCharacter(folder / "none").empty());
        std::filesystem::remove_all(folder);
    }

    void asksBeforeDroppingChanges() {
        std::filesystem::path folder = std::filesystem::temp_directory_path() / "om_editor_kfm_close";
        std::filesystem::remove_all(folder);
        std::filesystem::copy("data/chars/kfm", folder, std::filesystem::copy_options::recursive);
        const std::string cns = om::readFile(folder / "kfm.cns");
        om::editor::MainWindow window;
        window.show();
        QVERIFY(window.openCharacter(om::editor::textOf(folder / "kfm.def")));
        auto* page = window.findChild<om::editor::ConstantsPage*>();
        page->setConstant("data.life", "900");
        // The question doesn't block: Cancel keeps the window, Save writes and closes.
        auto answer = [&](QMessageBox::StandardButton button) {
            QMessageBox* box = nullptr;
            for (QWidget* w : QApplication::topLevelWidgets())
                if (auto* found = qobject_cast<QMessageBox*>(w); found && found->isVisible()) box = found;
            QVERIFY(box);
            box->button(button)->click();
        };
        QVERIFY(!window.close());
        answer(QMessageBox::Cancel);
        QVERIFY(window.isVisible());
        QCOMPARE(om::readFile(folder / "kfm.cns"), cns);
        QVERIFY(!window.close());
        answer(QMessageBox::Save);
        QVERIFY(!window.isVisible());
        QVERIFY(om::readFile(folder / "kfm.cns").find("life = 900") != std::string::npos);
        std::filesystem::remove_all(folder);
    }

    void refusesABrokenCharacter() {
        om::editor::MainWindow window;
        std::filesystem::path def = folder_ / "broken.def";
        om::IniDocument::parse("[Files]\ncmd = kfm.cmd\n").save(def);
        // The warning box would wait for a click: close it as soon as it shows.
        QTimer::singleShot(0, [] {
            for (QWidget* w : QApplication::topLevelWidgets())
                if (w->inherits("QMessageBox")) w->close();
        });
        QVERIFY(!window.openCharacter(QString::fromStdString(def.string())));
    }
};

QTEST_MAIN(EditorTests)
#include "editor_tests.moc"
