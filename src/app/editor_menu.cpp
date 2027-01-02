// SPDX-License-Identifier: MIT

#include "game.hpp"

#include <SDL3/SDL.h>

#include <algorithm>

#include <mugen/formats/font.hpp>

#include "i18n.hpp"

namespace om {

namespace {

constexpr int texts = static_cast<int>(sheetTexts.size());
constexpr int numbers = static_cast<int>(sheetNumbers.size());
constexpr int saveRow = texts + numbers;
constexpr int fullRow = saveRow + 1;
constexpr int backRow = fullRow + 1;
constexpr int listed = 11;

#if !defined(__EMSCRIPTEN__) && !defined(OM_LIBRETRO)
std::filesystem::path editorProgram() {
#ifdef _WIN32
    const std::string name = "openmugen-editor.exe";
#else
    const std::string name = "openmugen-editor";
#endif
    const char* base = SDL_GetBasePath();
    const std::filesystem::path folder = base ? base : "";
    // Next to the game, or in editor/ as the editor's package unpacks (on macOS an app bundle).
    for (const std::filesystem::path& found :
         {folder / name, folder / "editor" / name, folder / "editor" / (name + ".app") / "Contents" / "MacOS" / name})
        if (std::filesystem::exists(found)) return found;
    return {};
}
#endif

bool startEditor([[maybe_unused]] const std::filesystem::path& def) {
#if !defined(__EMSCRIPTEN__) && !defined(OM_LIBRETRO)
    const std::filesystem::path program = editorProgram();
    if (program.empty()) return false;
    const std::string path = program.string();
    const std::string file = def.string();
    const char* arguments[] = {path.c_str(), file.c_str(), nullptr};
    if (SDL_Process* process = SDL_CreateProcess(arguments, false)) {
        SDL_DestroyProcess(process);
        return true;
    }
#endif
    return false;
}

}

void Game::openEditor() {
    screen_ = Screen::Editor;
    sheet_.reset();
    editorNote_.clear();
    typing_ = false;
    option_ = 0;
    ticks_ = 0;
}

void Game::closeEditor() {
    if (sheet_) {
        sheet_.reset();
        editorNote_.clear();
        option_ = editorPick_;
        return;
    }
    rounds_.reset();
    match_.reset();
    stage_ = nullptr;
    characters_.clear();
    arenas_.clear();
    screen_ = Screen::Title;
    ticks_ = 0;
}

void Game::stepEditor(uint16_t pressed) {
    if (typing_) return;
    if (skipPress_) {
        skipPress_ = false;
        return;
    }
    const int count = sheet_ ? backRow + 1 : static_cast<int>(roster_.size()) + 1;
    if (pressed & KeyUp) option_ = (option_ + count - 1) % count;
    if (pressed & KeyDown) option_ = (option_ + 1) % count;
    if (pressed & (KeyUp | KeyDown)) sound("option info.cursor.move.snd");
    const bool accept = pressed & confirm;
    if (!sheet_) {
        if (!accept) return;
        sound("title info.cursor.done.snd");
        if (option_ == count - 1) return closeEditor();
        editorPick_ = option_;
        try {
            sheet_ = loadSheet(roster_[option_].def);
            editorNote_.clear();
            option_ = 0;
        } catch (const std::exception& e) {
            editorNote_ = e.what();
        }
        return;
    }
    const int change = pressed & KeyRight ? 1 : pressed & KeyLeft ? -1 : 0;
    if (option_ >= texts && option_ < saveRow) {
        if (!change) return;
        const SheetNumber& n = sheetNumbers[option_ - texts];
        int& value = sheet_->numbers[option_ - texts];
        value = std::clamp(value + change * n.step, n.low, n.high);
        editorNote_.clear();
        sound("option info.cursor.move.snd");
        return;
    }
    if (!accept) return;
    sound("title info.cursor.done.snd");
    if (option_ < texts) {
        typing_ = true;
        typedBefore_ = sheet_->texts[option_];
        editorNote_.clear();
    } else if (option_ == saveRow) {
        try {
            saveSheet(*sheet_);
            editorNote_ = "Saved";
        } catch (const std::exception&) {
            editorNote_ = "Could not save";
        }
    } else if (option_ == fullRow) {
        editorNote_ =
            startEditor(sheet_->def) ? "Opened the full editor" : "Full editor not found. Build with -DOM_EDITOR=ON";
    } else {
        closeEditor();
    }
}

void Game::typeText(const std::string& text) {
    if (!typing_ || !sheet_) return;
    std::string& value = sheet_->texts[option_];
    for (char c : fontBytes(text)) {
        if (value.size() >= 120) break;
        if (c == '\xF1') value += "ñ";
        else if (c == '\xD1') value += "Ñ";
        else if (c >= ' ' && c <= '~' && c != '"' && c != ';') value += c;
    }
}

void Game::eraseText() {
    if (!typing_ || !sheet_) return;
    std::string& value = sheet_->texts[option_];
    while (!value.empty() && (static_cast<unsigned char>(value.back()) & 0xC0) == 0x80) value.pop_back();
    if (!value.empty()) value.pop_back();
}

void Game::endTyping(bool keep) {
    if (!typing_ || !sheet_) return;
    if (!keep) sheet_->texts[option_] = typedBefore_;
    typing_ = false;
    skipPress_ = true;
}

void Game::drawEditor(Video& video) {
    video.layers(system_.sprites, dressed(system_.layers("optionbg")), 0, ticks_, 0, &system_.animations);
    std::vector<std::array<std::string, 2>> rows;
    std::string hint = editorNote_.empty() ? "" : tr(editorNote_);
    const int cursor = option_;
    if (!sheet_) {
        const int count = static_cast<int>(roster_.size()) + 1;
        const int first = std::clamp(cursor - listed, 0, std::max(0, count - listed - 1));
        for (int i = first; i < std::min(count, first + listed + 1); ++i)
            rows.push_back({i == count - 1 ? "Back" : roster_[i].name.substr(0, 22), ""});
        option_ -= first;
    } else {
        for (int i = 0; i < texts; ++i) {
            std::string value = sheet_->texts[i];
            const bool active = typing_ && i == cursor;
            if (value.size() > 14) value = active ? ".." + value.substr(value.size() - 12) : value.substr(0, 12) + "..";
            rows.push_back({sheetTexts[i], active ? value + "_" : value});
        }
        for (int i = 0; i < numbers; ++i) rows.push_back({sheetNumbers[i].label, std::to_string(sheet_->numbers[i])});
        rows.push_back({"Save", ""});
        rows.push_back({"Open full editor", ""});
        rows.push_back({"Back", ""});
        if (typing_) hint = tr("Type, then press Enter");
        else if (hint.empty() && cursor >= texts && cursor < saveRow) hint = tr("Left and right change a value");
        else if (hint.empty() && cursor < texts) hint = sheet_->texts[cursor];
    }
    drawMenuBox(video, "CHARACTER EDITOR", rows);
    option_ = cursor;
    if (hint.size() > 36) hint = typing_ ? hint.substr(hint.size() - 36) : hint.substr(0, 36);
    if (hint.empty()) return;
    const std::string key = "title info.menu.item.font";
    const double ky = video.height / 240.0;
    video.fill(0, static_cast<int>(217 * ky), video.width, static_cast<int>(16 * ky), {0, 0, 0, 160});
    video.text(font(key), hint, video.width / 2, static_cast<int>(229 * ky), 0,
               static_cast<int>(system_.number(key, 1, 0)), {255, 255, 255, 255}, static_cast<int>(ky) * 2,
               tintOf(system_, key));
}

}
