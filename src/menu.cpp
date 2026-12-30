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
    std::filesystem::path folder = system.parent_path();
    const char* names[] = {"title", "select", "vs"};
    for (size_t i = 0; i < menuMusic_.size(); ++i) {
        std::string key = std::string("music.") + names[i] + ".bgm";
        MusicCue& cue = menuMusic_[i];
        cue.file = findMusic(system_.text(key), {folder, folder.parent_path(), settings.mugen});
        cue.loop = system_.number(key + ".loop", 0, 1) != 0;
        cue.loopStart = static_cast<long>(system_.number(key + ".loopstart", 0, 0));
        cue.loopEnd = static_cast<long>(system_.number(key + ".loopend", 0, -1));
    }
    scan();
}

MusicCue Game::music() const {
    switch (screen_) {
        case Screen::Title:
        case Screen::Options: return menuMusic_[0];
        case Screen::Select: return menuMusic_[1];
        case Screen::Versus: return menuMusic_[2];
        case Screen::Fight: return stage_ ? stage_->music : MusicCue{};
        case Screen::Story: {
            const Storyboard::Scene* scene = storyPlayer_ ? storyPlayer_->scene() : nullptr;
            return scene ? scene->music : MusicCue{};
        }
    }
    return {};
}

void Game::scan() {
    auto addStage = [&](const std::filesystem::path& def) {
        if (std::filesystem::exists(def) && std::find(stages_.begin(), stages_.end(), def) == stages_.end())
            stages_.push_back(def);
    };
    auto addCharacter = [&](const std::string& name, const std::filesystem::path& def, const std::string& stage) {
        if (!std::filesystem::exists(def)) return;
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
    loaded->fitHeight = settings.hdMod;
    loaded->useLua = settings.lua;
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

void Game::beginVersus() {
    screen_ = Screen::Versus;
    ticks_ = 0;
}

void Game::beginFight(bool intro, bool nextTurn) {
    // Simul puts the whole team on screen; Single and Turns the member whose turn it is.
    std::vector<const Character*> cast[2];
    std::map<int, int> uses;  // a character on screen more than once takes its next palette
    for (int side = 0; side < 2; ++side) {
        Team& team = teams_[side];
        if (team.members.empty()) team.members = {pick_[side]};
        std::vector<int> fighters = {team.members[std::min<size_t>(team.turn, team.members.size() - 1)]};
        if (team.mode == TeamMode::Simul && team.members.size() > 1) fighters = team.members;
        for (int index : fighters) cast[side].push_back(character(index, std::min(++uses[index], 4)));
    }
    for (const auto& side : cast)
        for (const Character* c : side)
            if (!c) {
                std::string problem = error_;
                openSelect();
                error_ = problem;
                return;
            }
    static const Stage plain;
    stage_ = &plain;
    if (!stages_.empty()) {
        if (!nextTurn)
            arena_ = stageIndex_ > 0 ? stageIndex_ - 1 : randomBelow(static_cast<int>(stages_.size()));
        stage_ = &arena(stages_[arena_]);
    }
    rounds_.reset();
    match_ = std::make_unique<Match>(*cast[0][0], *cast[1][0], stage_->bounds);
    for (int side = 0; side < 2; ++side)
        if (cast[side].size() > 1) match_->addPartner(*cast[side][1], side);
    if (!fight_.common.waves.empty()) match_->useCommonSounds(&fight_.common);
    match_->useCommonAnimations(&fight_.fxAnimations);
    match_->timeLimit = mode_ == Mode::Training ? 0 : settings.roundSeconds * 60;
    for (int slot = 0; slot < 4; ++slot) {
        Fighter* f = slot < 2 ? &match_->fighter(slot) : match_->partner(slot - 2);
        if (f) f->aiLevel = computer(slot) ? settings.difficulty : 0;
    }
    int rounds = mode_ == Mode::Survival || turnsMatch() ? 1 : settings.rounds;
    rounds_ = std::make_unique<Rounds>(fight_, *match_, rounds, intro, mode_ == Mode::Training);
    if (mode_ == Mode::Survival && opponent_ > 0) match_->fighter(0).life = survivorLife_;
    for (int side = 0; side < 2 && turnsMatch(); ++side) {
        if (teams_[side].life[0] > 0) match_->fighter(side).life = teams_[side].life[0];
        if (Fighter* p = match_->partner(side); p && teams_[side].life[1] > 0) p->life = teams_[side].life[1];
    }
    screen_ = Screen::Fight;
    ticks_ = 0;
}

const Stage& Game::arena(const std::filesystem::path& def) {
    auto& loaded = arenas_[def];
    if (!loaded) {
        loaded = std::make_unique<Stage>();
        loaded->wide = settings.hdMod;
        try {
            loaded->load(def);
        } catch (const std::exception&) {
            loaded = std::make_unique<Stage>();
        }
    }
    return *loaded;
}

int Game::detailFor(Match& match, const Stage& stage) {
    double smallest = std::min({stage.unit, match.fighter(0).character.unit, match.fighter(1).character.unit});
    return std::clamp(static_cast<int>(std::lround(1 / smallest)), 1, 4);
}

void Game::drawMatch(Video& video, Match& match, const std::string& stage, int ticks, bool boxes) {
    static const Stage plain;
    const Stage* where = &plain;
    for (const std::filesystem::path& def : stages_)
        if (def.stem() == stage || def == stage) where = &arena(def);
    video.resize(canvasHeight() * where->screenWidth / 240, canvasHeight(), settings.hdMod ? detailFor(match, *where) : 1);
    video.beginScene(match.zoom, where->screenWidth);
    drawScene(video, match, *where, &fight_, ticks, boxes);
    video.endScene();
}

void Game::leaveFight() {
    int winner = rounds_->champion();
    if (turnsMatch()) {
        // The winner keeps its life into the next fight; the loser sends in its next member.
        bool out[2];
        for (int side = 0; side < 2; ++side) {
            Team& team = teams_[side];
            if (winner == side) {
                team.life[0] = std::max(1, match_->fighter(side).life);
                team.life[1] = match_->partner(side) ? std::max(1, match_->partner(side)->life) : 0;
            } else {
                team.life[0] = team.life[1] = 0;
                ++team.turn;
            }
            out[side] = team.turn >= (team.mode == TeamMode::Turns ? team.size : 1);
        }
        if (!out[0] && !out[1]) return beginFight(true, true);
        winner = out[0] && out[1] ? 2 : out[0] ? 1 : 0;
    }
    if (solo() && winner == 0 && rosterAt_ < static_cast<int>(roster_.size())) {
        survivorLife_ = match_->fighter(0).life;
        ++opponent_;
        teams_[0].turn = 0;
        teams_[0].life[0] = teams_[0].life[1] = 0;
        nextOpponent();
        beginVersus();
    } else if (mode_ == Mode::Arcade && winner == 0) {
        // The whole roster beaten: player 1's ending, then the title.
        const Character* hero = character(teams_[0].members.empty() ? pick_[0] : teams_[0].members[0], 1);
        playStory(hero ? hero->ending : std::filesystem::path(), [this] {
            screen_ = Screen::Title;
            ticks_ = 0;
        });
    } else if (solo()) {
        screen_ = Screen::Title;
    } else {
        openSelect();
    }
    rounds_.reset();
    match_.reset();
}

// Arcade meets the roster in order, Survival in a random order, a team of the player's size at a time;
// the stage is the first opponent's own, if any.
void Game::nextOpponent() {
    Team& cpu = teams_[1];
    cpu.members.clear();
    cpu.turn = 0;
    cpu.life[0] = cpu.life[1] = 0;
    for (int k = 0; k < cpu.size; ++k)
        cpu.members.push_back(order_[(rosterAt_ + k) % static_cast<int>(order_.size())]);
    rosterAt_ += cpu.size;
    pick_[1] = cpu.members[0];
    stageIndex_ = 0;
    const std::string& home = roster_[pick_[1]].stage;
    for (size_t i = 0; i < stages_.size(); ++i)
        if (!home.empty() && stages_[i] == resolveFile(settings.mugen, home)) stageIndex_ = static_cast<int>(i) + 1;
}

void Game::playStory(const std::filesystem::path& def, std::function<void()> then) {
    auto story = std::make_unique<Storyboard>();
    try {
        if (def.empty() || !std::filesystem::exists(def)) throw std::runtime_error("no storyboard");
        story->load(def);
        if (story->scenes.empty()) throw std::runtime_error("empty storyboard");
    } catch (const std::exception&) {
        return then();
    }
    story_ = std::move(story);
    storyPlayer_ = std::make_unique<StoryPlayer>(*story_);
    afterStory_ = std::move(then);
    screen_ = Screen::Story;
    ticks_ = 0;
}

// The scene's clear color, its layers' animations at their positions, then the fade over everything.
void Game::drawStory(Video& video) {
    const Storyboard::Scene* scene = storyPlayer_ ? storyPlayer_->scene() : nullptr;
    if (!scene) return;
    double k = video.height / 240.0;
    double left = (video.width - 320 * k) / 2;
    auto [r, g, b] = scene->clearColor;
    video.fill(0, 0, video.width, video.height,
               {static_cast<Uint8>(r), static_cast<Uint8>(g), static_cast<Uint8>(b), 255});
    int tick = storyPlayer_->tick();
    for (const Storyboard::Layer& layer : scene->layers) {
        if (tick < layer.start || (layer.end >= 0 && tick >= layer.end)) continue;
        auto it = story_->animations.find(layer.anim);
        if (it == story_->animations.end() || it->second.frames.empty()) continue;
        Frame frame = it->second.sample(tick - layer.start);
        const Sprite* s = frame.group < 0 ? nullptr : story_->sprites.find(frame.group, frame.number);
        if (!s) continue;
        Look look;
        look.flipH = frame.flipH;
        look.flipV = frame.flipV;
        look.scaleX = look.scaleY = k;
        look.blend = frame.additive ? Blend::Add : Blend::Normal;
        look.alpha = std::clamp(frame.alpha, 0, 255);
        video.draw(*s, left + (layer.x + frame.x) * k, (layer.y + frame.y) * k, look);
    }
    std::array<int, 3> color{};
    int alpha = storyPlayer_->fade(color);
    if (alpha > 0)
        video.fill(0, 0, video.width, video.height,
                   {static_cast<Uint8>(color[0]), static_cast<Uint8>(color[1]), static_cast<Uint8>(color[2]),
                    static_cast<Uint8>(alpha)});
}

void Game::restart() {
    if (match_) rounds_ = std::make_unique<Rounds>(fight_, *match_, settings.rounds, false, mode_ == Mode::Training);
}

void Game::back() {
    if (pending_) return;
    if (screen_ == Screen::Story) {
        if (storyPlayer_) storyPlayer_->step(true);
        return;
    }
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
            option_ = 5 + keysPlayer_;
            keysPlayer_ = -1;
        }
        return;
    }
    if (screen_ == Screen::Options && experimental_) {
        sound("title info.cancel.snd");
        experimental_ = false;
        option_ = 7;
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

// Whether the CPU plays a slot: the leaders (0, 1) as the mode says; the partners (2, 3) always,
// but player 1's partner in Team Co-op.
bool Game::computer(int slot) const {
    if (slot >= 2) return slot == 3 || !coop_;
    return mode_ == Mode::Watch || (slot == 1 && solo());
}

// The CPU's keys. A character with its own AI (it reads AILevel) gets none: its CNS plays it.
uint16_t Game::think(int slot) {
    Fighter* self = slot < 2 ? &match_->fighter(slot) : match_->partner(slot - 2);
    if (!self || !self->opponent || self->character.hasAI) return 0;
    Fighter& me = *self;
    Fighter& foe = *me.opponent;
    int player = slot;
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
        case Screen::Story:
            if (storyPlayer_) storyPlayer_->step((pressed[0] | pressed[1]) & confirm);
            if (!storyPlayer_ || storyPlayer_->finished()) {
                auto then = std::move(afterStory_);
                afterStory_ = nullptr;
                storyPlayer_.reset();
                story_.reset();
                if (then) then();
            }
            break;
        case Screen::Fight: {
            uint16_t first = computer(0) ? think(0) : keys.first;
            uint16_t second = computer(1) ? think(1) : keys.second;
            match_->partnerKeys[0] = computer(2) ? think(2) : keys.second;
            match_->partnerKeys[1] = think(3);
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
    if (key == "survivalcoop") return;
    sound("title info.cursor.done.snd");
    if (key == "exit") {
        quit_ = true;
    } else if (key == "options") {
        go([this] {
            screen_ = Screen::Options;
            option_ = 0;
            keysPlayer_ = -1;
            experimental_ = false;
            ticks_ = 0;
        });
    } else {
        Mode mode = key == "arcade" || key == "teamarcade" || key == "teamcoop" ? Mode::Arcade
                    : key == "versus" || key == "teamversus"                ? Mode::Versus
                    : key == "survival" ? Mode::Survival
                    : key == "training" ? Mode::Training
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
    constexpr int count = 9;
    if (pressed & KeyUp) option_ = (option_ + count - 1) % count;
    if (pressed & KeyDown) option_ = (option_ + 1) % count;
    if (pressed & (KeyUp | KeyDown)) sound("option info.cursor.move.snd");
    int change = pressed & KeyRight ? 1 : pressed & KeyLeft ? -1 : 0;
    if (change && option_ < 5) {
        sound("option info.cursor.move.snd");
        if (option_ == 0) settings.difficulty = std::clamp(settings.difficulty + change, 1, 8);
        if (option_ == 1) settings.roundSeconds = std::clamp(settings.roundSeconds + change * 33, 0, 99);
        if (option_ == 2) settings.rounds = std::clamp(settings.rounds + change, 1, 5);
        if (option_ == 3) settings.volume = std::clamp(settings.volume + change * 10, 0, 100);
        if (option_ == 4) settings.musicVolume = std::clamp(settings.musicVolume + change * 10, 0, 100);
    }
    if (!(pressed & confirm)) return;
    if (option_ == 7) {
        sound("title info.cursor.done.snd");
        experimental_ = true;
        option_ = 0;
    } else if (option_ == 5 || option_ == 6) {
        sound("title info.cursor.done.snd");
        keysPlayer_ = option_ - 5;
        option_ = 0;
    } else if (option_ == count - 1) {
        back();
    }
}

// Rows: the HD mod, Lua states, the roster grid, Back.
void Game::stepExperimental(uint16_t pressed) {
#ifdef OM_LUA
    constexpr bool hasLua = true;
#else
    constexpr bool hasLua = false;
#endif
    constexpr int count = 5;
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
    }
    if (change && (option_ == 2 || option_ == 3)) {
        sound("option info.cursor.move.snd");
        if (option_ == 2) settings.selectColumns = std::clamp(settings.selectColumns + change, 0, maxSelectColumns);
        if (option_ == 3) settings.selectRows = std::clamp(settings.selectRows + change, 0, maxSelectRows);
    }
    if (option_ == count - 1 && (pressed & confirm)) back();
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
        option_ = 5 + keysPlayer_;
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

void Game::draw(Video& video, bool boxes) {
    bool fighting = screen_ == Screen::Fight;
    int wide = fighting ? canvasHeight() * stage_->screenWidth / 240 : canvasWidth();
    video.resize(wide, canvasHeight(), fighting && settings.hdMod ? detailFor(*match_, *stage_) : 1);
    switch (screen_) {
        case Screen::Title:
            drawTitle(video);
            break;
        case Screen::Story:
            drawStory(video);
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
            video.beginScene(match_->zoom, stage_->screenWidth);
            drawScene(video, *match_, *stage_, &fight_, ticks_, boxes);
            video.endScene();
            video.shift((video.width - canvasWidth()) / 2);  // the HUD stays centred
            rounds_->draw(video);
            video.shift(0);
            return;
    }
    if (pending_) video.fade((leaving_ + 1.0) / std::max(1, fadeTime("fadeout")));
    else if (ticks_ < fadeTime("fadein")) video.fade(1.0 - ticks_ / static_cast<double>(fadeTime("fadein")));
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
    if (experimental_) {
#ifdef OM_LUA
        std::string lua = settings.lua ? "On" : "Off";
#else
        std::string lua = "Not built";
#endif
        rows = {{"Activate HD Mod", settings.hdMod ? "On" : "Off"},
                {"Activate Lua", lua},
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
                {"Key Config P1", ""},
                {"Key Config P2", ""},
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
    write("title info.menu.item.font", title, 160, 32, 0);
    for (int i = 0; i < count; ++i) {
        std::string key = i == option_ ? "title info.menu.item.active.font" : "title info.menu.item.font";
        write(key, rows[i][0], 68, 59 + i * step, 1);
        write(key, rows[i][1], 252, 59 + i * step, -1);
    }
}

void Game::drawSelect(Video& video) {
    video.layers(system_.sprites, selectLayers_, 0, ticks_, 0, &system_.animations);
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
        if (const Sprite* background = sprite("select info.cell.bg.spr", 150, 0))
            inCell(*background, at);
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
                  static_cast<int>(system_.number("select info." + who + ".name.offset", 1, 162)),
                  {255, 255, 255, 255}, scale);
        }
        if (pick_[p] < first || pick_[p] >= first + page) continue;
        SDL_FPoint at = cell(pick_[p] - first);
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
        if (mark && !(blink && (ticks_ / 6) % 2)) inCell(*mark, at);
    }
    static const int itemOf[] = {0, 1, 7, 8, 5};  // the title menu item of each Mode
    int item = coop_ ? 4 : teamPlay_ ? (mode_ == Mode::Versus ? 3 : 2) : itemOf[static_cast<int>(mode_)];
    const Item& title = items[item];
    for (int p = 0; p < 2; ++p)
        if (sides[p]) drawTeam(video, p, scale);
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
        write("TEAM MODE", left + 45, 40, 0, {255, 255, 255, 255});
        for (int m = 0; m < 3; ++m) {
            std::string text = names[m];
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
        label(video, "vs screen.match.font", match,
              static_cast<int>(system_.number("vs screen.match.offset", 0, 159)),
              static_cast<int>(system_.number("vs screen.match.offset", 1, 12)), {255, 255, 255, 255}, 2 * scale);
    }
}

}
