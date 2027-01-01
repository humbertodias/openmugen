// SPDX-License-Identifier: MIT

// The game flow: from screen to screen, into fights and storyboards and back, and the CPU players.

#include "game.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include <mugen/formats/text.hpp>
#include <mugen/game/random.hpp>
#include "i18n.hpp"
#include "render.hpp"

namespace om {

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
    loadScripts();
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
        case Screen::Editor:
        case Screen::Options: return menuMusic_[0];
        case Screen::Select: return menuMusic_[1];
        case Screen::Versus: return menuMusic_[2];
        case Screen::Fight:
#ifdef OM_LUA
            if (mods_.music()) return *mods_.music();  // a mod's music{}, for this fight
#endif
            return stage_ ? stage_->music : MusicCue{};
        case Screen::Story: {
            const Storyboard::Scene* scene = storyPlayer_ ? storyPlayer_->scene() : nullptr;
            return scene ? scene->music : MusicCue{};
        }
    }
    return {};
}

void Game::sound(const std::string& key) {
    if (system_.has(key))
        sounds_.push_back(
            {&system_.sounds, static_cast<int>(system_.number(key, 0)), static_cast<int>(system_.number(key, 1))});
}

std::vector<Sound> Game::takeSounds() {
#ifdef OM_LUA
    for (const Sound& s : mods_.takeSounds()) sounds_.push_back(s);  // the mods' sound{}, from any event
#endif
    std::vector<Sound> out;
    out.swap(sounds_);
    return out;
}

void Game::fightNow(const std::string& first, const std::string& second, const std::string& stage) {
    const std::string names[2] = {first, second};
    for (int i = 0; i < 2; ++i) {
        std::filesystem::path given(names[i]);
        if (std::filesystem::exists(given)) {
            auto listed = std::find_if(roster_.begin(), roster_.end(), [&](const Entry& e) {
                std::error_code error;
                return std::filesystem::equivalent(e.def, given, error);
            });
            if (listed != roster_.end()) {
                pick_[i] = static_cast<int>(listed - roster_.begin());
                continue;
            }
            roster_.push_back({given.stem().string(), given, ""});
            pick_[i] = static_cast<int>(roster_.size()) - 1;
            continue;
        }
        // The first with that name, as --check: one given by its path above is added at the end with its file's name,
        // and must not stand in for the roster's own.
        auto named = std::find_if(roster_.begin(), roster_.end(), [&](const Entry& e) { return e.name == names[i]; });
        if (named != roster_.end()) pick_[i] = static_cast<int>(named - roster_.begin());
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
        if (!nextTurn) arena_ = stageIndex_ > 0 ? stageIndex_ - 1 : randomBelow(static_cast<int>(stages_.size()));
        stage_ = &arena(stages_[arena_]);
    }
    rounds_.reset();
    particles_.clear();
#ifdef OM_LUA
    mods_.clear();
    if (settings.lua) {
        const std::filesystem::path folder = settings.engineData / "mods";
        const std::vector<ModInfo> found = findMods(folder);
        std::set<std::string> skip = settings.disabledMods;
        for (const ModInfo& mod : found)
            if (!missingNeeds(mod, found, settings.disabledMods, gpuActive()).empty()) skip.insert(mod.folder);
        mods_.load(folder, skip);
    }
#endif
    match_ = std::make_unique<Match>(*cast[0][0], *cast[1][0], stage_->bounds);
    for (int side = 0; side < 2; ++side)
        match_->fighter(side).events.turns[side] = teams_[side].mode == TeamMode::Turns;
    for (int side = 0; side < 2; ++side)
        if (cast[side].size() > 1) match_->addPartner(*cast[side][1], side);
    if (!fight_.common.waves.empty()) match_->useCommonSounds(&fight_.common);
    match_->useCommonAnimations(&fight_.fxAnimations);
    match_->timeLimit = mode_ == Mode::Training ? 0 : settings.roundSeconds * 60;
    if (!settings.inspect.empty()) {
        if (!inspectLog_) inspectLog_ = std::make_shared<std::ofstream>(settings.inspect, std::ios::binary);
        *inspectLog_ << "fight: " << cast[0][0]->name << " vs " << cast[1][0]->name << '\n';
        // Each tick of the match, each player: its side (1 or 2), its name, then what it did.
        auto ticks = std::make_shared<std::map<const Fighter*, int>>();
        match_->inspector = [log = inspectLog_, ticks](const Fighter& f, const Inspection& inspection) {
            *log << "tick " << (*ticks)[&f]++ << " P" << f.side + 1 << ' ' << f.character.name << ": "
                 << formatInspection(inspection);
            log->flush();
        };
    }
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
    loadScripts();
    screen_ = Screen::Fight;
    ticks_ = 0;
    modTick_ = 0;
    roundOver_ = false;
#ifdef OM_LUA
    mods_.setFight(match_.get(), rounds_->round());
    mods_.setFightSounds(&fight_.sounds);
    for (const Burst& burst : mods_.matchStart()) particles_.spawn(burst);
    playCinematic();
#endif
}

void Game::stepMods() {
    particles_.tick();
#ifdef OM_LUA
    mods_.setFight(match_.get(), rounds_->round());
    for (const Hit& hit : match_->hits)
        for (const Burst& burst : mods_.hit(hit)) particles_.spawn(burst);
    for (const Burst& burst : mods_.tick(modTick_)) particles_.spawn(burst);
    // Once, when the round's winner is known; the next round starts with none.
    const bool over = match_->winner >= 0;
    if (over && !roundOver_)
        for (const Burst& burst : mods_.roundEnd(match_->winner == 2 ? 0 : match_->winner + 1)) particles_.spawn(burst);
    roundOver_ = over;
    playCinematic();
#endif
    ++modTick_;
    match_->hits.clear();
}

void Game::playCinematic() {
#ifdef OM_LUA
    const std::filesystem::path def = mods_.takeCinematic();
    if (def.empty()) return;
    const int ticks = ticks_;  // the fight's own, as its fade in reads them
    playStory(def, [this, ticks] {
        screen_ = Screen::Fight;
        ticks_ = ticks;
        if (rounds_ && rounds_->finished()) leaveFight();
    });
#endif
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
    video.resize(canvasHeight() * where->screenWidth / 240, canvasHeight(),
                 settings.hdMod ? detailFor(match, *where) : 1);
    video.beginScene(match.zoom, where->screenWidth);
    drawScene(video, match, *where, &fight_, ticks, boxes);
    video.endScene();
}

void Game::leaveFight() {
#ifdef OM_LUA
    mods_.setFight(nullptr, 0);  // the match is going: fight() gives nil until the next one
#endif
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
    for (int k = 0; k < cpu.size; ++k) cpu.members.push_back(order_[(rosterAt_ + k) % static_cast<int>(order_.size())]);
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
    if (screen_ == Screen::Editor) {
        sound("title info.cancel.snd");
        closeEditor();
        return;
    }
    if (screen_ == Screen::Options && keysPlayer_ >= 0) {
        sound("title info.cancel.snd");
        if (binding_) {
            binding_ = false;
        } else {
            option_ = 6 + keysPlayer_;
            keysPlayer_ = -1;
        }
        return;
    }
    if (screen_ == Screen::Options && modsPage_) {
        sound("title info.cancel.snd");
        modsPage_ = false;
        option_ = 8;
        return;
    }
    if (screen_ == Screen::Options && experimental_) {
        sound("title info.cancel.snd");
        experimental_ = false;
        option_ = 9;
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
    setLanguage(settings.language);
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
        case Screen::Title: stepTitle(pressed[0] | pressed[1]); break;
        case Screen::Options: stepOptions(pressed[0] | pressed[1]); break;
        case Screen::Editor: stepEditor(pressed[0] | pressed[1]); break;
        case Screen::Select: stepSelect(pressed[0], pressed[1]); break;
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
            stepMods();
            sounds_.insert(sounds_.end(), match_->events.sounds.begin(), match_->events.sounds.end());
            match_->events.sounds.clear();
            // A mod's cinematic started: the fight ends, if it does, once it is over.
            if (screen_ == Screen::Fight && rounds_->finished()) leaveFight();
            break;
        }
    }
}

void Game::draw(Video& video, bool boxes) {
    video.useGpu(settings.gpu);
    bool fighting = screen_ == Screen::Fight;
    int wide = fighting ? canvasHeight() * stage_->screenWidth / 240 : canvasWidth();
    video.resize(wide, canvasHeight(), fighting && settings.hdMod ? detailFor(*match_, *stage_) : 1);
    runScripts(video);
    switch (screen_) {
        case Screen::Title: drawTitle(video); break;
        case Screen::Story: drawStory(video); break;
        case Screen::Options: drawOptions(video); break;
        case Screen::Editor: drawEditor(video); break;
        case Screen::Select: drawSelect(video); break;
        case Screen::Versus: drawVersus(video); break;
        case Screen::Fight: {
            const std::vector<Layer> background = dressed(stage_->layers);
            video.beginScene(match_->zoom, stage_->screenWidth);
            drawScene(video, *match_, *stage_, &fight_, ticks_, boxes, &particles_, &background);
            video.endScene();
            video.shift((video.width - canvasWidth()) / 2);  // the HUD stays centred
            rounds_->draw(video);
            overlay(video, fight_);
#ifdef OM_LUA
            // The mods' on_draw, over everything: its bursts start now, in the fight's coordinates.
            overlay(video, fight_, mods_.draw());
            for (const Burst& burst : mods_.bursts()) particles_.spawn(burst);
#endif
            video.shift(0);
            return;
        }
    }
    overlay(video, system_);
    if (pending_) video.fade((leaving_ + 1.0) / std::max(1, fadeTime("fadeout")));
    else if (ticks_ < fadeTime("fadein")) video.fade(1.0 - ticks_ / static_cast<double>(fadeTime("fadein")));
}

}
