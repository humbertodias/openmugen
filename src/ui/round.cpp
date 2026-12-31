// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "round.hpp"

#include <algorithm>
#include <cmath>

namespace om {

Rounds::Rounds(const Screenpack& fight, Match& match, int winsNeeded, bool intro, bool training)
    : fight_(fight), match_(match), winsNeeded_(winsNeeded), intro_(intro), training_(training) {
    match_.noKnockout = training;
    start();
}

void Rounds::start() {
    int power[2] = {match_.fighter(0).power, match_.fighter(1).power};
    match_.reset();
    if (round_ > 1)
        for (int i = 0; i < 2; ++i) match_.fighter(i).power = power[i];
    tick_ = intro_ ? 0 : 10000;
    for (int i = 0; i < 2; ++i) {
        combo_[i] = shown_[i] = comboTime_[i] = counted_[i] = 0;
        levels_[i] = match_.fighter(i).power / 1000;
    }
    overTick_ = 0;
    drain_[0] = drain_[1] = 1;
}

void Rounds::say(const std::string& key) {
    if (!fight_.has(key)) return;
    match_.events.sounds.push_back(
        {&fight_.sounds, static_cast<int>(fight_.number(key, 0)), static_cast<int>(fight_.number(key, 1))});
}

int Rounds::value(const std::string& key, int fallback) const {
    return static_cast<int>(fight_.number(key, 0, fallback));
}

void Rounds::step(uint16_t first, uint16_t second) {
    int announce = value("round.start.waittime", 30);
    int fight = announce + value("round.round.default.displaytime", 60);
    bool locked = tick_ < fight + value("round.ctrl.time", 30);
    bool wasOver = match_.winner >= 0;
    int slowTime = value("round.slow.time", 60);
    bool slow = wasOver && overTick_ < slowTime && overTick_ % 3 != 0;
    if (!slow) match_.step(locked ? 0 : first, locked ? 0 : second);
    else match_.events.sounds.clear();
    if (tick_ == announce) say("round.round" + std::to_string(std::min(round_, 9)) + ".snd");
    if (tick_ == fight) say("round.fight.snd");
    if (locked) match_.timer = match_.timeLimit;
    ++tick_;

    if (training_) {
        calmTime_ = match_.fighter(1).moveType == 'H' ? 0 : calmTime_ + 1;
        if (calmTime_ > 45)
            for (int i = 0; i < 2; ++i)
                match_.fighter(i).life = static_cast<int>(match_.fighter(i).character.constant("data.life", 1000));
    }

    for (int i = 0; i < 2; ++i) {
        const Fighter& f = match_.fighter(i);
        double life = f.life / f.character.constant("data.life", 1000);
        if (f.moveType != 'H') drain_[i] = std::max(life, drain_[i] - 0.008);
        drain_[i] = std::max(drain_[i], life);
        int level = f.power / 1000;
        if (level > levels_[i]) say("powerbar.level" + std::to_string(level) + ".snd");
        levels_[i] = level;

        int hits = match_.landed[i] - counted_[i];
        counted_[i] = match_.landed[i];
        if (hits > 0) {
            combo_[i] += hits;
            if (combo_[i] >= 2) {
                shown_[i] = combo_[i];
                comboTime_[i] = value("combo.team" + std::to_string(i + 1) + ".displaytime", 90);
            }
        }
        if (match_.fighter(1 - i).moveType != 'H') combo_[i] = 0;
        if (comboTime_[i] > 0) --comboTime_[i];
    }

    if (match_.winner < 0) return;
    if (!wasOver) {
        bool both = match_.teamDown(0) && match_.teamDown(1);
        say(both ? "round.dko.snd" : match_.timeLimit > 0 && match_.timer == 0 ? "round.to.snd" : "round.ko.snd");
        for (int i = 0; i < 2; ++i)
            if (match_.winner == i || match_.winner == 2) ++wins_[i];
    }
    ++overTick_;
    if (overTick_ == slowTime + value("round.over.waittime", 45) && match_.winner < 2) {
        Fighter& champion = match_.fighter(match_.winner);
        if (champion.stateType != 'A' && champion.character.states.count(180)) champion.changeState(180, 0);
    }
    if (overTick_ < slowTime + value("round.over.time", 210)) return;
    if (training_) {
        start();
    } else if (wins_[0] >= winsNeeded_ || wins_[1] >= winsNeeded_) {
        champion_ = wins_[0] == wins_[1] ? 2 : wins_[0] > wins_[1] ? 0 : 1;
        done_ = true;
    } else {
        ++round_;
        start();
    }
}

void Rounds::combo(Video& video, int side) {
    if (comboTime_[side] <= 0) return;
    std::string team = "combo.team" + std::to_string(side + 1);
    if (!fight_.has(team + ".pos")) return;
    double target = fight_.number(team + ".pos", 0);
    double from = fight_.number(team + ".start.x", 0, target);
    int age = value(team + ".displaytime", 90) - comboTime_[side];
    double x = from + (target - from) * std::min(1.0, age / 8.0);
    double y = fight_.number(team + ".pos", 1);
    std::string count = std::to_string(shown_[side]);
    std::string word = fight_.text(team + ".text.text", "Combo");
    const Font* digits = font(value(team + ".counter.font", -1));
    const Font* letters = font(static_cast<int>(fight_.number(team + ".text.font", 0, -1)));
    int gap = static_cast<int>(fight_.number(team + ".text.offset", 0, 2));
    int countWidth = digits ? digits->measure(count) : static_cast<int>(count.size()) * 8;
    int wordWidth = letters ? letters->measure(word) : static_cast<int>(word.size()) * 8;
    double left = side == 0 ? x : x - countWidth - gap - wordWidth;
    video.text(digits, count, static_cast<int>(left), static_cast<int>(y), 1,
               static_cast<int>(fight_.number(team + ".counter.font", 1, 0)), {255, 255, 255, 255}, 2,
               tintOf(fight_, team + ".counter.font"));
    video.text(letters, word, static_cast<int>(left) + countWidth + gap, static_cast<int>(y), 1,
               static_cast<int>(fight_.number(team + ".text.font", 1, 0)), {255, 255, 255, 255}, 2,
               tintOf(fight_, team + ".text.font"));
}

const Font* Rounds::font(int slot) const {
    auto it = fight_.fonts.find(slot);
    return it == fight_.fonts.end() ? nullptr : &it->second;
}

void Rounds::animation(Video& video, int number, double x, double y, int ticks, bool flip, double scaleX,
                       double scaleY) {
    auto it = fight_.animations.find(number);
    if (it == fight_.animations.end()) return;
    if (it->second.frames.back().time >= 0 && ticks >= it->second.totalTime()) return;
    Frame frame = it->second.sample(ticks);
    if (frame.group < 0) return;
    const Sprite* s = fight_.sprites.find(frame.group, frame.number);
    if (!s) return;
    Blend blend = frame.additive ? Blend::Add : frame.subtractive ? Blend::Subtract : Blend::Normal;
    Look look;
    look.flipH = flip != frame.flipH;
    look.flipV = frame.flipV;
    look.blend = blend;
    look.alpha = frame.alpha;
    look.scaleX = frame.scaleX * scaleX;
    look.scaleY = frame.scaleY * scaleY;
    look.angle = frame.angle;
    video.draw(*s, x + frame.x * (flip ? -1 : 1), y + frame.y, look);
}

void Rounds::element(Video& video, const std::string& prefix, double x, double y, int ticks) {
    x += fight_.number(prefix + ".offset", 0);
    y += fight_.number(prefix + ".offset", 1);
    bool flip = fight_.number(prefix + ".facing", 0, 1) < 0;
    if (fight_.has(prefix + ".anim")) {
        animation(video, static_cast<int>(fight_.number(prefix + ".anim")), x, y, ticks, flip,
                  fight_.number(prefix + ".scale", 0, 1), fight_.number(prefix + ".scale", 1, 1));
    } else if (fight_.has(prefix + ".spr")) {
        const Sprite* s = fight_.sprites.find(static_cast<int>(fight_.number(prefix + ".spr", 0)),
                                              static_cast<int>(fight_.number(prefix + ".spr", 1)));
        Look look;
        look.flipH = flip;
        look.scaleX = fight_.number(prefix + ".scale", 0, 1);
        look.scaleY = fight_.number(prefix + ".scale", 1, 1);
        if (s) video.draw(*s, x, y, look);
    }
}

void Rounds::message(Video& video, const std::string& prefix, int animTicks, const std::string& fallback,
                     int fontSlot) {
    double x = fight_.number(prefix + ".offset", 0, 160);
    double y = fight_.number(prefix + ".offset", 1, 100);
    if (fight_.has(prefix + ".anim")) {
        animation(video, static_cast<int>(fight_.number(prefix + ".anim")), x, y, animTicks, false);
        return;
    }
    std::string text = fight_.text(prefix + ".text", fallback);
    size_t mark = text.find("%i");
    if (mark != std::string::npos) text.replace(mark, 2, std::to_string(round_));
    int slot = static_cast<int>(fight_.number(prefix + ".font", 0, fontSlot));
    video.text(font(slot), text, static_cast<int>(x), static_cast<int>(y),
               static_cast<int>(fight_.number(prefix + ".font", 2, 0)),
               static_cast<int>(fight_.number(prefix + ".font", 1, 0)), {255, 220, 60, 255}, 4,
               tintOf(fight_, prefix + ".font"));
}

// A lifebar from fight.def: section is "lifebar" or "simul lifebar", side "p1" to "p4".
void Rounds::lifebar(Video& video, const std::string& section, const std::string& side, double life, double drain) {
    double x = fight_.number(section + "." + side + ".pos", 0);
    double y = fight_.number(section + "." + side + ".pos", 1);
    element(video, section + "." + side + ".bg0", x, y, tick_);
    element(video, section + "." + side + ".bg1", x, y, tick_);
    for (auto [name, amount] : {std::pair<const char*, double>{"mid", drain}, {"front", life}}) {
        if (amount <= 0) continue;
        double from = fight_.number(section + "." + side + ".range.x", 0);
        double to = fight_.number(section + "." + side + ".range.x", 1);
        double length = (to - from) * std::min(1.0, amount);
        SDL_Rect area{static_cast<int>(x + std::min(from, from + length)), 0, static_cast<int>(std::fabs(length)) + 1,
                      video.height};
        video.clip(&area);
        element(video, section + "." + side + "." + name, x, y, tick_);
        video.clip(nullptr);
    }
}

void Rounds::draw(Video& video) {
    // Partners (Simul) use fight.def's [Simul Lifebar] when it has one, otherwise a thin bar under the powerbar.
    bool simul = match_.partner(0) || match_.partner(1);
    bool simulBars = simul && fight_.has("simul lifebar.p1.pos");
    for (int i = 0; i < 2; ++i) {
        const Fighter& f = match_.fighter(i);
        std::string side = i == 0 ? "p1" : "p2";
        double life = f.life / f.character.constant("data.life", 1000);
        lifebar(video, simulBars ? "simul lifebar" : "lifebar", side, life, drain_[i]);

        double x, y;
        auto part = [&](const std::string& section, const std::string& name, double amount) {
            std::string prefix = section + "." + side + "." + name;
            double px = fight_.number(section + "." + side + ".pos", 0);
            double py = fight_.number(section + "." + side + ".pos", 1);
            double from = fight_.number(section + "." + side + ".range.x", 0);
            double to = fight_.number(section + "." + side + ".range.x", 1);
            double length = (to - from) * std::max(0.0, std::min(1.0, amount));
            if (amount <= 0) return;
            SDL_Rect area{static_cast<int>(px + std::min(from, from + length)), 0,
                          static_cast<int>(std::fabs(length)) + 1, video.height};
            video.clip(&area);
            element(video, prefix, px, py, tick_);
            video.clip(nullptr);
        };
        x = fight_.number("powerbar." + side + ".pos", 0);
        y = fight_.number("powerbar." + side + ".pos", 1);
        element(video, "powerbar." + side + ".bg0", x, y, tick_);
        element(video, "powerbar." + side + ".bg1", x, y, tick_);
        part("powerbar", "front", f.power >= 3000 ? 1.0 : f.power % 1000 / 1000.0);
        std::string counter = "powerbar." + side + ".counter";
        video.text(font(static_cast<int>(fight_.number(counter + ".font", 0, -1))), std::to_string(f.power / 1000),
                   static_cast<int>(x + fight_.number(counter + ".offset", 0)),
                   static_cast<int>(y + fight_.number(counter + ".offset", 1)),
                   static_cast<int>(fight_.number(counter + ".font", 2, 0)),
                   static_cast<int>(fight_.number(counter + ".font", 1, 0)), {255, 255, 255, 255}, 2,
                   tintOf(fight_, counter + ".font"));

        x = fight_.number("face." + side + ".pos", 0);
        y = fight_.number("face." + side + ".pos", 1);
        element(video, "face." + side + ".bg", x, y, tick_);
        element(video, "face." + side + ".bg0", x, y, tick_);
        element(video, "face." + side + ".bg1", x, y, tick_);
        if (const Sprite* portrait = f.character.sprites.find(9000, 0)) {
            Look look;
            look.flipH = fight_.number("face." + side + ".face.facing", 0, 1) < 0;
            double local = video.height / 240.0;
            look.scaleX = local * fight_.number("face." + side + ".face.scale", 0, 1);
            look.scaleY = local * fight_.number("face." + side + ".face.scale", 1, 1);
            video.draw(*portrait, x + fight_.number("face." + side + ".face.offset", 0),
                       y + fight_.number("face." + side + ".face.offset", 1), look);
        }

        std::string name = "name." + side;
        video.text(font(static_cast<int>(fight_.number(name + ".name.font", 0, -1))), f.character.name,
                   static_cast<int>(fight_.number(name + ".pos", 0)), static_cast<int>(fight_.number(name + ".pos", 1)),
                   static_cast<int>(fight_.number(name + ".name.font", 2, 1)),
                   static_cast<int>(fight_.number(name + ".name.font", 1, 0)), {255, 255, 255, 255}, 1,
                   tintOf(fight_, name + ".name.font"));

        std::string icons = "winicon." + side;
        for (int w = 0; w < wins_[i]; ++w) {
            if (fight_.has(icons + ".pos")) {
                element(video, icons + ".n",
                        fight_.number(icons + ".pos", 0) + w * fight_.number(icons + ".iconoffset", 0),
                        fight_.number(icons + ".pos", 1) + w * fight_.number(icons + ".iconoffset", 1), tick_);
                continue;
            }
            int wx = i == 0 ? 138 - w * 9 : 175 + w * 9;
            video.fill(wx, 34, 7, 7, {0, 0, 0, 200});
            video.fill(wx + 1, 35, 5, 5, {255, 210, 60, 255});
        }
    }

    for (int side = 0; side < 2 && simul; ++side) {
        const Fighter* p = match_.partner(side);
        if (!p) continue;
        double life = std::max(0.0, p->life / p->character.constant("data.life", 1000));
        if (simulBars) {
            lifebar(video, "simul lifebar", side == 0 ? "p3" : "p4", life, life);
            continue;
        }
        std::string bar = side == 0 ? "powerbar.p1" : "powerbar.p2";
        double x = fight_.number(bar + ".pos", 0);
        double y = fight_.number(bar + ".pos", 1) + 12;
        double from = fight_.number(bar + ".range.x", 0);
        double to = fight_.number(bar + ".range.x", 1);
        double left = x + std::min(from, to);
        int width = static_cast<int>(std::fabs(to - from));
        video.fill(static_cast<int>(left) - 1, static_cast<int>(y) - 1, width + 2, 5, {0, 0, 0, 200});
        int filled = static_cast<int>(width * std::min(1.0, life));
        video.fill(static_cast<int>(from <= to ? left : left + width - filled), static_cast<int>(y), filled, 3,
                   {240, 200, 40, 255});
    }
    double x = fight_.number("time.pos", 0, 160);
    double y = fight_.number("time.pos", 1, 23);
    element(video, "time.bg", x, y, tick_);
    std::string clock = match_.timeLimit > 0 ? std::to_string((match_.timer + 59) / 60) : "--";
    video.text(font(static_cast<int>(fight_.number("time.counter.font", 0, -1))), clock, static_cast<int>(x),
               static_cast<int>(y), static_cast<int>(fight_.number("time.counter.font", 2, 0)),
               static_cast<int>(fight_.number("time.counter.font", 1, 0)), {255, 255, 255, 255}, 3,
               tintOf(fight_, "time.counter.font"));

    combo(video, 0);
    combo(video, 1);

    if (match_.winner < 0) {
        int announce = value("round.start.waittime", 30);
        int fight = announce + value("round.round.default.displaytime", 60);
        if (tick_ >= announce && tick_ < fight)
            message(video, "round.round.default", tick_ - announce, "Round " + std::to_string(round_), 1);
        else if (tick_ >= fight && tick_ < fight + 60) message(video, "round.fight", tick_ - fight, "FIGHT!", 1);
        return;
    }
    bool both = match_.teamDown(0) && match_.teamDown(1);
    bool timeOver = match_.timeLimit > 0 && match_.timer == 0;
    if (overTick_ < value("round.slow.time", 60) + value("round.over.waittime", 45) + value("round.win.time", 60)) {
        message(video,
                both       ? "round.dko"
                : timeOver ? "round.to"
                           : "round.ko",
                overTick_,
                both       ? "DOUBLE K.O."
                : timeOver ? "TIME OVER"
                           : "K.O.",
                1);
    } else {
        std::string text = "Draw Game";
        if (match_.winner < 2) {
            text = fight_.text("round.win.text", "%s Wins");
            size_t mark = text.find("%s");
            if (mark != std::string::npos) text.replace(mark, 2, match_.fighter(match_.winner).character.name);
        }
        std::string prefix = match_.winner < 2 ? "round.win" : "round.draw";
        video.text(font(static_cast<int>(fight_.number(prefix + ".font", 0, 1))), text,
                   static_cast<int>(fight_.number(prefix + ".offset", 0, 160)),
                   static_cast<int>(fight_.number(prefix + ".offset", 1, 70)), 0,
                   static_cast<int>(fight_.number(prefix + ".font", 1, 0)), {255, 220, 60, 255}, 3,
                   tintOf(fight_, prefix + ".font"));
    }
}

}
