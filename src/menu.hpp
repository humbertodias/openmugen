// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "character.hpp"
#include "input.hpp"
#include "round.hpp"
#include "screenpack.hpp"
#include "stage.hpp"
#include "video.hpp"

namespace om {

struct Settings {
    std::filesystem::path mugen;
    std::filesystem::path motif;
    std::filesystem::path engineData = "data";
    std::filesystem::path games = "data";
    int roundSeconds = 99;
    int rounds = 2;
    int difficulty = 4;
    int volume = 80;
};

enum class Mode { Arcade, Versus, Training, Watch };

class Game {
public:
    Game(Settings settings);

    void fightNow(const std::string& first, const std::string& second, const std::string& stage);
    void step(Keys keys);
    void draw(Video& video, bool boxes);
    std::vector<Sound> takeSounds();
    bool quitting() const { return quit_; }
    void back();
    void restart();
    Match* match() { return match_.get(); }
    // Draws a match this game does not own (openmugen --test) on the named stage, ticks frames in.
    void drawMatch(Video& video, Match& match, const std::string& stage, int ticks, bool boxes);
    const SoundFile* commonSounds() const { return fight_.common.waves.empty() ? nullptr : &fight_.common; }
    const char* screenName() const {
        const char* names[] = {"TITLE", "SELECT", "VERSUS", "FIGHT", "OPTIONS"};
        return names[static_cast<int>(screen_)];
    }
    int canvasWidth() const { return system_.width(); }
    int canvasHeight() const { return system_.height(); }
    Settings settings;

private:
    enum class Screen { Title, Select, Versus, Fight, Options };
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
    void beginFight(bool intro);
    void leaveFight();
    void stepTitle(uint16_t pressed);
    void stepSelect(uint16_t first, uint16_t second);
    void stepOptions(uint16_t pressed);
    void drawTitle(Video& video);
    void drawSelect(Video& video);
    void drawVersus(Video& video);
    void drawOptions(Video& video);
    void go(std::function<void()> next);
    void portrait(Video& video, const Sprite& face, double x, double y, const std::string& key, bool flip);
    std::string stageName(int index) const;
    void sound(const std::string& key);
    int fadeTime(const char* side) const;
    uint16_t think(int player);
    bool computer(int player) const;
    const Font* font(const std::string& key) const;
    void label(Video& video, const std::string& key, const std::string& text, int x, int y, SDL_Color color,
               int scale = 1);

    Screenpack system_;
    Screenpack fight_;
    std::vector<Layer> titleLayers_;
    std::vector<Layer> selectLayers_;
    std::vector<Entry> roster_;
    std::vector<std::filesystem::path> stages_;
    std::map<std::pair<int, int>, std::unique_ptr<Character>> characters_;
    std::map<std::filesystem::path, std::unique_ptr<Stage>> arenas_;
    std::unique_ptr<Match> match_;
    std::unique_ptr<Rounds> rounds_;
    std::vector<Sound> sounds_;
    const Stage* stage_ = nullptr;

    Screen screen_ = Screen::Title;
    Mode mode_ = Mode::Versus;
    int ticks_ = 0;
    int cursor_ = 0;
    int option_ = 0;
    int pick_[2] = {0, 0};
    bool chosen_[2] = {false, false};
    int stageIndex_ = 0;
    int opponent_ = 0;
    uint16_t previous_[2] = {0, 0};
    int thinkTime_[2] = {0, 0};
    uint16_t thought_[2] = {0, 0};
    std::string error_;
    bool quit_ = false;
    std::function<void()> pending_;
    int leaving_ = 0;
    int top_ = 0;
    bool stageDone_ = false;
};

}
