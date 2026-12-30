// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

namespace om {

enum Key : uint16_t {
    KeyUp = 1,
    KeyDown = 2,
    KeyLeft = 4,
    KeyRight = 8,
    KeyA = 16,
    KeyB = 32,
    KeyC = 64,
    KeyX = 128,
    KeyY = 256,
    KeyZ = 512,
    KeyStart = 1024,
    KeyForward = 2048,
    KeyBack = 4096
};

struct Step {
    uint16_t keys = 0;
    bool direction = false;
    bool hold = false;
    bool release = false;
    bool fourWay = false;
    bool strict = false;
    int charge = 0;
};

struct Command {
    std::string name;
    std::vector<Step> steps;
    int time = 15;
    int buffer = 1;
};

Command parseCommand(const std::string& name, const std::string& text, int time, int buffer);

class InputHistory {
public:
    void push(uint16_t raw, int facing);
    bool matches(const Command& command) const;
    uint16_t current() const { return history_.empty() ? 0 : history_.front(); }
    void clear() { history_.clear(); }

private:
    bool down(const Step& step, size_t age) const;
    bool fires(const Step& step, size_t age) const;
    std::deque<uint16_t> history_;
};

}
