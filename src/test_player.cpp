// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "test_player.hpp"

#include <algorithm>
#include <cctype>
#include <cstdio>

namespace om {

namespace {

constexpr int resultTicks = 45;  // how long a case's result stays on screen (not in --fast)
constexpr SDL_Color white{255, 255, 255, 255};
constexpr SDL_Color green{80, 230, 100, 255};
constexpr SDL_Color red{255, 80, 80, 255};

std::string upper(std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
}

}

TestPlayer::TestPlayer(const std::filesystem::path& file, const Settings& settings, const std::string& stage,
                       bool fast)
    : file_(loadTestFile(file)), stage_(stage), fast_(fast) {
    first_.load(testCharacter(settings.engineData, file_.p1), {settings.engineData}, 1);
    second_.load(testCharacter(settings.engineData, file_.p2), {settings.engineData}, 2);
    match_ = std::make_unique<Match>(first_, second_);  // default bounds, as om_fighter_tests uses
    std::printf("TEST: %s\n", file.string().c_str());
    if (!finished()) startCase();
}

void TestPlayer::startCase() {
    const TestCase& c = file_.cases[index_];
    if (c.section.get("trace") == "1") std::printf("trace %s\n", c.name.c_str());
    run_ = std::make_unique<CaseRun>(*match_, c);
}

void TestPlayer::restartCase() {
    if (finished()) return;
    showing_ = 0;
    startCase();
}

void TestPlayer::endCase() {
    lastFailures_ = run_->failures();
    if (lastFailures_.empty()) ++passed_;
    else ++failed_;
    for (const std::string& f : lastFailures_)
        std::printf("FAIL %s: %s\n", file_.cases[index_].name.c_str(), f.c_str());
    showing_ = fast_ ? 1 : resultTicks;
}

void TestPlayer::step() {
    ++ticks_;
    if (finished()) return;
    if (showing_ > 0) {
        if (--showing_ == 0) {
            if (++index_ < file_.cases.size()) startCase();
            else std::printf("TESTS %d passed, %d failed\n", passed_, failed_);
        }
        return;
    }
    run_->step();
    sounds_.insert(sounds_.end(), match_->events.sounds.begin(), match_->events.sounds.end());
    if (run_->done()) endCase();
}

std::vector<Sound> TestPlayer::takeSounds() {
    std::vector<Sound> out;
    out.swap(sounds_);
    if (fast_) out.clear();  // hundreds of sounds a second are only noise
    return out;
}

void TestPlayer::draw(Video& video, Game& game, bool boxes) {
    game.drawMatch(video, *match_, stage_, ticks_, boxes);
    int scale = std::max(1, video.height / 240);
    int line = 10 * scale;
    int x = 6 * scale;
    int y = 6 * scale;
    auto write = [&](const std::string& text, SDL_Color color) {
        video.text(nullptr, upper(text), x, y, 1, 0, color, scale);
        y += line;
    };
    int total = static_cast<int>(file_.cases.size());
    if (finished()) {
        write(file_.path.filename().string(), white);
        write(std::to_string(passed_) + " PASSED, " + std::to_string(failed_) + " FAILED", failed_ ? red : green);
        write("ESC TO QUIT", white);
        return;
    }
    const TestCase& c = file_.cases[index_];
    write(file_.path.filename().string() + "  " + std::to_string(index_ + 1) + "/" + std::to_string(total), white);
    write(c.name, white);
    if (showing_ > 0) {
        if (lastFailures_.empty()) write("PASS", green);
        for (const std::string& f : lastFailures_) write("FAIL " + f, red);
    } else {
        int tick = run_->tick() - CaseRun::settleTicks;
        write(tick < 0 ? "GET READY" : "TICK " + std::to_string(tick + 1), white);
    }
}

}
