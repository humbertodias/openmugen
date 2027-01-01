// SPDX-License-Identifier: MIT

#include "web_files.hpp"

#include <emscripten.h>
#include <QByteArray>
#include <QCoreApplication>
#include <QFileDialog>
#include <QMetaObject>
#include <set>

#include <mugen/formats/text.hpp>

#include "paths.hpp"

namespace {

std::function<void(const std::filesystem::path&)> chosen;
std::set<const void*> unsaved;

}

// In editor/web/upload.js.
extern "C" void om_choose_folder();
extern "C" void om_ask_before_leaving(int ask);

extern "C" EMSCRIPTEN_KEEPALIVE void om_folder_chosen() {
    // Back on Qt's own turn of the event loop, not inside the page's callback.
    QMetaObject::invokeMethod(
        QCoreApplication::instance(),
        [] {
            if (chosen) chosen("/upload");
        },
        Qt::QueuedConnection);
}

namespace om::editor {

void chooseFolder(std::function<void(const std::filesystem::path&)> then) {
    chosen = std::move(then);
    om_choose_folder();
}

void setUnsaved(const void* window, bool changed) {
    if (changed) unsaved.insert(window);
    else unsaved.erase(window);
    om_ask_before_leaving(unsaved.empty() ? 0 : 1);
}

void download(const std::filesystem::path& file) {
    std::string bytes = readFile(file);
    QFileDialog::saveFileContent(QByteArray(bytes.data(), static_cast<qsizetype>(bytes.size())),
                                 textOf(file.filename()));
}

}
