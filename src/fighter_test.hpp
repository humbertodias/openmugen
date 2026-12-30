// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

// Scripted move tests (tests/fighters/*.test, format in docs/testing.md), shared by the headless
// runner (om_fighter_tests, used by ctest) and the game's visual mode (openmugen --test), so both
// always give the same results.

#include <filesystem>
#include <string>
#include <vector>

#include "match.hpp"
#include "text.hpp"

namespace om {

struct TestCase {
    std::string name;
    Section section;
};

struct TestFile {
    std::filesystem::path path;
    std::string p1;
    std::string p2;
    std::vector<TestCase> cases;
};

TestFile loadTestFile(const std::filesystem::path& path);

// data/<name>/<name>.def, or the name itself when it is a path to a .def.
std::filesystem::path testCharacter(const std::filesystem::path& data, const std::string& name);

struct Measured {
    std::vector<int> states;  // player 1's states from 100 up, in the order first reached
    int damage = 0;
    double dx = 0;
    double top = 0;
    int len = 0;
    int end = 0;
    std::vector<int> p2States;  // the same for player 2
    double p2Top = 0;
    int p2End = 0;
};

// One case, one tick per step() call: the match is reset, both fighters stand for settleTicks, then
// the inputs are fed. The match must be built with the default Bounds, as the headless runner does.
class CaseRun {
public:
    static constexpr int settleTicks = 20;

    CaseRun(Match& match, const TestCase& testCase);

    bool step();  // advances one tick; false once the case is over
    bool done() const { return tick_ >= settleTicks + ticks_; }
    int tick() const { return tick_; }
    int length() const { return settleTicks + ticks_; }

    const Measured& measured() const { return measured_; }
    std::vector<std::string> failures() const;
    std::vector<std::string> recorded() const;  // the expect lines --record writes

private:
    struct Entry {
        bool up = false, down = false, forward = false, back = false;
        uint16_t buttons = 0;
    };
    static std::vector<Entry> parseInput(const std::string& text);
    static uint16_t keysFor(const Entry& e, int facing);

    Match& match_;
    const TestCase& case_;
    std::vector<Entry> first_;
    std::vector<Entry> second_;
    int ticks_;
    bool trace_;
    int tick_ = 0;
    int lifeBefore_ = 0;
    int facing_ = 1;
    double startX_ = 0;
    int previous_ = 0;
    Measured measured_;
};

// Writes <file>.recorded: the file with every case's expect lines replaced by its recording
// (expect.nostate lines stay, since they cannot be measured).
void writeRecording(const std::filesystem::path& file, const std::vector<std::vector<std::string>>& cases);

}
