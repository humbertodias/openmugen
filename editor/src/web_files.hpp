// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <functional>

namespace om::editor {

// In the browser only: the page has files of its own (Kung Fu Man, in /chars) and none of the user's, so a character
// is uploaded as a folder and saved files are downloaded.

// Asks the browser for a folder, copies it into the page's files under /upload (replacing the last one), and then
// calls then with /upload.
void chooseFolder(std::function<void(const std::filesystem::path&)> then);
// Hands a file to the browser as a download, without a dialog: the browser puts it with its other downloads.
void download(const std::filesystem::path& file);
// Whether window has changes not saved yet: while any window has, the page asks before it is closed or left.
void setUnsaved(const void* window, bool unsaved);

}
