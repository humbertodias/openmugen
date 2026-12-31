// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "character.hpp"
#include "fighter_test.hpp"
#include "game.hpp"
#include "video.hpp"

namespace om {

// openmugen --test: runs the cases of a tests/fighters/*.test file on screen, with the same code
// and results as om_fighter_tests, and prints the same report.
class TestPlayer {
public:
    TestPlayer(const std::filesystem::path& file, const Settings& settings, const std::string& stage, bool fast);

    // One game tick: advances the current case, or the pause that shows its result.
    void step();
    void draw(Video& video, Game& game, bool boxes);
    void restartCase();

    Match& match() { return *match_; }
    std::vector<Sound> takeSounds();
    bool finished() const { return index_ >= file_.cases.size(); }
    int failed() const { return failed_; }

private:
    void startCase();
    void endCase();

    TestFile file_;
    std::string stage_;
    bool fast_;
    Character first_;
    Character second_;
    std::unique_ptr<Match> match_;
    std::unique_ptr<CaseRun> run_;
    size_t index_ = 0;
    int passed_ = 0;
    int failed_ = 0;
    int showing_ = 0;  // ticks left showing the result of the case that just ended
    int ticks_ = 0;
    std::vector<std::string> lastFailures_;
    std::vector<Sound> sounds_;
};

}
