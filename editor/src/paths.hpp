// SPDX-License-Identifier: MIT

#pragma once

#include <QDir>
#include <QString>
#include <filesystem>

namespace om::editor {

// Between Qt's text and file paths through UTF-16, which both hold without loss: a std::string would be read in the
// ANSI code page on Windows, where a folder named in Japanese, say, would then not open.
inline std::filesystem::path pathOf(const QString& text) { return std::filesystem::path(text.toStdU16String()); }

// A path to show, with the system's separators.
inline QString textOf(const std::filesystem::path& path) {
    return QDir::toNativeSeparators(QString::fromStdU16String(path.u16string()));
}

}
