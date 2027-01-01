// SPDX-License-Identifier: MIT

// The menus: title, options, keys, character select, team menus and the VS screen.

#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <mugen/formats/text.hpp>
#include <mugen/game/random.hpp>
#include "i18n.hpp"
#include "openmugen_version.hpp"
#include "render.hpp"

namespace om {

namespace {

struct Item {
    const char* key;
    const char* fallback;
};

const std::vector<Item> items = {{"arcade", "ARCADE"},
                                 {"versus", "VS MODE"},
                                 {"teamarcade", "TEAM ARCADE"},
                                 {"teamversus", "TEAM VS"},
                                 {"teamcoop", "TEAM CO-OP"},
                                 {"survival", "SURVIVAL"},
                                 {"survivalcoop", "SURVIVAL CO-OP"},
                                 {"training", "TRAINING"},
                                 {"watch", "WATCH"},
                                 {"editor", "EDITOR"},
                                 {"options", "OPTIONS"},
                                 {"exit", "EXIT"}};

}

std::string Game::itemName(const std::string& key, const std::string& fallback) const {
    if (settings.language != "en") return tr(fallback);
    return system_.text("title info.menu.itemname." + key, fallback);
}

void Game::openSelect() {
    screen_ = Screen::Select;
    chosen_[0] = chosen_[1] = false;
    for (Team& team : teams_) {
        team = {};
        team.decided = !teamPlay_;
        if (coop_) {
            team.mode = TeamMode::Simul;
            team.size = 2;
            team.decided = true;
        }
    }
    stageDone_ = false;
    error_.clear();
    ticks_ = 0;
}

void Game::stepTitle(uint16_t pressed) {
    int count = static_cast<int>(items.size());
    int visible = static_cast<int>(system_.number("title info.menu.window.visibleitems", 0, 5));
    if (pressed & (KeyUp | KeyDown)) {
        cursor_ = (cursor_ + (pressed & KeyUp ? count - 1 : 1)) % count;
        top_ = std::clamp(top_, std::max(0, cursor_ - visible + 1), cursor_);
        sound("title info.cursor.move.snd");
    }
    if (!(pressed & confirm)) return;
    std::string key = items[cursor_].key;
    if (key == "survivalcoop") return;
    sound("title info.cursor.done.snd");
    if (key == "exit") {
        quit_ = true;
    } else if (key == "editor") {
        go([this] { openEditor(); });
    } else if (key == "options") {
        go([this] {
            screen_ = Screen::Options;
            option_ = 0;
            keysPlayer_ = -1;
            experimental_ = false;
            modsPage_ = false;
            ticks_ = 0;
        });
    } else {
        Mode mode = key == "arcade" || key == "teamarcade" || key == "teamcoop" ? Mode::Arcade
                    : key == "versus" || key == "teamversus"                    ? Mode::Versus
                    : key == "survival"                                         ? Mode::Survival
                    : key == "training"                                         ? Mode::Training
                                                                                : Mode::Watch;
        bool team = key.rfind("team", 0) == 0;
        bool coop = key == "teamcoop";
        go([this, mode, team, coop] {
            mode_ = mode;
            teamPlay_ = team;
            coop_ = coop;
            pick_[0] = pick_[1] = 0;
            stageIndex_ = 0;
            openSelect();
        });
    }
}

SelectGrid Game::selectGrid(int screenWidth) const {
    auto value = [&](const char* key, int index, double fallback) {
        return system_.number(std::string("select info.") + key, index, fallback);
    };
    SelectGrid motif;
    motif.columns = std::max(1, static_cast<int>(value("columns", 0, 5)));
    motif.rows = std::max(1, static_cast<int>(value("rows", 0, 2)));
    motif.x = value("pos", 0, 90);
    motif.y = value("pos", 1, 170);
    motif.cellW = value("cell.size", 0, 27);
    motif.cellH = value("cell.size", 1, 27);
    motif.gap = value("cell.spacing", 0, 2);
    return resizeGrid(motif, settings.selectColumns, settings.selectRows, screenWidth);
}

void Game::stepOptions(uint16_t pressed) {
    if (keysPlayer_ >= 0) return stepKeys(pressed);
    if (experimental_) return stepExperimental(pressed);
    if (modsPage_) return stepModsPage(pressed);
    constexpr int count = 11;
    if (pressed & KeyUp) option_ = (option_ + count - 1) % count;
    if (pressed & KeyDown) option_ = (option_ + 1) % count;
    if (pressed & (KeyUp | KeyDown)) sound("option info.cursor.move.snd");
    int change = pressed & KeyRight ? 1 : pressed & KeyLeft ? -1 : 0;
    if (option_ == 5 && (change || (pressed & confirm))) {
        sound("option info.cursor.move.snd");
        settings.language = settings.language == "es" ? "en" : "es";
        setLanguage(settings.language);
    }
    if (change && option_ < 5) {
        sound("option info.cursor.move.snd");
        if (option_ == 0) settings.difficulty = std::clamp(settings.difficulty + change, 1, 8);
        if (option_ == 1) settings.roundSeconds = std::clamp(settings.roundSeconds + change * 33, 0, 99);
        if (option_ == 2) settings.rounds = std::clamp(settings.rounds + change, 1, 5);
        if (option_ == 3) settings.volume = std::clamp(settings.volume + change * 10, 0, 100);
        if (option_ == 4) settings.musicVolume = std::clamp(settings.musicVolume + change * 10, 0, 100);
    }
    if (!(pressed & confirm)) return;
    if (option_ == 8) {
        sound("title info.cursor.done.snd");
        modList_ = findMods(settings.engineData / "mods");
        modsPage_ = true;
        option_ = 0;
    } else if (option_ == 9) {
        sound("title info.cursor.done.snd");
        experimental_ = true;
        option_ = 0;
    } else if (option_ == 6 || option_ == 7) {
        sound("title info.cursor.done.snd");
        keysPlayer_ = option_ - 6;
        option_ = 0;
    } else if (option_ == count - 1) {
        back();
    }
}

// Rows: the HD mod, Lua states, the renderer, the roster grid, Back.
void Game::stepExperimental(uint16_t pressed) {
#ifdef OM_LUA
    constexpr bool hasLua = true;
#else
    constexpr bool hasLua = false;
#endif
#ifdef OM_GPU
    constexpr bool hasGpu = true;
#else
    constexpr bool hasGpu = false;
#endif
    constexpr int count = 6;
    if (pressed & KeyUp) option_ = (option_ + count - 1) % count;
    if (pressed & KeyDown) option_ = (option_ + 1) % count;
    if (pressed & (KeyUp | KeyDown)) sound("option info.cursor.move.snd");
    int change = pressed & KeyRight ? 1 : pressed & KeyLeft ? -1 : 0;
    if ((option_ == 0 || (option_ == 1 && hasLua)) && (change || (pressed & confirm))) {
        sound("option info.cursor.move.snd");
        bool& on = option_ == 0 ? settings.hdMod : settings.lua;
        on = !on;
        // Both apply when characters and stages load, so they load again.
        rounds_.reset();
        match_.reset();
        stage_ = nullptr;
        characters_.clear();
        arenas_.clear();
        loadScripts();
    }
    if (option_ == 2 && hasGpu && (change || (pressed & confirm))) {
        sound("option info.cursor.move.snd");
        settings.gpu = !settings.gpu;
    }
    if (change && (option_ == 3 || option_ == 4)) {
        sound("option info.cursor.move.snd");
        if (option_ == 3) settings.selectColumns = std::clamp(settings.selectColumns + change, 0, maxSelectColumns);
        if (option_ == 4) settings.selectRows = std::clamp(settings.selectRows + change, 0, maxSelectRows);
    }
    if (option_ == count - 1 && (pressed & confirm)) back();
}

bool Game::gpuActive() const {
#ifdef OM_GPU
    return settings.gpu;
#else
    return false;
#endif
}

void Game::stepModsPage(uint16_t pressed) {
    int count = static_cast<int>(modList_.size()) + 1;
    if (pressed & KeyUp) option_ = (option_ + count - 1) % count;
    if (pressed & KeyDown) option_ = (option_ + 1) % count;
    if (pressed & (KeyUp | KeyDown)) sound("option info.cursor.move.snd");
    if (option_ == count - 1) {
        if (pressed & confirm) back();
    } else if (pressed & (confirm | KeyLeft | KeyRight)) {
        sound("option info.cursor.move.snd");
        const std::string& folder = modList_[option_].folder;
        if (!settings.disabledMods.erase(folder)) settings.disabledMods.insert(folder);
    }
}

void Game::drawModsPage(Video& video) {
    constexpr int visible = 6;
    int count = static_cast<int>(modList_.size()) + 1;
    int first = std::clamp(option_ - visible + 1, 0, std::max(0, count - visible));
    double kx = video.width / 320.0;
    double ky = video.height / 240.0;
    auto x = [&](int v) { return static_cast<int>(v * kx); };
    auto y = [&](int v) { return static_cast<int>(v * ky); };
    int scale = static_cast<int>(ky) * 2;
    auto write = [&](const std::string& key, const std::string& value, int px, int py, int align) {
        video.text(font(key), value, x(px), y(py), align, static_cast<int>(system_.number(key, 1, 0)),
                   {255, 255, 255, 255}, scale, tintOf(system_, key));
    };
    const std::string normal = "title info.menu.item.font";
    const std::string active = "title info.menu.item.active.font";

    video.fill(x(30), y(8), x(260), y(16), {0, 0, 0, 160});
    write(normal, tr("MODS"), 160, 20, 0);
    video.fill(x(30), y(28), x(260), y(visible * 13 + 8), {0, 0, 0, 160});
    video.fill(x(32), y(32 + (option_ - first) * 13), x(256), y(12),
               {255, 255, 255, static_cast<Uint8>(48 + 32 * std::sin(ticks_ * 0.105))}, Blend::Add);
    for (int i = first; i < std::min(count, first + visible); ++i) {
        const std::string& key = i == option_ ? active : normal;
        int row = 42 + (i - first) * 13;
        if (i == count - 1) {
            write(key, tr("Back"), 38, row, 1);
            continue;
        }
        const ModInfo& mod = modList_[i];
        bool off = settings.disabledMods.count(mod.folder);
        bool blocked = !missingNeeds(mod, modList_, settings.disabledMods, gpuActive()).empty();
        write(key, mod.name, 38, row, 1);
        write(key, tr(off ? "Off" : blocked ? "Blocked" : "On"), 282, row, -1);
    }

    const Font* body = font(normal);
    auto width = [&](const std::string& s) {
        if (body && (body->pages || body->loaded())) return body->measure(s);
        return static_cast<int>(s.size()) * 8 * scale;
    };
    std::vector<std::string> lines;
    auto wrap = [&](const std::string& text, int most) {
        std::string line;
        size_t at = 0;
        while (at < text.size() && most > 0) {
            size_t end = std::min(text.find(' ', at), text.size());
            std::string word = text.substr(at, end - at);
            at = end + 1;
            if (!line.empty() && width(line + " " + word) > x(248)) {
                lines.push_back(line);
                line.clear();
                --most;
            }
            line += (line.empty() ? "" : " ") + word;
        }
        if (!line.empty() && most > 0) lines.push_back(line);
    };
    if (option_ < count - 1) {
        const ModInfo& mod = modList_[option_];
        std::string by = mod.author.empty() ? tr("Unknown") : mod.author;
        wrap(tr("By: ") + by + (mod.version.empty() ? "" : "   v" + mod.version), 1);
        wrap(mod.description, 3);
        std::string needs;
        for (const std::string& need : mod.needs) needs += (needs.empty() ? "" : ", ") + need;
        if (!needs.empty()) wrap(tr("Requires: ") + needs, 1);
        std::string missing;
        for (const std::string& need : missingNeeds(mod, modList_, settings.disabledMods, gpuActive()))
            missing += (missing.empty() ? "" : ", ") + need;
        if (!missing.empty()) wrap(tr("Missing: ") + missing, 1);
        if (!mod.notes.empty()) wrap(tr("Notes: ") + mod.notes, 2);
    } else if (count == 1) {
        wrap(tr("No mods in data/mods"), 1);
    }
#ifdef OM_LUA
    if (!settings.lua) lines.push_back(tr("Turn on Activate Lua to run mods"));
#else
    lines.push_back(tr("This build has no Lua"));
#endif
    video.fill(x(30), y(118), x(260), y(116), {0, 0, 0, 160});
    for (size_t i = 0; i < lines.size() && i < 10; ++i) write(normal, lines[i], 38, 130 + static_cast<int>(i) * 11, 1);
}

// Rows: each action, then Default and Back. Confirming an action waits for its new key.
void Game::stepKeys(uint16_t pressed) {
    if (binding_) return;
    if (justBound_) {
        justBound_ = false;
        return;
    }
    int count = static_cast<int>(keyActions.size()) + 2;
    if (pressed & KeyUp) option_ = (option_ + count - 1) % count;
    if (pressed & KeyDown) option_ = (option_ + 1) % count;
    if (pressed & (KeyUp | KeyDown)) sound("option info.cursor.move.snd");
    if (!(pressed & confirm)) return;
    sound("title info.cursor.done.snd");
    if (option_ < static_cast<int>(keyActions.size())) {
        binding_ = true;
    } else if (option_ == count - 2) {
        settings.keys[keysPlayer_] = {};
    } else {
        option_ = 6 + keysPlayer_;
        keysPlayer_ = -1;
    }
}

void Game::bindKey(const std::string& name) {
    if (!binding_ || keysPlayer_ < 0) return;
    settings.keys[keysPlayer_][option_] = name;
    binding_ = false;
    justBound_ = true;
    sound("title info.cursor.done.snd");
}

void Game::stepSelect(uint16_t first, uint16_t second) {
    int columns = selectGrid(canvasWidth()).columns;
    int total = static_cast<int>(roster_.size());
    if (mode_ != Mode::Versus && !coop_) first |= second;
    auto move = [&](int player, uint16_t keys) {
        int& index = pick_[player];
        int before = index;
        if ((keys & KeyLeft) && index % columns > 0) --index;
        if ((keys & KeyRight) && index % columns < columns - 1 && index + 1 < total) ++index;
        if ((keys & KeyUp) && index - columns >= 0) index -= columns;
        if ((keys & KeyDown) && index + columns < total) index += columns;
        if (index != before) sound("select info.p" + std::to_string(player + 1) + ".cursor.move.snd");
    };
    if (chosen_[0] && chosen_[1]) {
        uint16_t keys = first | second;
        int count = static_cast<int>(stages_.size()) + 1;
        if (keys & (KeyLeft | KeyRight)) {
            stageIndex_ = (stageIndex_ + (keys & KeyLeft ? count - 1 : 1)) % count;
            sound("select info.stage.move.snd");
        }
        if (keys & confirm) {
            sound("select info.stage.done.snd");
            stageDone_ = true;
            go([this] { beginVersus(); });
        }
        return;
    }
    // A side first settles its team in the team menu, then picks its members with the cursor of player.
    auto choose = [&](int side, uint16_t keys, int player) {
        Team& team = teams_[side];
        if (chosen_[side]) return;
        if (!team.decided) return stepTeamMenu(side, keys);
        move(player, keys);
        if (!(keys & confirm)) return;
        team.members.push_back(pick_[player]);
        chosen_[side] = static_cast<int>(team.members.size()) >= team.size;
        sound("select info.p" + std::to_string(player + 1) + ".cursor.done.snd");
    };
    if (mode_ == Mode::Versus) {
        choose(0, first, 0);
        choose(1, second, 1);
    } else if (!chosen_[0]) {
        bool secondMember = coop_ && !teams_[0].members.empty();
        choose(0, secondMember ? second : first, secondMember ? 1 : 0);
        if (chosen_[0] && solo()) {
            chosen_[1] = true;
            teams_[1].mode = teams_[0].mode;
            teams_[1].size = teams_[0].size;
            go([this] {
                opponent_ = 0;
                rosterAt_ = 0;
                order_.resize(roster_.size());
                for (size_t i = 0; i < order_.size(); ++i) order_[i] = static_cast<int>(i);
                for (size_t i = order_.size(); i > 1 && mode_ == Mode::Survival; --i)
                    std::swap(order_[i - 1], order_[randomBelow(static_cast<int>(i))]);
                nextOpponent();
                const Character* hero = character(teams_[0].members[0], 1);
                if (mode_ == Mode::Arcade && hero) playStory(hero->intro, [this] { beginVersus(); });
                else beginVersus();
            });
        }
    } else {
        choose(1, first, 1);
    }
}

// Up and down change the team mode, left and right the number of members in Turns.
void Game::stepTeamMenu(int side, uint16_t pressed) {
    Team& team = teams_[side];
    std::string who = "select info.p" + std::to_string(side + 1);
    if (pressed & (KeyUp | KeyDown)) {
        int mode = (static_cast<int>(team.mode) + (pressed & KeyDown ? 1 : 2)) % 3;
        team.mode = static_cast<TeamMode>(mode);
        team.size = team.mode == TeamMode::Single ? 1 : 2;
        sound(who + ".teammenu.move.snd");
    }
    if (team.mode == TeamMode::Turns && (pressed & (KeyLeft | KeyRight))) {
        team.size = std::clamp(team.size + (pressed & KeyRight ? 1 : -1), 2, 4);
        sound(who + ".teammenu.value.snd");
    }
    if (pressed & confirm) {
        team.decided = true;
        sound(who + ".teammenu.done.snd");
    }
}

const Font* Game::font(const std::string& key) const {
    auto it = system_.fonts.find(static_cast<int>(system_.number(key, 0, -1)));
    return it == system_.fonts.end() ? nullptr : &it->second;
}

void Game::label(Video& video, const std::string& key, const std::string& value, int x, int y, SDL_Color color,
                 int scale) {
    video.text(font(key), value, x, y, static_cast<int>(system_.number(key, 2, 0)),
               static_cast<int>(system_.number(key, 1, 0)), color, scale, tintOf(system_, key));
}

void Game::portrait(Video& video, const Sprite& face, double x, double y, const std::string& key, bool flip,
                    double shrink) {
    Look look;
    look.flipH = flip;
    look.scaleX = video.width / 320.0 * system_.number(key, 0, 1) * shrink;
    look.scaleY = video.width / 320.0 * system_.number(key, 1, 1) * shrink;
    video.draw(face, x, y, look);
}

void Game::drawTitle(Video& video) {
    video.layers(system_.sprites, dressed(titleLayers_), 0, ticks_, 0, &system_.animations);
    int x = static_cast<int>(system_.number("title info.menu.pos", 0, 159));
    int y = static_cast<int>(system_.number("title info.menu.pos", 1, 158));
    int spacing = static_cast<int>(system_.number("title info.menu.item.spacing", 1, 13));
    int visible = static_cast<int>(system_.number("title info.menu.window.visibleitems", 0, 5));
    int above = static_cast<int>(system_.number("title info.menu.window.margins.y", 0, 12));
    int below = static_cast<int>(system_.number("title info.menu.window.margins.y", 1, 8));
    int count = static_cast<int>(items.size());
    SDL_Rect window{0, y - above, video.width, (std::min(visible, count) - 1) * spacing + above + below + 1};
    video.clip(&window);
    if (system_.number("title info.menu.boxcursor.visible", 0, 1) != 0) {
        int left = static_cast<int>(system_.number("title info.menu.boxcursor.coords", 0, -58));
        int up = static_cast<int>(system_.number("title info.menu.boxcursor.coords", 1, -10));
        int right = static_cast<int>(system_.number("title info.menu.boxcursor.coords", 2, 57));
        int down = static_cast<int>(system_.number("title info.menu.boxcursor.coords", 3, 2));
        Uint8 pulse = static_cast<Uint8>(48 + 32 * std::sin(ticks_ * 0.105));
        video.fill(x + left, y + (cursor_ - top_) * spacing + up, right - left + 1, down - up + 1,
                   {255, 255, 255, pulse}, Blend::Add);
    }
    for (int index = top_; index < std::min(count, top_ + visible); ++index) {
        std::string key = index == cursor_ ? "title info.menu.item.active.font" : "title info.menu.item.font";
        label(video, key, itemName(items[index].key, items[index].fallback), x, y + (index - top_) * spacing,
              {255, 255, 255, 255}, video.height / 240 * 2);
    }
    video.clip(nullptr);
    // The version, small in the corner, on OpenMugen's own screens only: a MUGEN screenpack's title is left as made.
    if (settings.mugen.empty() && settings.motif.empty())
        video.text(font("title info.menu.item.font"), OM_VERSION, video.width - 3, video.height - 3, -1, 0,
                   {255, 255, 255, 255}, 1, {150, 150, 150, 255});
}

void Game::drawOptions(Video& video) {
    video.layers(system_.sprites, dressed(system_.layers("optionbg")), 0, ticks_, 0, &system_.animations);
    if (modsPage_) return drawModsPage(video);
    std::vector<std::array<std::string, 2>> rows;
    if (experimental_) {
#ifdef OM_LUA
        std::string lua = settings.lua ? "On" : "Off";
#else
        std::string lua = "Not built";
#endif
#ifdef OM_GPU
        std::string renderer = settings.gpu ? "GPU" : "Classic";
#else
        std::string renderer = "Not built";
#endif
        rows = {{"Activate HD Mod", settings.hdMod ? "On" : "Off"},
                {"Activate Lua", lua},
                {"Renderer", renderer},
                {"Roster Columns", settings.selectColumns ? std::to_string(settings.selectColumns) : "Theme"},
                {"Roster Rows", settings.selectRows ? std::to_string(settings.selectRows) : "Theme"},
                {"Back", ""}};
        return drawMenuBox(video, "EXPERIMENTAL", rows);
    }
    if (keysPlayer_ < 0) {
        rows = {{"Difficulty", std::to_string(settings.difficulty)},
                {"Time Limit", settings.roundSeconds ? std::to_string(settings.roundSeconds) : "None"},
                {"Rounds", std::to_string(settings.rounds)},
                {"Master Volume", std::to_string(settings.volume)},
                {"Music Volume", std::to_string(settings.musicVolume)},
                {"Language", settings.language == "es" ? "Español" : "English"},
                {"Key Config P1", ""},
                {"Key Config P2", ""},
                {"Mods", ""},
                {"Experimental", ""},
                {"Return to Main Menu", ""}};
        return drawMenuBox(video, "OPTIONS", rows);
    }
    for (size_t action = 0; action < keyActions.size(); ++action) {
        bool waiting = binding_ && static_cast<int>(action) == option_;
        std::string key = waiting ? "..." : keyLabel(keysPlayer_, action, settings.keys[keysPlayer_]);
        rows.push_back({keyActions[action], key});
    }
    rows.push_back({"Default", ""});
    rows.push_back({"Back", ""});
    drawMenuBox(video, "KEYS P" + std::to_string(keysPlayer_ + 1), rows);
}

void Game::drawMenuBox(Video& video, const std::string& title, const std::vector<std::array<std::string, 2>>& rows) {
    double kx = video.width / 320.0;
    double ky = video.height / 240.0;
    auto x = [&](int v) { return static_cast<int>(v * kx); };
    auto y = [&](int v) { return static_cast<int>(v * ky); };
    int scale = static_cast<int>(ky) * 2;
    int count = static_cast<int>(rows.size());
    int step = count > 8 ? 13 : 15;  // the key list is longer: tighter rows keep it on screen
    video.fill(x(60), y(20), x(200), y(16), {0, 0, 0, 128});
    video.fill(x(60), y(44), x(200), y(count * step + 10), {0, 0, 0, 128});
    video.fill(x(62), y(49 + option_ * step), x(196), y(step - 2),
               {255, 255, 255, static_cast<Uint8>(48 + 32 * std::sin(ticks_ * 0.105))}, Blend::Add);
    auto write = [&](const std::string& key, const std::string& value, int px, int py, int align) {
        video.text(font(key), value, x(px), y(py), align, static_cast<int>(system_.number(key, 1, 0)),
                   {255, 255, 255, 255}, scale, tintOf(system_, key));
    };
    write("title info.menu.item.font", tr(title), 160, 32, 0);
    for (int i = 0; i < count; ++i) {
        std::string key = i == option_ ? "title info.menu.item.active.font" : "title info.menu.item.font";
        write(key, tr(rows[i][0]), 68, 59 + i * step, 1);
        write(key, tr(rows[i][1]), 252, 59 + i * step, -1);
    }
}

void Game::drawSelect(Video& video) {
    video.layers(system_.sprites, dressed(selectLayers_), 0, ticks_, 0, &system_.animations);
    SelectGrid grid = selectGrid(video.width);
    int columns = grid.columns;
    int rows = grid.rows;
    int page = columns * rows;
    int first = pick_[chosen_[0] && mode_ != Mode::Versus ? 1 : 0] / page * page;
    int scale = video.height / 240;
    bool empties = system_.number("select info.showemptyboxes", 0, 0) != 0;
    auto sprite = [&](const std::string& key, int group, int number) {
        return system_.sprites.find(static_cast<int>(system_.number(key, 0, group)),
                                    static_cast<int>(system_.number(key, 1, number)));
    };
    auto cell = [&](int slot) {
        return SDL_FPoint{static_cast<float>(grid.x + (slot % columns) * (grid.cellW + grid.gap)),
                          static_cast<float>(grid.y + (slot / columns) * (grid.cellH + grid.gap))};
    };
    auto inCell = [&](const Sprite& s, SDL_FPoint at) {
        Look look;
        look.scaleX = look.scaleY = grid.scale;
        video.draw(s, at.x, at.y, look);
    };
    for (int slot = 0; slot < page; ++slot) {
        int index = first + slot;
        bool filled = index < static_cast<int>(roster_.size());
        if (!filled && !empties) continue;
        SDL_FPoint at = cell(slot);
        if (const Sprite* background = sprite("select info.cell.bg.spr", 150, 0)) inCell(*background, at);
        if (!filled) continue;
        const Character* c = character(index, 1);
        if (!c) continue;
        if (const Sprite* face = c->sprites.find(9000, 0))
            portrait(video, *face, at.x, at.y, "select info.portrait.scale", false, grid.scale);
    }
    bool sides[2] = {true, mode_ == Mode::Versus || (!solo() && chosen_[0])};
    for (int p = 0; p < 2; ++p) {
        if (!sides[p]) continue;
        std::string who = "p" + std::to_string(p + 1);
        const Character* c = character(pick_[p], 1);
        if (c) {
            if (const Sprite* big = c->sprites.find(9000, 1))
                portrait(video, *big, system_.number("select info." + who + ".face.offset", 0, p ? 301 : 18),
                         system_.number("select info." + who + ".face.offset", 1, 13),
                         "select info." + who + ".face.scale", p == 1);
            label(video, "select info." + who + ".name.font", c->name,
                  static_cast<int>(system_.number("select info." + who + ".name.offset", 0, p ? 309 : 10)),
                  static_cast<int>(system_.number("select info." + who + ".name.offset", 1, 162)), {255, 255, 255, 255},
                  scale);
        }
        if (pick_[p] < first || pick_[p] >= first + page) continue;
        SDL_FPoint at = cell(pick_[p] - first);
        std::string state = chosen_[p] ? ".cursor.done" : ".cursor.active";
        const Sprite* mark = nullptr;
        auto moving =
            system_.animations.find(static_cast<int>(system_.number("select info." + who + state + ".anim", 0, -1)));
        if (moving != system_.animations.end()) {
            Frame frame = moving->second.sample(ticks_);
            mark = system_.sprites.find(frame.group, frame.number);
        } else {
            mark = sprite("select info." + who + state + ".spr",
                          p ? (chosen_[p] ? 171 : 170) : (chosen_[p] ? 161 : 160), 0);
        }
        bool blink =
            p == 1 && !chosen_[1] && system_.number("select info.p2.cursor.blink", 0, 0) != 0 && pick_[0] == pick_[1];
        if (mark && !(blink && (ticks_ / 6) % 2)) inCell(*mark, at);
    }
    static const int itemOf[] = {0, 1, 7, 8, 5};  // the title menu item of each Mode
    int item = coop_ ? 4 : teamPlay_ ? (mode_ == Mode::Versus ? 3 : 2) : itemOf[static_cast<int>(mode_)];
    const Item& title = items[item];
    for (int p = 0; p < 2; ++p)
        if (sides[p]) drawTeam(video, p, scale);
    label(video, "select info.title.font", itemName(title.key, title.fallback),
          static_cast<int>(system_.number("select info.title.offset", 0, 159)),
          static_cast<int>(system_.number("select info.title.offset", 1, 13)), {255, 255, 255, 255}, 2 * scale);
    if (chosen_[0] && chosen_[1] && !solo()) {
        std::string value = stageIndex_ == 0
                                ? tr("Stage: Random")
                                : tr("Stage ") + std::to_string(stageIndex_) + ": " + stageName(stageIndex_);
        std::string key = "select info.stage.active.font";
        if (stageDone_) key = "select info.stage.done.font";
        else if ((ticks_ / 2) % 2 && system_.has("select info.stage.active2.font"))
            key = "select info.stage.active2.font";
        label(video, key, value, static_cast<int>(system_.number("select info.stage.pos", 0, 160)),
              static_cast<int>(system_.number("select info.stage.pos", 1, 237)), {255, 255, 255, 255}, scale);
    }
    if (!error_.empty())
        video.text(nullptr, tr("COULD NOT LOAD"), video.width / 2, video.height / 2, 0, 0, {255, 90, 90, 255},
                   2 * scale);
}

// The team menu while a side settles its team, then the members picked so far above the name.
void Game::drawTeam(Video& video, int side, int scale) {
    const Team& team = teams_[side];
    std::string who = "select info.p" + std::to_string(side + 1);
    int x = static_cast<int>(system_.number(who + ".name.offset", 0, side ? 309 : 10));
    int y = static_cast<int>(system_.number(who + ".name.offset", 1, 162));
    if (!team.decided) {
        static const char* names[] = {"Single", "Simul", "Turns"};
        std::string key = who + ".name.font";
        auto write = [&](const std::string& text, int px, int py, int align, SDL_Color color) {
            video.text(font(key), text, px, py, align, static_cast<int>(system_.number(key, 1, 0)), color, scale,
                       tintOf(system_, key));
        };
        int left = side ? x - 90 : x;
        video.fill(left, 30, 90, 50, {0, 0, 0, 160});
        write(tr("TEAM MODE"), left + 45, 40, 0, {255, 255, 255, 255});
        for (int m = 0; m < 3; ++m) {
            std::string text = tr(names[m]);
            if (m == 2) text += " " + std::to_string(team.mode == TeamMode::Turns ? team.size : 2);
            if (static_cast<int>(team.mode) == m)
                video.fill(left + 4, 50 + m * 10, 82, 10,
                           {255, 255, 255, static_cast<Uint8>(48 + 32 * std::sin(ticks_ * 0.105))}, Blend::Add);
            write(text, left + 10, 54 + m * 10, 1, {255, 255, 255, 255});
        }
        return;
    }
    if (team.size < 2) return;
    for (size_t k = 0; k < team.members.size(); ++k) {
        if (const Character* c = character(team.members[k], 1))
            label(video, who + ".name.font", std::to_string(k + 1) + ". " + c->name, x,
                  y - 10 * static_cast<int>(team.members.size() - k), {200, 200, 200, 255}, scale);
    }
}

void Game::drawVersus(Video& video) {
    std::vector<Layer> layers = dressed(system_.layers("versusbg"));
    video.layers(system_.sprites, layers, 0, ticks_, 0, &system_.animations);
    int scale = video.height / 240;
    for (int p = 0; p < 2; ++p) {
        const Character* c = character(pick_[p], 1);
        if (!c) continue;
        std::string who = "p" + std::to_string(p + 1);
        if (const Sprite* big = c->sprites.find(9000, 1))
            portrait(video, *big, system_.number("vs screen." + who + ".offset", 0, p ? 299 : 20),
                     system_.number("vs screen." + who + ".offset", 1, 31), "vs screen." + who + ".scale",
                     system_.number("vs screen." + who + ".facing", 0, p ? -1 : 1) < 0);
        // A team lists every member under the first.
        const std::vector<int>& members = teams_[p].members;
        size_t count = std::max<size_t>(1, members.size());
        for (size_t k = 0; k < count; ++k) {
            const Character* member = members.empty() ? c : character(members[k], 1);
            if (!member) continue;
            label(video, "vs screen." + who + ".name.font", member->name,
                  static_cast<int>(system_.number("vs screen." + who + ".name.offset", 0, p ? 241 : 78)),
                  static_cast<int>(system_.number("vs screen." + who + ".name.offset", 1, 190)) +
                      static_cast<int>(k) * 14,
                  {255, 255, 255, 255}, 2 * scale);
        }
    }
    video.layers(system_.sprites, layers, 0, ticks_, 0, &system_.animations, true);
    if (solo()) {
        std::string match = system_.text("vs screen.match.text", "Match %i");
        size_t mark = match.find("%i");
        if (mark != std::string::npos) match.replace(mark, 2, std::to_string(opponent_ + 1));
        label(video, "vs screen.match.font", match, static_cast<int>(system_.number("vs screen.match.offset", 0, 159)),
              static_cast<int>(system_.number("vs screen.match.offset", 1, 12)), {255, 255, 255, 255}, 2 * scale);
    }
}

}
