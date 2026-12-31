// SPDX-License-Identifier: MIT

#pragma once

#include <QObject>
#include <QString>
#include <QUndoCommand>
#include <filesystem>
#include <functional>
#include <string>
#include <vector>

namespace om::editor {

// The text of a character's files that more than one tab edits (a CMD has both states and commands): one copy of
// each, so that the tabs can't save over each other's edits.
class TextFiles : public QObject {
    Q_OBJECT

public:
    // Reads every file first, and changes nothing when one can't be read (then it throws).
    void open(const std::vector<std::filesystem::path>& files);
    int size() const { return static_cast<int>(files_.size()); }
    int find(const std::filesystem::path& file) const;  // -1 when it isn't one of them
    const std::filesystem::path& path(int file) const { return files_[file].path; }
    const std::string& text(int file) const { return files_[file].text; }
    void setText(int file, std::string text);
    // Writes the files that changed since they were read or saved; false, with the reason in error, when one can't
    // be written.
    // The files written are added to written, when given.
    bool save(QString& error, std::vector<std::filesystem::path>* written = nullptr);

signals:
    void changed(int file);

private:
    struct File {
        std::filesystem::path path;
        std::string text;
        std::string saved;
    };
    std::vector<File> files_;
};

// An edit of one of those files, as its text before and after; show is called after the text is set, to show
// the edit where it was made (before for undo, after for redo).
class FileEdit : public QUndoCommand {
public:
    FileEdit(TextFiles* files, int file, const QString& label, std::string before, std::string after,
             std::function<void()> showBefore, std::function<void()> showAfter)
        : QUndoCommand(label), files_(files), file_(file), before_(std::move(before)), after_(std::move(after)),
          showBefore_(std::move(showBefore)), showAfter_(std::move(showAfter)) {}
    void undo() override;
    void redo() override;

private:
    TextFiles* files_;
    int file_;
    std::string before_;
    std::string after_;
    std::function<void()> showBefore_;
    std::function<void()> showAfter_;
};

}
