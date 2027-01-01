// SPDX-License-Identifier: MIT

#include "web_files.hpp"

#include <emscripten.h>
#include <QCoreApplication>
#include <QMetaObject>
#include <set>

namespace {

std::function<void(const std::filesystem::path&)> chosen;
std::set<const void*> unsaved;

}

// In editor/web/upload.js.
extern "C" void om_choose_folder();
extern "C" void om_ask_before_leaving(int ask);
extern "C" void om_download(const char* path, const char* name);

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
    // The page's paths are its own, in UTF-8; the name is the one the browser saves it as.
    const std::u8string path = file.generic_u8string();
    const std::u8string name = file.filename().u8string();
    om_download(reinterpret_cast<const char*>(path.c_str()), reinterpret_cast<const char*>(name.c_str()));
}

}
