// SPDX-License-Identifier: MIT

#pragma once

#include <array>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iosfwd>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#ifdef OM_LUA
#include <mugen/game/mods.hpp>
#endif
#include <mugen/game/character.hpp>
#include <mugen/game/mod_info.hpp>
#include <mugen/game/particles.hpp>
#include <mugen/game/scene_script.hpp>
#include <mugen/game/stage.hpp>
#include <mugen/screens/screenpack.hpp>
#include <mugen/screens/storyboard.hpp>
#include "char_sheet.hpp"
#include "grid.hpp"
#include "input.hpp"
#include "round.hpp"
#include "settings.hpp"
#include "video.hpp"

namespace om {

// Any button that confirms a choice in a menu.
inline constexpr uint16_t confirm = KeyA | KeyB | KeyC | KeyX | KeyY | KeyZ | KeyStart;

enum class Mode { Arcade, Versus, Training, Watch, Survival };

enum class TeamMode { Single, Simul, Turns };

// One side's team: Single is one character, Simul two fighting together, Turns two to four one after another.
struct Team {
    TeamMode mode = TeamMode::Single;
    int size = 1;
    bool decided = true;       // the team menu of the select screen is done
    std::vector<int> members;  // roster indices, in order
    int turn = 0;              // Turns: the member fighting now; past the last one, the team is out
    int life[2] = {0, 0};      // life carried into the next turn by the leader and partner; 0: full
};

// The whole game: the screens and the way between them (game.cpp), the roster (roster.cpp) and the menus
// (menu.cpp).
class Game {
public:
    Game(Settings settings);

    void fightNow(const std::string& first, const std::string& second, const std::string& stage);
    // Loads each named character (a roster name, a .def path, or "all" for the whole roster) and writes a
    // line for each: ok, its problems, or why it didn't load. Returns how many weren't ok.
    int check(const std::vector<std::string>& names, std::ostream& out);
    void step(Keys keys);
    void draw(Video& video, bool boxes);
    std::vector<Sound> takeSounds();
    // The music this screen wants now: system.def's title, select and VS music, the stage's, or the storyboard's.
    MusicCue music() const;
    bool quitting() const { return quit_; }
    void back();
    // The key configuration screen waits for a key; bindKey gives it, by SDL scancode name.
    bool bindingKey() const { return binding_; }
    void bindKey(const std::string& name);
    void restart();
    bool typing() const { return typing_; }
    void typeText(const std::string& text);
    void eraseText();
    void endTyping(bool keep);
    Match* match() { return match_.get(); }
    // Draws a match this game does not own (openmugen --test) on the named stage, ticks frames in.
    void drawMatch(Video& video, Match& match, const std::string& stage, int ticks, bool boxes);
    const SoundFile* commonSounds() const { return fight_.common.waves.empty() ? nullptr : &fight_.common; }
    const char* screenName() const {
        const char* names[] = {"TITLE", "SELECT", "VERSUS", "FIGHT", "OPTIONS", "STORY", "EDITOR"};
        return names[static_cast<int>(screen_)];
    }
    int canvasWidth() const { return system_.width(); }
    int canvasHeight() const { return system_.height(); }
    Settings settings;

private:
    enum class Screen { Title, Select, Versus, Fight, Options, Story, Editor };
    struct Entry {
        std::string name;
        std::filesystem::path def;
        std::string stage;
    };

    void scan();
    const Character* character(int index, int palette);
    const Stage& arena(const std::filesystem::path& def);
    void openSelect();
    void beginVersus();
    void beginFight(bool intro, bool nextTurn = false);
    void leaveFight();
    void stepTitle(uint16_t pressed);
    void stepSelect(uint16_t first, uint16_t second);
    void stepOptions(uint16_t pressed);
    void stepKeys(uint16_t pressed);
    void stepExperimental(uint16_t pressed);
    void stepModsPage(uint16_t pressed);
    void drawModsPage(Video& video);
    bool gpuActive() const;
    void openEditor();
    void closeEditor();
    void stepEditor(uint16_t pressed);
    void drawEditor(Video& video);
    std::string itemName(const std::string& key, const std::string& fallback) const;
    void drawTitle(Video& video);
    void drawSelect(Video& video);
    void drawVersus(Video& video);
    void drawOptions(Video& video);
    void drawMenuBox(Video& video, const std::string& title, const std::vector<std::array<std::string, 2>>& rows);
    void go(std::function<void()> next);
    void portrait(Video& video, const Sprite& face, double x, double y, const std::string& key, bool flip,
                  double shrink = 1);
    std::string stageName(int index) const;
    // Pixels per screen unit a fight needs to show its HD art.
    static int detailFor(Match& match, const Stage& stage);
    SelectGrid selectGrid(int screenWidth) const;
    void sound(const std::string& key);
    int fadeTime(const char* side) const;
    uint16_t think(int slot);  // slot 0 and 1: the leaders; 2 and 3: the partners
    bool computer(int slot) const;
    const Font* font(const std::string& key) const;
    void label(Video& video, const std::string& key, const std::string& text, int x, int y, SDL_Color color,
               int scale = 1);

    Screenpack system_;
    std::array<MusicCue, 3> menuMusic_;  // [Music] title.bgm, select.bgm, vs.bgm
    Screenpack fight_;
    std::vector<Layer> titleLayers_;
    std::vector<Layer> selectLayers_;
    std::vector<Entry> roster_;
    std::vector<std::filesystem::path> stages_;
    std::map<std::pair<int, int>, std::unique_ptr<Character>> characters_;
    std::map<std::filesystem::path, std::unique_ptr<Stage>> arenas_;
    std::unique_ptr<Match> match_;
    std::shared_ptr<std::ofstream> inspectLog_;  // settings.inspect, opened with the first fight
    std::unique_ptr<Rounds> rounds_;
    void stepMods();
    // A mod's cinematic{}, if one asked: played with the fight paused, then the fight goes on where it was.
    void playCinematic();
    void loadScripts();
    void runScripts(Video& video);
    std::vector<Layer> dressed(const std::vector<Layer>& layers) const;
    // What scripts drew (scene_ by default), in the screen's coordinates.
    void overlay(Video& video, const Screenpack& pack) { overlay(video, pack, scene_); }
    void overlay(Video& video, const Screenpack& pack, const SceneOutput& scene);
    SceneOutput scene_;
    Particles particles_;
    int modTick_ = 0;         // the fight's ticks, for the mods' on_tick
    bool roundOver_ = false;  // on_round_end was called for this round
#ifdef OM_LUA
    Mods mods_;
    std::unique_ptr<SceneScript> menuScript_;
    std::unique_ptr<SceneScript> hudScript_;
    std::unique_ptr<SceneScript> stageScript_;
#endif
    std::vector<Sound> sounds_;
    const Stage* stage_ = nullptr;

    Screen screen_ = Screen::Title;
    Mode mode_ = Mode::Versus;
    int ticks_ = 0;
    int cursor_ = 0;
    int option_ = 0;
    bool experimental_ = false;  // Options shows its Experimental page
    bool modsPage_ = false;
    std::optional<CharSheet> sheet_;
    std::string editorNote_;
    std::string typedBefore_;
    int editorPick_ = 0;
    bool typing_ = false;
    bool skipPress_ = false;
    std::vector<ModInfo> modList_;
    int keysPlayer_ = -1;  // the player whose keys Options shows, or -1 for the options themselves
    bool binding_ = false;
    bool justBound_ = false;
    int pick_[2] = {0, 0};
    bool chosen_[2] = {false, false};
    int stageIndex_ = 0;
    int opponent_ = 0;              // matches won in a row in Arcade and Survival
    std::vector<int> order_;        // the opponents of Arcade (the roster) and Survival (shuffled)
    int survivorLife_ = 0;          // player 1's life carried from one Survival match to the next
    bool solo() const { return mode_ == Mode::Arcade || mode_ == Mode::Survival; }
    void nextOpponent();
    uint16_t previous_[2] = {0, 0};
    int thinkTime_[4] = {0, 0, 0, 0};
    uint16_t thought_[4] = {0, 0, 0, 0};
    Team teams_[2];
    bool teamPlay_ = false;  // Team Arcade, Team VS or Team Co-op
    bool coop_ = false;      // Team Co-op: both people on the left team, in Simul
    int rosterAt_ = 0;       // Arcade and Survival: the next opponent's place in order_
    int arena_ = 0;          // the stage of the current fight, kept between turns
    bool turnsMatch() const { return teams_[0].mode == TeamMode::Turns || teams_[1].mode == TeamMode::Turns; }
    void stepTeamMenu(int side, uint16_t pressed);
    // Plays a storyboard, then goes on with then; without a readable one, goes on at once.
    void playStory(const std::filesystem::path& def, std::function<void()> then);
    void drawStory(Video& video);
    std::unique_ptr<Storyboard> story_;
    std::unique_ptr<StoryPlayer> storyPlayer_;
    std::function<void()> afterStory_;
    void drawTeam(Video& video, int side, int scale);
    std::string error_;
    bool quit_ = false;
    std::function<void()> pending_;
    int leaving_ = 0;
    int top_ = 0;
    bool stageDone_ = false;
};

}
