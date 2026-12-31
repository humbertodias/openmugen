// SPDX-License-Identifier: MIT

#include "char_sheet.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <stdexcept>

#include <mugen/document/ini.hpp>
#include <mugen/formats/text.hpp>

namespace om {

namespace {

constexpr std::array<const char*, sheetTexts.size()> textKeys = {"displayname", "author", "description"};

void backup(const std::filesystem::path& file) {
    std::filesystem::path copy = file;
    copy += ".bak";
    if (!std::filesystem::exists(copy)) std::filesystem::copy_file(file, copy);
}

}

CharSheet loadSheet(const std::filesystem::path& def) {
    CharSheet sheet;
    sheet.def = def;
    const IniDocument info = IniDocument::load(def);
    for (size_t i = 0; i < textKeys.size(); ++i) sheet.texts[i] = unquote(info.get("Info", textKeys[i]).value_or(""));
    if (sheet.texts[0].empty()) sheet.texts[0] = unquote(info.get("Info", "name").value_or(""));
    const std::string file = unquote(info.get("Files", "cns").value_or(""));
    if (file.empty()) throw std::runtime_error(def.string() + " has no 'cns' file");
    sheet.cns = resolveFile(def.parent_path(), file);
    const IniDocument constants = IniDocument::load(sheet.cns);
    for (size_t i = 0; i < sheetNumbers.size(); ++i) {
        const SheetNumber& n = sheetNumbers[i];
        const std::string text = constants.get(n.section, n.key).value_or("");
        sheet.numbers[i] = n.fallback;
        if (!text.empty())
            sheet.numbers[i] = static_cast<int>(std::lround(std::atof(text.c_str()) * (n.percent ? 100 : 1)));
    }
    sheet.savedTexts = sheet.texts;
    sheet.savedNumbers = sheet.numbers;
    return sheet;
}

void saveSheet(CharSheet& sheet) {
    if (sheet.texts != sheet.savedTexts) {
        IniDocument info = IniDocument::load(sheet.def);
        for (size_t i = 0; i < textKeys.size(); ++i)
            if (sheet.texts[i] != sheet.savedTexts[i]) info.set("Info", textKeys[i], '"' + sheet.texts[i] + '"');
        backup(sheet.def);
        info.save(sheet.def);
        sheet.savedTexts = sheet.texts;
    }
    if (sheet.numbers != sheet.savedNumbers) {
        IniDocument constants = IniDocument::load(sheet.cns);
        for (size_t i = 0; i < sheetNumbers.size(); ++i) {
            const SheetNumber& n = sheetNumbers[i];
            if (sheet.numbers[i] == sheet.savedNumbers[i]) continue;
            char value[32];
            if (n.percent) std::snprintf(value, sizeof value, "%g", sheet.numbers[i] / 100.0);
            else std::snprintf(value, sizeof value, "%d", sheet.numbers[i]);
            constants.set(n.section, n.key, value);
        }
        backup(sheet.cns);
        constants.save(sheet.cns);
        sheet.savedNumbers = sheet.numbers;
    }
}

}
