// SPDX-License-Identifier: MIT

#include <mugen/document/commands.hpp>

#include <cstdlib>
#include <stdexcept>

#include <mugen/formats/text.hpp>

namespace om {

namespace {

using Kind = IniDocument::Kind;

std::string title(const IniDocument::Line& line) { return lower(std::string(line.name())); }
bool content(const IniDocument::Line& line) { return line.kind != Kind::Blank && line.kind != Kind::Comment; }

}

CommandsDocument CommandsDocument::parse(std::string_view text) {
    CommandsDocument doc;
    doc.ini_ = IniDocument::parse(text);
    return doc;
}

CommandsDocument CommandsDocument::load(const std::filesystem::path& file) {
    CommandsDocument doc;
    doc.ini_ = IniDocument::load(file);
    return doc;
}

std::optional<size_t> CommandsDocument::entry(size_t header, std::string_view key) const {
    const auto& lines = ini_.lines();
    // The first, as Section::get finds it.
    for (size_t i = header + 1; i < lines.size() && lines[i].kind != Kind::Section; ++i)
        if (lines[i].kind == Kind::Entry && lower(std::string(lines[i].name())) == key) return i;
    return std::nullopt;
}

bool CommandsDocument::isSection(size_t line, std::string_view name) const {
    return line < ini_.lines().size() && ini_.lines()[line].kind == Kind::Section && title(ini_.lines()[line]) == name;
}

std::vector<CommandsDocument::Defaults> CommandsDocument::defaults() const {
    std::vector<Defaults> out;
    for (size_t i = 0; i < ini_.lines().size(); ++i) {
        if (!isSection(i, "defaults")) continue;
        auto value = [&](std::string_view key, const char* fallback) {
            auto at = entry(i, key);
            return std::atoi(at ? std::string(ini_.lines()[*at].value()).c_str() : fallback);
        };
        out.push_back({i, value("command.time", "15"), value("command.buffer.time", "1")});
    }
    return out;
}

std::vector<CommandsDocument::Command> CommandsDocument::commands() const {
    std::vector<Command> out;
    int time = 15;
    int buffer = 1;
    std::vector<Defaults> all = defaults();
    size_t next = 0;
    for (size_t i = 0; i < ini_.lines().size(); ++i) {
        // As loadCommands: a [Defaults] sets both for the commands after it.
        if (next < all.size() && all[next].line == i) {
            time = all[next].time;
            buffer = all[next].buffer;
            ++next;
        }
        if (!isSection(i, "command")) continue;
        auto text = [&](std::string_view key) {
            auto at = entry(i, key);
            return at ? std::string(ini_.lines()[*at].value()) : std::string();
        };
        Command c;
        c.line = i;
        c.name = unquote(text("name"));
        c.command = text("command");
        auto ownTime = entry(i, "time");
        auto ownBuffer = entry(i, "buffer.time");
        c.ownTime = ownTime.has_value();
        c.ownBuffer = ownBuffer.has_value();
        c.time = ownTime ? std::atoi(text("time").c_str()) : time;
        c.buffer = ownBuffer ? std::atoi(text("buffer.time").c_str()) : buffer;
        out.push_back(std::move(c));
    }
    return out;
}

size_t CommandsDocument::lastContent(size_t header) const {
    const auto& lines = ini_.lines();
    size_t last = header;
    for (size_t i = header + 1; i < lines.size() && lines[i].kind != Kind::Section; ++i)
        if (content(lines[i])) last = i;
    return last;
}

void CommandsDocument::set(size_t header, std::string_view key, std::string_view value) {
    if (!isSection(header, "command") && !isSection(header, "defaults"))
        throw std::invalid_argument("not a [Command] or [Defaults]: line " + std::to_string(header));
    // The game would take ';' as the start of a comment, and read the value cut there.
    if (value.find(';') != std::string_view::npos || value.find('\n') != std::string_view::npos ||
        value.find('\r') != std::string_view::npos)
        throw std::invalid_argument("a value can't hold ';' or a line end");
    auto at = entry(header, lower(std::string(key)));
    if (value.empty()) {
        if (at) ini_.remove(*at);
        return;
    }
    if (at) ini_.setValue(*at, value);
    else ini_.insert(lastContent(header) + 1, std::string(key) + " = " + std::string(value));
}

size_t CommandsDocument::addCommand(std::string_view name, std::string_view command) {
    std::vector<Command> all = commands();
    size_t at = all.empty() ? ini_.lines().size() : lastContent(all.back().line) + 1;
    ini_.insert(at, "");
    size_t line = ini_.insert(at + 1, "[Command]");
    ini_.insert(line + 1, "name = \"" + std::string(name) + "\"");
    ini_.insert(line + 2, "command = " + std::string(command));
    return line;
}

void CommandsDocument::removeCommand(size_t line) {
    if (!isSection(line, "command")) throw std::invalid_argument("not a [Command]: line " + std::to_string(line));
    for (size_t i = lastContent(line) + 1; i-- > line;) ini_.remove(i);
    // No two blank lines in a row, nor one at the end, where it was: as addCommand found the file.
    const auto& lines = ini_.lines();
    if (line > 0 && lines[line - 1].kind == Kind::Blank && (line == lines.size() || lines[line].kind == Kind::Blank))
        ini_.remove(line - 1);
}

}
