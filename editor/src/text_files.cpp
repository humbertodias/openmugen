// SPDX-License-Identifier: MIT

#include "text_files.hpp"

#include <stdexcept>

#include <mugen/document/ini.hpp>
#include <mugen/formats/text.hpp>

namespace om::editor {

void TextFiles::open(const std::vector<std::filesystem::path>& files) {
    std::vector<File> read;
    for (const auto& path : files) {
        std::string text = readFile(path);
        read.push_back({path, text, text});
    }
    files_ = std::move(read);
}

int TextFiles::find(const std::filesystem::path& file) const {
    std::error_code error;
    for (int i = 0; i < size(); ++i)
        if (files_[i].path == file || std::filesystem::equivalent(files_[i].path, file, error)) return i;
    return -1;
}

void TextFiles::setText(int file, std::string text) {
    files_[file].text = std::move(text);
    emit changed(file);
}

bool TextFiles::save(QString& error, std::vector<std::filesystem::path>* written) {
    for (auto& file : files_) {
        if (file.text == file.saved) continue;
        try {
            // Through IniDocument, which gives the text back byte for byte, as the other tabs save theirs.
            IniDocument::parse(file.text).save(file.path);
        } catch (const std::exception& e) {
            error = e.what();
            return false;
        }
        file.saved = file.text;
        if (written) written->push_back(file.path);
    }
    return true;
}

void FileEdit::undo() {
    files_->setText(file_, before_);
    if (showBefore_) showBefore_();
}

void FileEdit::redo() {
    files_->setText(file_, after_);
    if (showAfter_) showAfter_();
}

}
