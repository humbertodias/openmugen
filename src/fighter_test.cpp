// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "fighter_test.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "random.hpp"

namespace om {

namespace {

struct Range {
    bool set = false;
    double low = 0;
    double high = 0;

    bool contains(double v) const { return !set || (v >= low - 1e-9 && v <= high + 1e-9); }
};

Range parseRange(const std::string& text) {
    Range r;
    if (text.empty()) return r;
    r.set = true;
    size_t dots = text.find("..");
    r.low = std::strtod(text.c_str(), nullptr);
    r.high = dots == std::string::npos ? r.low : std::strtod(text.c_str() + dots + 2, nullptr);
    return r;
}

std::string showRange(const Range& r) {
    char buffer[64];
    if (r.low == r.high) std::snprintf(buffer, sizeof buffer, "%g", r.low);
    else std::snprintf(buffer, sizeof buffer, "%g..%g", r.low, r.high);
    return buffer;
}

std::vector<int> numbers(const std::string& text) {
    std::vector<int> out;
    std::istringstream in(text);
    int n;
    while (in >> n) out.push_back(n);
    return out;
}

bool startsWith(const std::string& text, const char* prefix) { return lower(text).rfind(prefix, 0) == 0; }

}

TestFile loadTestFile(const std::filesystem::path& path) {
    TestFile file;
    file.path = path;
    bool setup = false;
    for (Section& s : parseIni(path)) {
        if (s.title == "setup") {
            setup = true;
            file.p1 = s.get("p1", "kfm");
            file.p2 = s.get("p2", "kfm");
        } else if (s.title.rfind("case", 0) == 0) {
            file.cases.push_back({trim(s.title.substr(4)), std::move(s)});
        }
    }
    if (!setup) throw std::runtime_error(path.string() + ": missing [setup]");
    return file;
}

std::filesystem::path testCharacter(const std::filesystem::path& data, const std::string& name) {
    if (name.ends_with(".def")) return name;
    return data / name / (name + ".def");
}

// One entry per tick. Directions are numpad digits (6 = forward, 2 = down, 5 = neutral) or
// U D F B UF UB DF DB, relative to the way the fighter faces; buttons are a b c x y z s.
// "6 x14" holds an entry for 14 ticks; "2+x" combines a direction and buttons.
std::vector<CaseRun::Entry> CaseRun::parseInput(const std::string& text) {
    std::vector<Entry> out;
    for (const std::string& raw : splitList(text)) {
        std::string item = trim(raw);
        if (item.empty()) continue;
        int repeat = 1;
        size_t space = item.find(' ');
        if (space != std::string::npos) {
            std::string count = trim(item.substr(space + 1));
            if (count.size() > 1 && count[0] == 'x') repeat = std::atoi(count.c_str() + 1);
            item = trim(item.substr(0, space));
        }
        Entry e;
        std::stringstream parts(item);
        std::string part;
        while (std::getline(parts, part, '+')) {
            if (part.size() == 1 && part[0] >= '1' && part[0] <= '9') {
                int d = part[0] - '0';
                e.up = d >= 7;
                e.down = d <= 3;
                e.forward = d % 3 == 0;
                e.back = d % 3 == 1;
            } else if (!part.empty() && std::isupper(static_cast<unsigned char>(part[0]))) {
                for (char c : part) {
                    if (c == 'U') e.up = true;
                    if (c == 'D') e.down = true;
                    if (c == 'F') e.forward = true;
                    if (c == 'B') e.back = true;
                }
            } else {
                for (char c : part) {
                    switch (c) {
                        case 'a': e.buttons |= KeyA; break;
                        case 'b': e.buttons |= KeyB; break;
                        case 'c': e.buttons |= KeyC; break;
                        case 'x': e.buttons |= KeyX; break;
                        case 'y': e.buttons |= KeyY; break;
                        case 'z': e.buttons |= KeyZ; break;
                        case 's': e.buttons |= KeyStart; break;
                        default: throw std::runtime_error("unknown input '" + part + "'");
                    }
                }
            }
        }
        for (int i = 0; i < std::max(repeat, 1); ++i) out.push_back(e);
    }
    return out;
}

uint16_t CaseRun::keysFor(const Entry& e, int facing) {
    uint16_t keys = e.buttons;
    if (e.up) keys |= KeyUp;
    if (e.down) keys |= KeyDown;
    if (e.forward) keys |= facing > 0 ? KeyRight : KeyLeft;
    if (e.back) keys |= facing > 0 ? KeyLeft : KeyRight;
    return keys;
}

CaseRun::CaseRun(Match& match, const TestCase& testCase)
    : match_(match),
      case_(testCase),
      first_(parseInput(testCase.section.get("input"))),
      second_(parseInput(testCase.section.get("input2"))),
      ticks_(std::atoi(testCase.section.get("ticks", "120").c_str())),
      trace_(testCase.section.get("trace") == "1") {
    seedRandom(1);
    match_.reset();
}

bool CaseRun::step() {
    if (done()) return false;
    Fighter& p1 = match_.fighter(0);
    Fighter& p2 = match_.fighter(1);
    const Section& c = case_.section;

    if (tick_ < settleTicks) {
        match_.step(0, 0);
        if (++tick_ == settleTicks) {  // place the fighters and start measuring
            double distance = std::strtod(c.get("distance", "40").c_str(), nullptr);
            p1.x = -distance / 2;
            p2.x = distance / 2;
            if (!c.get("power").empty()) p1.power = std::atoi(c.get("power").c_str());
            if (!c.get("life").empty()) p1.life = std::atoi(c.get("life").c_str());
            match_.timer = match_.timeLimit;
            lifeBefore_ = p2.life;
            facing_ = p1.facing;
            startX_ = p1.x;
            previous_ = p1.stateNo;
        }
        return true;
    }

    int t = tick_ - settleTicks;
    uint16_t k1 = t < static_cast<int>(first_.size()) ? keysFor(first_[t], p1.facing) : 0;
    uint16_t k2 = t < static_cast<int>(second_.size()) ? keysFor(second_[t], p2.facing) : 0;
    match_.step(k1, k2);
    std::vector<int>& states = measured_.states;
    if (p1.stateNo >= 100 && std::find(states.begin(), states.end(), p1.stateNo) == states.end())
        states.push_back(p1.stateNo);
    if (p1.stateNo == 0 && previous_ != 0) measured_.len = t + 1;
    previous_ = p1.stateNo;
    measured_.top = std::max(measured_.top, -p1.y);
    std::vector<int>& p2States = measured_.p2States;
    if (p2.stateNo >= 100 && std::find(p2States.begin(), p2States.end(), p2.stateNo) == p2States.end())
        p2States.push_back(p2.stateNo);
    measured_.p2Top = std::max(measured_.p2Top, -p2.y);
    measured_.p2End = p2.stateNo;
    measured_.damage = lifeBefore_ - p2.life;
    measured_.dx = (p1.x - startX_) * facing_;
    measured_.end = p1.stateNo;
    if (trace_)
        std::printf("  %3d p1 state=%d anim=%d x=%.1f y=%.1f | p2 state=%d life=%d\n", t + 1, p1.stateNo, p1.anim, p1.x,
                    p1.y, p2.stateNo, p2.life);
    ++tick_;
    return !done();
}

std::vector<std::string> CaseRun::failures() const {
    const Section& c = case_.section;
    const Measured& m = measured_;
    std::vector<std::string> out;
    auto fail = [&](const std::string& what, const std::string& wanted, const std::string& got) {
        out.push_back(what + ": expected " + wanted + ", got " + got);
    };
    auto states = [&](const std::vector<int>& list, const char* reachedKey, const char* missingKey,
                      const char* what) {
        auto has = [&](int s) { return std::find(list.begin(), list.end(), s) != list.end(); };
        std::string reached;
        for (int s : list) reached += (reached.empty() ? "" : " ") + std::to_string(s);
        if (reached.empty()) reached = "none";
        for (int s : numbers(c.get(reachedKey)))
            if (!has(s)) fail(what, std::to_string(s), reached);
        for (int s : numbers(c.get(missingKey)))
            if (has(s)) fail(std::string("no") + what, "no " + std::to_string(s), reached);
    };
    states(m.states, "expect.state", "expect.nostate", "state");
    states(m.p2States, "expect.p2state", "expect.p2nostate", "p2state");
    auto range = [&](const char* key, const char* what, double value) {
        Range r = parseRange(c.get(key));
        char got[32];
        std::snprintf(got, sizeof got, "%g", std::round(value * 10) / 10);
        if (!r.contains(value)) fail(what, showRange(r), got);
    };
    range("expect.damage", "damage", m.damage);
    range("expect.dx", "dx", m.dx);
    range("expect.top", "top", m.top);
    range("expect.len", "len", m.len);
    range("expect.end", "end", m.end);
    range("expect.p2top", "p2top", m.p2Top);
    range("expect.p2end", "p2end", m.p2End);
    return out;
}

// Exact states, damage and end state; dx, top and len within 4. Player 2's lines only when it did
// something: states from 100 up, left the ground, or did not end standing.
std::vector<std::string> CaseRun::recorded() const {
    const Measured& m = measured_;
    auto around = [](double v, bool floorAtZero) {
        int center = static_cast<int>(std::lround(v));
        int low = center - 4;
        if (floorAtZero) low = std::max(low, 0);
        return std::to_string(low) + ".." + std::to_string(center + 4);
    };
    std::string states;
    for (int s : m.states) states += (states.empty() ? "" : " ") + std::to_string(s);
    std::vector<std::string> out;
    if (!states.empty()) out.push_back("expect.state = " + states);
    out.push_back("expect.damage = " + std::to_string(m.damage));
    out.push_back("expect.dx = " + around(m.dx, false));
    out.push_back("expect.top = " + around(m.top, true));
    out.push_back("expect.len = " + around(m.len, true));
    out.push_back("expect.end = " + std::to_string(m.end));
    std::string p2States;
    for (int s : m.p2States) p2States += (p2States.empty() ? "" : " ") + std::to_string(s);
    if (!p2States.empty()) out.push_back("expect.p2state = " + p2States);
    if (std::lround(m.p2Top) > 4) out.push_back("expect.p2top = " + around(m.p2Top, true));
    if (m.p2End != 0) out.push_back("expect.p2end = " + std::to_string(m.p2End));
    return out;
}

void writeRecording(const std::filesystem::path& file, const std::vector<std::vector<std::string>>& cases) {
    std::istringstream in(readFile(file));
    std::vector<std::string> lines;
    std::string line;
    while (std::getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    std::vector<std::string> out;
    int current = -1;  // index of the case being copied, -1 outside a case
    int seen = 0;      // cases met so far
    auto flush = [&]() {
        if (current < 0) return;
        size_t blanks = 0;
        while (!out.empty() && trim(out.back()).empty()) {
            out.pop_back();
            ++blanks;
        }
        for (const std::string& e : cases[current]) out.push_back(e);
        out.insert(out.end(), blanks, "");
    };
    for (const std::string& l : lines) {
        std::string stripped = stripLine(l);
        if (!stripped.empty() && stripped.front() == '[') {
            flush();
            current = startsWith(stripped, "[case") ? seen++ : -1;
            if (current >= static_cast<int>(cases.size())) current = -1;
        } else if (current >= 0 && startsWith(stripped, "expect.") && !startsWith(stripped, "expect.nostate") &&
                   !startsWith(stripped, "expect.p2nostate")) {
            continue;  // replaced by the measured values; the nostate lines cannot be measured, so they stay
        }
        out.push_back(l);
    }
    flush();
    std::ofstream o(file.string() + ".recorded", std::ios::binary);
    for (const std::string& l : out) o << l << '\n';
}

}
