// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <string>

#include "match.hpp"
#include "screenpack.hpp"
#include "video.hpp"

namespace om {

class Rounds {
public:
    Rounds(const Screenpack& fight, Match& match, int winsNeeded, bool intro, bool training);

    void step(uint16_t first, uint16_t second);
    void draw(Video& video);
    bool finished() const { return done_; }
    int champion() const { return champion_; }
    int round() const { return round_; }

private:
    void start();
    void say(const std::string& key);
    void element(Video& video, const std::string& prefix, double x, double y, int ticks);
    int value(const std::string& key, int fallback) const;
    void combo(Video& video, int side);
    void lifebar(Video& video, const std::string& section, const std::string& side, double life, double drain);
    void animation(Video& video, int number, double x, double y, int ticks, bool flip, double scaleX = 1,
                   double scaleY = 1);
    void message(Video& video, const std::string& prefix, int animTicks, const std::string& fallback, int fontSlot);
    const Font* font(int slot) const;

    const Screenpack& fight_;
    Match& match_;
    int winsNeeded_;
    bool intro_;
    bool training_;
    int round_ = 1;
    int wins_[2] = {0, 0};
    int tick_ = 0;
    int overTick_ = 0;
    int champion_ = -1;
    bool done_ = false;
    double drain_[2] = {1, 1};
    int calmTime_ = 0;
    int combo_[2] = {0, 0};
    int shown_[2] = {0, 0};
    int comboTime_[2] = {0, 0};
    int counted_[2] = {0, 0};
    int levels_[2] = {0, 0};
};

}
