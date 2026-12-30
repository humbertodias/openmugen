// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "menu.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "random.hpp"
#include "render.hpp"
#include "text.hpp"

namespace om {

namespace {

constexpr uint16_t confirm = KeyA | KeyB | KeyC | KeyX | KeyY | KeyZ | KeyStart;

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
                                 {"options", "OPTIONS"},
                                 {"exit", "EXIT"}};

double localWidth(const std::filesystem::path& def) {
    for (const Section& s : parseIni(def))
        if ((s.title == "info" || s.title == "stageinfo") && !s.get("localcoord").empty())
            return numberAt(splitList(s.get("localcoord")), 0, 320);
    return 320;
}

}

Game::Game(Settings s) : settings(std::move(s)) {
    std::filesystem::path system = settings.engineData / "system.def";
    std::filesystem::path fight = settings.engineData / "fight.def";
    if (!settings.mugen.empty()) {
        system = settings.mugen / "data" / "system.def";
        if (!settings.motif.empty()) {
            system = resolveFile(settings.mugen, settings.motif.string());
            if (!std::filesystem::exists(system)) throw std::runtime_error("motif not found: " + system.string());
        }
    }
    system_.load(system);
    if (!settings.mugen.empty()) {
        fight = resolveFile(system.parent_path(), system_.text("files.fight", "fight.def"));
        if (!std::filesystem::exists(fight)) fight = settings.mugen / "data" / "fight.def";
    }
    fight_.load(fight);
    titleLayers_ = system_.layers("titlebg");
    selectLayers_ = system_.layers("selectbg");
    scan();
}

void Game::scan() {
    auto addStage = [&](const std::filesystem::path& def) {
        if (std::filesystem::exists(def) && localWidth(def) <= 320 &&
            std::find(stages_.begin(), stages_.end(), def) == stages_.end())
            stages_.push_back(def);
    };
    auto addCharacter = [&](const std::string& name, const std::filesystem::path& def, const std::string& stage) {
        if (!std::filesystem::exists(def) || localWidth(def) > 320) return;
        roster_.push_back({name, def, stage});
    };
    if (!settings.mugen.empty()) {
        for (const Section& s : parseIni(settings.mugen / "data" / "select.def")) {
            for (const std::string& line : s.lines) {
                auto parts = splitList(line);
                if (s.title == "characters" && !parts[0].empty()) {
                    std::string name = parts[0];
                    std::filesystem::path def = name.find('.') != std::string::npos
                                                    ? resolveFile(settings.mugen / "chars", name)
                                                    : settings.mugen / "chars" / name / (name + ".def");
                    std::string stage = parts.size() > 1 ? parts[1] : "";
                    addCharacter(name, def, stage);
                    if (!stage.empty()) addStage(resolveFile(settings.mugen, stage));
                } else if (s.title == "extrastages") {
                    addStage(resolveFile(settings.mugen, parts[0]));
                }
            }
        }
    } else {
        if (std::filesystem::is_directory(settings.games))
            for (const auto& folder : std::filesystem::directory_iterator(settings.games)) {
                std::string name = folder.path().filename().string();
                addCharacter(name, folder.path() / (name + ".def"), "");
            }
        std::filesystem::path scenes = settings.engineData / "stages";
        if (std::filesystem::is_directory(scenes))
            for (const auto& file : std::filesystem::directory_iterator(scenes))
                if (file.path().extension() == ".def") addStage(file.path());
    }
    if (roster_.empty()) throw std::runtime_error("no characters found");
}

const Character* Game::character(int index, int palette) {
    auto key = std::make_pair(index, palette);
    auto it = characters_.find(key);
    if (it != characters_.end()) return it->second.get();
    auto loaded = std::make_unique<Character>();
    std::vector<std::filesystem::path> data;
    if (!settings.mugen.empty()) data.push_back(settings.mugen / "data");
    data.push_back(settings.engineData);
    try {
        loaded->load(roster_[index].def, data, palette);
    } catch (const std::exception& e) {
        error_ = e.what();
        return nullptr;
    }
    return (characters_[key] = std::move(loaded)).get();
}

void Game::sound(const std::string& key) {
    if (system_.has(key))
        sounds_.push_back(
            {&system_.sounds, static_cast<int>(system_.number(key, 0)), static_cast<int>(system_.number(key, 1))});
}

std::vector<Sound> Game::takeSounds() {
    std::vector<Sound> out;
    out.swap(sounds_);
    return out;
}

void Game::fightNow(const std::string& first, const std::string& second, const std::string& stage) {
    const std::string names[2] = {first, second};
    for (int i = 0; i < 2; ++i) {
        std::filesystem::path given(names[i]);
        if (std::filesystem::exists(given)) {
            roster_.push_back({given.stem().string(), given, ""});
            pick_[i] = static_cast<int>(roster_.size()) - 1;
            continue;
        }
        for (size_t r = 0; r < roster_.size(); ++r)
            if (roster_[r].name == names[i]) pick_[i] = static_cast<int>(r);
    }
    for (size_t i = 0; i < stages_.size(); ++i)
        if (stages_[i].stem() == stage || stages_[i] == stage) stageIndex_ = static_cast<int>(i) + 1;
    mode_ = Mode::Versus;
    beginFight(false);
}

int Game::fadeTime(const char* side) const {
    const char* section = screen_ == Screen::Title || screen_ == Screen::Options ? "title info"
                          : screen_ == Screen::Select                            ? "select info"
                          : screen_ == Screen::Versus                            ? "vs screen"
                                                                                 : nullptr;
    return section ? static_cast<int>(system_.number(std::string(section) + "." + side + ".time", 0, 10)) : 0;
}

void Game::go(std::function<void()> next) {
    pending_ = std::move(next);
    leaving_ = 0;
}

std::string Game::stageName(int index) const {
    if (index <= 0 || index > static_cast<int>(stages_.size())) return "";
    std::string name = stages_[index - 1].stem().string();
    for (const Section& s : parseIni(stages_[index - 1]))
        if (s.title == "info") name = unquote(s.get("displayname", s.get("name", name)));
    return name;
}

void Game::openSelect() {
    screen_ = Screen::Select;
    chosen_[0] = chosen_[1] = false;
    stageDone_ = false;
    error_.clear();
    ticks_ = 0;
}

void Game::beginVersus() {
    screen_ = Screen::Versus;
    ticks_ = 0;
}

void Game::beginFight(bool intro) {
    const Character* first = character(pick_[0], 1);
    const Character* second = character(pick_[1], pick_[0] == pick_[1] ? 2 : 1);
    if (!first || !second) {
        std::string problem = error_;
        openSelect();
        error_ = problem;
        return;
    }
    static const Stage plain;
    stage_ = &plain;
    if (!stages_.empty()) {
        int chosen = stageIndex_ > 0 ? stageIndex_ - 1 : randomBelow(static_cast<int>(stages_.size()));
        stage_ = &arena(stages_[chosen]);
    }
    match_ = std::make_unique<Match>(*first, *second, stage_->bounds);
    if (!fight_.common.waves.empty()) match_->useCommonSounds(&fight_.common);
    match_->useCommonAnimations(&fight_.fxAnimations);
    match_->timeLimit = mode_ == Mode::Training ? 0 : settings.roundSeconds * 60;
    int rounds = mode_ == Mode::Survival ? 1 : settings.rounds;
    rounds_ = std::make_unique<Rounds>(fight_, *match_, rounds, intro, mode_ == Mode::Training);
    if (mode_ == Mode::Survival && opponent_ > 0) match_->fighter(0).life = survivorLife_;
    screen_ = Screen::Fight;
    ticks_ = 0;
}

const Stage& Game::arena(const std::filesystem::path& def) {
    auto& loaded = arenas_[def];
    if (!loaded) {
        loaded = std::make_unique<Stage>();
        try {
            loaded->load(def);
        } catch (const std::exception&) {
            loaded = std::make_unique<Stage>();
        }
    }
    return *loaded;
}

void Game::drawMatch(Video& video, Match& match, const std::string& stage, int ticks, bool boxes) {
    static const Stage plain;
    const Stage* where = &plain;
    for (const std::filesystem::path& def : stages_)
        if (def.stem() == stage || def == stage) where = &arena(def);
    video.resize(canvasWidth(), canvasHeight());
    video.beginScene();
    drawScene(video, match, *where, &fight_, ticks, boxes);
    video.endScene();
}

void Game::leaveFight() {
    int winner = rounds_->champion();
    if (solo() && winner == 0 && opponent_ + 1 < static_cast<int>(roster_.size())) {
        survivorLife_ = match_->fighter(0).life;
        ++opponent_;
        nextOpponent();
        beginVersus();
    } else if (solo()) {
        screen_ = Screen::Title;
    } else {
        openSelect();
    }
    rounds_.reset();
    match_.reset();
}

// Arcade meets the roster in order, Survival in a random order; the stage is the opponent's own, if any.
void Game::nextOpponent() {
    pick_[1] = mode_ == Mode::Survival ? order_[opponent_] : opponent_;
    stageIndex_ = 0;
    const std::string& home = roster_[pick_[1]].stage;
    for (size_t i = 0; i < stages_.size(); ++i)
        if (!home.empty() && stages_[i] == resolveFile(settings.mugen, home)) stageIndex_ = static_cast<int>(i) + 1;
}

void Game::restart() {
    if (match_) rounds_ = std::make_unique<Rounds>(fight_, *match_, settings.rounds, false, mode_ == Mode::Training);
}

void Game::back() {
    if (pending_) return;
    if (screen_ == Screen::Title) {
        sound("title info.cancel.snd");
        quit_ = true;
        return;
    }
    if (screen_ == Screen::Options && keysPlayer_ >= 0) {
        sound("title info.cancel.snd");
        if (binding_) {
            binding_ = false;
        } else {
            option_ = 4 + keysPlayer_;
            keysPlayer_ = -1;
        }
        return;
    }
    if (screen_ == Screen::Options && !settings.config.empty()) {
        try {
            saveOptions(settings, settings.config);
        } catch (const std::exception&) {
            // A read-only folder only loses the saved options.
        }
    }
    sound(screen_ == Screen::Select ? "select info.cancel.snd" : "title info.cancel.snd");
    Screen from = screen_;
    go([this, from] {
        rounds_.reset();
        match_.reset();
        if (from == Screen::Fight || from == Screen::Versus) {
            openSelect();
        } else {
            screen_ = Screen::Title;
            ticks_ = 0;
        }
    });
}

uint16_t Game::think(int player) {
    Fighter& me = match_->fighter(player);
    Fighter& foe = match_->fighter(1 - player);
    if (--thinkTime_[player] > 0) return thought_[player];
    thinkTime_[player] = 4 + randomBelow(22 - settings.difficulty * 2);
    uint16_t towards = foe.x > me.x ? KeyRight : KeyLeft;
    uint16_t away = foe.x > me.x ? KeyLeft : KeyRight;
    double distance = std::fabs(foe.x - me.x);
    int roll = randomBelow(100);
    uint16_t keys = 0;
    if (foe.moveType == 'A' && distance < 90 && roll < settings.difficulty * 10) {
        keys = away | (roll % 2 ? KeyDown : 0);
    } else if (distance > 65) {
        keys = roll < 75 ? towards : roll < 85 ? static_cast<uint16_t>(towards | KeyUp) : 0;
    } else if (roll < 30 + settings.difficulty * 6 && !(thought_[player] & confirm)) {
        static const uint16_t attacks[] = {KeyX, KeyY, KeyA, KeyB};
        keys = attacks[randomBelow(4)] | (randomBelow(4) == 0 ? KeyDown : 0);
    } else {
        keys = roll % 3 == 0 ? away : 0;
    }
    return thought_[player] = keys;
}

void Game::step(Keys keys) {
    uint16_t pressed[2] = {static_cast<uint16_t>(keys.first & ~previous_[0]),
                           static_cast<uint16_t>(keys.second & ~previous_[1])};
    previous_[0] = keys.first;
    previous_[1] = keys.second;
    ++ticks_;
    if (pending_) {
        if (++leaving_ >= fadeTime("fadeout")) {
            auto next = std::move(pending_);
            pending_ = nullptr;
            next();
        }
        return;
    }
    switch (screen_) {
        case Screen::Title:
            stepTitle(pressed[0] | pressed[1]);
            break;
        case Screen::Options:
            stepOptions(pressed[0] | pressed[1]);
            break;
        case Screen::Select:
            stepSelect(pressed[0], pressed[1]);
            break;
        case Screen::Versus:
            if (ticks_ >= system_.number("vs screen.time", 0, 150) ||
                (ticks_ > 10 && ((pressed[0] | pressed[1]) & confirm)))
                go([this] { beginFight(true); });
            break;
        case Screen::Fight: {
            uint16_t first = mode_ == Mode::Watch ? think(0) : keys.first;
            uint16_t second = keys.second;
            if (mode_ == Mode::Watch || solo()) second = think(1);
            rounds_->step(first, second);
            sounds_.insert(sounds_.end(), match_->events.sounds.begin(), match_->events.sounds.end());
            match_->events.sounds.clear();
            if (rounds_->finished()) leaveFight();
            break;
        }
    }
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
    if (key.rfind("team", 0) == 0 || key == "survivalcoop") return;
    sound("title info.cursor.done.snd");
    if (key == "exit") {
        quit_ = true;
    } else if (key == "options") {
        go([this] {
            screen_ = Screen::Options;
            option_ = 0;
            keysPlayer_ = -1;
            ticks_ = 0;
        });
    } else {
        Mode mode = key == "arcade"     ? Mode::Arcade
                    : key == "versus"   ? Mode::Versus
                    : key == "survival" ? Mode::Survival
                    : key == "training" ? Mode::Training
                                        : Mode::Watch;
        go([this, mode] {
            mode_ = mode;
            pick_[0] = pick_[1] = 0;
            stageIndex_ = 0;
            openSelect();
        });
    }
}

void Game::stepOptions(uint16_t pressed) {
    if (keysPlayer_ >= 0) return stepKeys(pressed);
    constexpr int count = 7;
    if (pressed & KeyUp) option_ = (option_ + count - 1) % count;
    if (pressed & KeyDown) option_ = (option_ + 1) % count;
    if (pressed & (KeyUp | KeyDown)) sound("option info.cursor.move.snd");
    int change = pressed & KeyRight ? 1 : pressed & KeyLeft ? -1 : 0;
    if (change && option_ < 4) {
        sound("option info.cursor.move.snd");
        if (option_ == 0) settings.difficulty = std::clamp(settings.difficulty + change, 1, 8);
        if (option_ == 1) settings.roundSeconds = std::clamp(settings.roundSeconds + change * 33, 0, 99);
        if (option_ == 2) settings.rounds = std::clamp(settings.rounds + change, 1, 5);
        if (option_ == 3) settings.volume = std::clamp(settings.volume + change * 10, 0, 100);
    }
    if (!(pressed & confirm)) return;
    if (option_ == 4 || option_ == 5) {
        sound("title info.cursor.done.snd");
        keysPlayer_ = option_ - 4;
        option_ = 0;
    } else if (option_ == count - 1) {
        back();
    }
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
        option_ = 4 + keysPlayer_;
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
    int columns = std::max(1, static_cast<int>(system_.number("select info.columns", 0, 5)));
    int total = static_cast<int>(roster_.size());
    if (mode_ != Mode::Versus) first |= second;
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
    auto choose = [&](int player, uint16_t keys) {
        if (chosen_[player]) return;
        move(player, keys);
        if (keys & confirm) {
            chosen_[player] = true;
            sound("select info.p" + std::to_string(player + 1) + ".cursor.done.snd");
        }
    };
    if (mode_ == Mode::Versus) {
        choose(0, first);
        choose(1, second);
    } else if (!chosen_[0]) {
        choose(0, first);
        if (chosen_[0] && solo()) {
            chosen_[1] = true;
            go([this] {
                opponent_ = 0;
                order_.resize(roster_.size());
                for (size_t i = 0; i < order_.size(); ++i) order_[i] = static_cast<int>(i);
                for (size_t i = order_.size(); i > 1; --i)
                    std::swap(order_[i - 1], order_[randomBelow(static_cast<int>(i))]);
                nextOpponent();
                beginVersus();
            });
        }
    } else {
        choose(1, first);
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

void Game::draw(Video& video, bool boxes) {
    video.resize(canvasWidth(), canvasHeight());
    switch (screen_) {
        case Screen::Title:
            drawTitle(video);
            break;
        case Screen::Options:
            drawOptions(video);
            break;
        case Screen::Select:
            drawSelect(video);
            break;
        case Screen::Versus:
            drawVersus(video);
            break;
        case Screen::Fight:
            video.beginScene();
            drawScene(video, *match_, *stage_, &fight_, ticks_, boxes);
            video.endScene();
            rounds_->draw(video);
            return;
    }
    if (pending_) video.fade((leaving_ + 1.0) / std::max(1, fadeTime("fadeout")));
    else if (ticks_ < fadeTime("fadein")) video.fade(1.0 - ticks_ / static_cast<double>(fadeTime("fadein")));
}

void Game::portrait(Video& video, const Sprite& face, double x, double y, const std::string& key, bool flip) {
    Look look;
    look.flipH = flip;
    look.scaleX = video.width / 320.0 * system_.number(key, 0, 1);
    look.scaleY = video.width / 320.0 * system_.number(key, 1, 1);
    video.draw(face, x, y, look);
}

void Game::drawTitle(Video& video) {
    video.layers(system_.sprites, titleLayers_, 0, ticks_, 0, &system_.animations);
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
        label(video, key,
              system_.text(std::string("title info.menu.itemname.") + items[index].key, items[index].fallback), x,
              y + (index - top_) * spacing, {255, 255, 255, 255}, video.height / 240 * 2);
    }
    video.clip(nullptr);
}

void Game::drawOptions(Video& video) {
    video.layers(system_.sprites, system_.layers("optionbg"), 0, ticks_, 0, &system_.animations);
    std::vector<std::array<std::string, 2>> rows;
    if (keysPlayer_ < 0) {
        rows = {{"Difficulty", std::to_string(settings.difficulty)},
                {"Time Limit", settings.roundSeconds ? std::to_string(settings.roundSeconds) : "None"},
                {"Rounds", std::to_string(settings.rounds)},
                {"Master Volume", std::to_string(settings.volume)},
                {"Key Config P1", ""},
                {"Key Config P2", ""},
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
    write("title info.menu.item.font", title, 160, 32, 0);
    for (int i = 0; i < count; ++i) {
        std::string key = i == option_ ? "title info.menu.item.active.font" : "title info.menu.item.font";
        write(key, rows[i][0], 68, 59 + i * step, 1);
        write(key, rows[i][1], 252, 59 + i * step, -1);
    }
}

void Game::drawSelect(Video& video) {
    video.layers(system_.sprites, selectLayers_, 0, ticks_, 0, &system_.animations);
    int columns = std::max(1, static_cast<int>(system_.number("select info.columns", 0, 5)));
    int rows = std::max(1, static_cast<int>(system_.number("select info.rows", 0, 2)));
    int px = static_cast<int>(system_.number("select info.pos", 0, 90));
    int py = static_cast<int>(system_.number("select info.pos", 1, 170));
    int cellW = static_cast<int>(system_.number("select info.cell.size", 0, 27));
    int cellH = static_cast<int>(system_.number("select info.cell.size", 1, 27));
    int gap = static_cast<int>(system_.number("select info.cell.spacing", 0, 2));
    int page = columns * rows;
    int first = pick_[chosen_[0] && mode_ != Mode::Versus ? 1 : 0] / page * page;
    int scale = video.height / 240;
    bool empties = system_.number("select info.showemptyboxes", 0, 0) != 0;
    auto sprite = [&](const std::string& key, int group, int number) {
        return system_.sprites.find(static_cast<int>(system_.number(key, 0, group)),
                                    static_cast<int>(system_.number(key, 1, number)));
    };
    auto cell = [&](int slot) {
        return SDL_Point{px + (slot % columns) * (cellW + gap), py + (slot / columns) * (cellH + gap)};
    };
    for (int slot = 0; slot < page; ++slot) {
        int index = first + slot;
        bool filled = index < static_cast<int>(roster_.size());
        if (!filled && !empties) continue;
        SDL_Point at = cell(slot);
        if (const Sprite* background = sprite("select info.cell.bg.spr", 150, 0))
            video.sprite(*background, at.x, at.y);
        if (!filled) continue;
        const Character* c = character(index, 1);
        if (!c) continue;
        if (const Sprite* face = c->sprites.find(9000, 0))
            portrait(video, *face, at.x, at.y, "select info.portrait.scale", false);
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
                  static_cast<int>(system_.number("select info." + who + ".name.offset", 1, 162)),
                  {255, 255, 255, 255}, scale);
        }
        if (pick_[p] < first || pick_[p] >= first + page) continue;
        SDL_Point at = cell(pick_[p] - first);
        std::string state = chosen_[p] ? ".cursor.done" : ".cursor.active";
        const Sprite* mark = nullptr;
        auto moving = system_.animations.find(
            static_cast<int>(system_.number("select info." + who + state + ".anim", 0, -1)));
        if (moving != system_.animations.end()) {
            Frame frame = moving->second.sample(ticks_);
            mark = system_.sprites.find(frame.group, frame.number);
        } else {
            mark = sprite("select info." + who + state + ".spr",
                          p ? (chosen_[p] ? 171 : 170) : (chosen_[p] ? 161 : 160), 0);
        }
        bool blink = p == 1 && !chosen_[1] && system_.number("select info.p2.cursor.blink", 0, 0) != 0 &&
                     pick_[0] == pick_[1];
        if (mark && !(blink && (ticks_ / 6) % 2)) video.sprite(*mark, at.x, at.y);
    }
    static const int itemOf[] = {0, 1, 7, 8, 5};  // the title menu item of each Mode
    const Item& title = items[itemOf[static_cast<int>(mode_)]];
    label(video, "select info.title.font",
          system_.text(std::string("title info.menu.itemname.") + title.key, title.fallback),
          static_cast<int>(system_.number("select info.title.offset", 0, 159)),
          static_cast<int>(system_.number("select info.title.offset", 1, 13)), {255, 255, 255, 255}, 2 * scale);
    if (chosen_[0] && chosen_[1] && !solo()) {
        std::string value = stageIndex_ == 0 ? "Stage: Random"
                                             : "Stage " + std::to_string(stageIndex_) + ": " + stageName(stageIndex_);
        std::string key = "select info.stage.active.font";
        if (stageDone_) key = "select info.stage.done.font";
        else if ((ticks_ / 2) % 2 && system_.has("select info.stage.active2.font"))
            key = "select info.stage.active2.font";
        label(video, key, value, static_cast<int>(system_.number("select info.stage.pos", 0, 160)),
              static_cast<int>(system_.number("select info.stage.pos", 1, 237)), {255, 255, 255, 255}, scale);
    }
    if (!error_.empty())
        video.text(nullptr, "COULD NOT LOAD", video.width / 2, video.height / 2, 0, 0, {255, 90, 90, 255}, 2 * scale);
}

void Game::drawVersus(Video& video) {
    std::vector<Layer> layers = system_.layers("versusbg");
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
        label(video, "vs screen." + who + ".name.font", c->name,
              static_cast<int>(system_.number("vs screen." + who + ".name.offset", 0, p ? 241 : 78)),
              static_cast<int>(system_.number("vs screen." + who + ".name.offset", 1, 190)), {255, 255, 255, 255},
              2 * scale);
    }
    video.layers(system_.sprites, layers, 0, ticks_, 0, &system_.animations, true);
    if (solo()) {
        std::string match = system_.text("vs screen.match.text", "Match %i");
        size_t mark = match.find("%i");
        if (mark != std::string::npos) match.replace(mark, 2, std::to_string(opponent_ + 1));
        label(video, "vs screen.match.font", match,
              static_cast<int>(system_.number("vs screen.match.offset", 0, 159)),
              static_cast<int>(system_.number("vs screen.match.offset", 1, 12)), {255, 255, 255, 255}, 2 * scale);
    }
}

}
