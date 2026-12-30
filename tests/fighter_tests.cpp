// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

// Scripted move tests: each case of a tests/fighters/*.test file feeds inputs to player 1 in a match
// and checks the states it went through, the damage, how far it moved and jumped, and how long the
// move took. Format: docs/testing.md. With --record, writes <file>.recorded with the measured values.

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>

#include "character.hpp"
#include "match.hpp"
#include "random.hpp"
#include "text.hpp"

namespace {

constexpr int settleTicks = 20;  // idle ticks after the reset, before the input starts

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

// One entry per tick. Directions are numpad digits (6 = forward, 2 = down, 5 = neutral) or
// U D F B UF UB DF DB, relative to the way the fighter faces; buttons are a b c x y z s.
// "6 x14" holds an entry for 14 ticks; "2+x" combines a direction and buttons.
struct Entry {
    bool up = false, down = false, forward = false, back = false;
    uint16_t buttons = 0;
};

std::vector<Entry> parseInput(const std::string& text) {
    std::vector<Entry> out;
    for (const std::string& raw : om::splitList(text)) {
        std::string item = om::trim(raw);
        if (item.empty()) continue;
        int repeat = 1;
        size_t space = item.find(' ');
        if (space != std::string::npos) {
            std::string count = om::trim(item.substr(space + 1));
            if (count.size() > 1 && count[0] == 'x') repeat = std::atoi(count.c_str() + 1);
            item = om::trim(item.substr(0, space));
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
                        case 'a': e.buttons |= om::KeyA; break;
                        case 'b': e.buttons |= om::KeyB; break;
                        case 'c': e.buttons |= om::KeyC; break;
                        case 'x': e.buttons |= om::KeyX; break;
                        case 'y': e.buttons |= om::KeyY; break;
                        case 'z': e.buttons |= om::KeyZ; break;
                        case 's': e.buttons |= om::KeyStart; break;
                        default: throw std::runtime_error("unknown input '" + part + "'");
                    }
                }
            }
        }
        for (int i = 0; i < std::max(repeat, 1); ++i) out.push_back(e);
    }
    return out;
}

uint16_t keysFor(const Entry& e, int facing) {
    uint16_t keys = e.buttons;
    if (e.up) keys |= om::KeyUp;
    if (e.down) keys |= om::KeyDown;
    if (e.forward) keys |= facing > 0 ? om::KeyRight : om::KeyLeft;
    if (e.back) keys |= facing > 0 ? om::KeyLeft : om::KeyRight;
    return keys;
}

std::filesystem::path characterDef(const std::string& name) {
    if (name.ends_with(".def")) return name;
    return std::filesystem::path("data") / name / (name + ".def");
}

struct Measured {
    std::vector<int> states;  // P1 states from 100 up, in the order first reached
    int damage = 0;
    double dx = 0;
    double top = 0;
    int len = 0;
    int end = 0;
};

Measured run(om::Match& match, const om::Section& c) {
    std::vector<Entry> first = parseInput(c.get("input"));
    std::vector<Entry> second = parseInput(c.get("input2"));
    double distance = std::strtod(c.get("distance", "40").c_str(), nullptr);
    int ticks = std::atoi(c.get("ticks", "120").c_str());
    bool trace = c.get("trace") == "1";

    om::seedRandom(1);
    match.reset();
    om::Fighter& p1 = match.fighter(0);
    om::Fighter& p2 = match.fighter(1);
    for (int i = 0; i < settleTicks; ++i) match.step(0, 0);
    p1.x = -distance / 2;
    p2.x = distance / 2;
    if (!c.get("power").empty()) p1.power = std::atoi(c.get("power").c_str());
    if (!c.get("life").empty()) p1.life = std::atoi(c.get("life").c_str());
    match.timer = match.timeLimit;

    Measured m;
    int lifeBefore = p2.life;
    int facing = p1.facing;
    double startX = p1.x;
    int previous = p1.stateNo;
    for (int t = 0; t < ticks; ++t) {
        uint16_t k1 = t < static_cast<int>(first.size()) ? keysFor(first[t], p1.facing) : 0;
        uint16_t k2 = t < static_cast<int>(second.size()) ? keysFor(second[t], p2.facing) : 0;
        match.step(k1, k2);
        if (p1.stateNo >= 100 && std::find(m.states.begin(), m.states.end(), p1.stateNo) == m.states.end())
            m.states.push_back(p1.stateNo);
        if (p1.stateNo == 0 && previous != 0) m.len = t + 1;
        previous = p1.stateNo;
        m.top = std::max(m.top, -p1.y);
        if (trace)
            std::printf("  %3d p1 state=%d anim=%d x=%.1f y=%.1f | p2 state=%d life=%d\n", t + 1, p1.stateNo, p1.anim,
                        p1.x, p1.y, p2.stateNo, p2.life);
    }
    m.damage = lifeBefore - p2.life;
    m.dx = (p1.x - startX) * facing;
    m.end = p1.stateNo;
    return m;
}

std::vector<int> numbers(const std::string& text) {
    std::vector<int> out;
    std::istringstream in(text);
    int n;
    while (in >> n) out.push_back(n);
    return out;
}

std::vector<std::string> check(const om::Section& c, const Measured& m) {
    std::vector<std::string> failures;
    auto fail = [&](const std::string& what, const std::string& wanted, const std::string& got) {
        failures.push_back(what + ": expected " + wanted + ", got " + got);
    };
    auto has = [&](int s) { return std::find(m.states.begin(), m.states.end(), s) != m.states.end(); };
    std::string reached;
    for (int s : m.states) reached += (reached.empty() ? "" : " ") + std::to_string(s);
    if (reached.empty()) reached = "none";
    for (int s : numbers(c.get("expect.state")))
        if (!has(s)) fail("state", std::to_string(s), reached);
    for (int s : numbers(c.get("expect.nostate")))
        if (has(s)) fail("nostate", "no " + std::to_string(s), reached);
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
    return failures;
}

// The expect lines --record writes: exact states, damage and end state; dx, top and len within 4.
std::vector<std::string> recorded(const Measured& m) {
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
    return out;
}

// Copies the file, replacing the expect lines of every case with the measured ones.
void writeRecording(const std::filesystem::path& file, const std::vector<std::vector<std::string>>& cases) {
    std::istringstream in(om::readFile(file));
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
        while (!out.empty() && om::trim(out.back()).empty()) {
            out.pop_back();
            ++blanks;
        }
        for (const std::string& e : cases[current]) out.push_back(e);
        out.insert(out.end(), blanks, "");
    };
    for (const std::string& l : lines) {
        std::string stripped = om::stripLine(l);
        if (!stripped.empty() && stripped.front() == '[') {
            flush();
            current = om::lower(stripped).rfind("[case", 0) == 0 ? seen++ : -1;
            if (current >= static_cast<int>(cases.size())) current = -1;
        } else if (current >= 0 && om::lower(stripped).rfind("expect.", 0) == 0 &&
                   om::lower(stripped).rfind("expect.nostate", 0) != 0) {
            continue;  // replaced by the measured values; nostate cannot be measured, so it stays
        }
        out.push_back(l);
    }
    flush();
    std::ofstream o(file.string() + ".recorded", std::ios::binary);
    for (const std::string& l : out) o << l << '\n';
}

int runFile(const std::filesystem::path& file, bool record) {
    std::vector<om::Section> sections = om::parseIni(file);
    const om::Section* setup = nullptr;
    for (const om::Section& s : sections)
        if (s.title == "setup") setup = &s;
    if (!setup) throw std::runtime_error(file.string() + ": missing [setup]");

    om::Character first;
    om::Character second;
    first.load(characterDef(setup->get("p1", "kfm")), {"data"}, 1);
    second.load(characterDef(setup->get("p2", "kfm")), {"data"}, 2);
    om::Match match(first, second);

    std::printf("TEST: %s\n", file.string().c_str());
    int passed = 0;
    int failed = 0;
    std::vector<std::vector<std::string>> recordings;
    for (const om::Section& c : sections) {
        if (c.title.rfind("case", 0) != 0) continue;
        std::string name = om::trim(c.title.substr(4));
        if (c.get("trace") == "1") std::printf("trace %s\n", name.c_str());
        Measured m = run(match, c);
        recordings.push_back(recorded(m));
        std::vector<std::string> failures = check(c, m);
        if (failures.empty()) {
            ++passed;
            continue;
        }
        ++failed;
        for (const std::string& f : failures) std::printf("FAIL %s: %s\n", name.c_str(), f.c_str());
    }
    std::printf("TESTS %d passed, %d failed\n", passed, failed);
    if (record) {
        writeRecording(file, recordings);
        std::printf("recorded %s.recorded\n", file.string().c_str());
    }
    return failed;
}

}

int main(int argc, char** argv) {
    bool record = false;
    std::vector<std::filesystem::path> files;
    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--record") record = true;
        else files.push_back(a);
    }
    if (files.empty()) {
        std::fprintf(stderr, "usage: om_fighter_tests [--record] tests/fighters/<name>.test...\n");
        return 2;
    }
    int failed = 0;
    try {
        for (const auto& f : files) failed += runFile(f, record);
    } catch (const std::exception& e) {
        std::fprintf(stderr, "om_fighter_tests: %s\n", e.what());
        return 2;
    }
    return failed ? 1 : 0;
}
