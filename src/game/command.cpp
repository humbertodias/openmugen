// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "command.hpp"

#include <algorithm>

#include "text.hpp"

namespace om {

namespace {

constexpr uint16_t verticalAndForward = KeyUp | KeyDown | KeyForward | KeyBack;

uint16_t symbol(const std::string& name) {
    if (name == "U") return KeyUp;
    if (name == "D") return KeyDown;
    if (name == "F") return KeyForward;
    if (name == "B") return KeyBack;
    if (name == "UF") return KeyUp | KeyForward;
    if (name == "UB") return KeyUp | KeyBack;
    if (name == "DF") return KeyDown | KeyForward;
    if (name == "DB") return KeyDown | KeyBack;
    if (name == "a") return KeyA;
    if (name == "b") return KeyB;
    if (name == "c") return KeyC;
    if (name == "x") return KeyX;
    if (name == "y") return KeyY;
    if (name == "z") return KeyZ;
    if (name == "s") return KeyStart;
    return 0;
}

}

Command parseCommand(const std::string& name, const std::string& text, int time, int buffer) {
    Command command{name, {}, time, buffer};
    for (const std::string& part : splitList(text)) {
        Step step;
        size_t i = 0;
        while (i < part.size()) {
            char c = part[i];
            if (c == '/') step.hold = true;
            else if (c == '$') step.fourWay = true;
            else if (c == '>') step.strict = true;
            else if (c == '~') {
                step.release = true;
                while (i + 1 < part.size() && std::isdigit(static_cast<unsigned char>(part[i + 1])))
                    // Capped well above any match's length, so a long run of digits can't overflow.
                    step.charge = std::min(step.charge * 10 + (part[++i] - '0'), 1 << 20);
            } else if (c != ' ') break;
            ++i;
        }
        std::string rest = part.substr(i);
        size_t start = 0;
        while (start <= rest.size()) {
            size_t plus = rest.find('+', start);
            if (plus == std::string::npos) plus = rest.size();
            step.keys |= symbol(trim(rest.substr(start, plus - start)));
            start = plus + 1;
        }
        if (!step.keys) return {name, {}, time, buffer};
        step.direction = (step.keys & verticalAndForward) != 0;
        command.steps.push_back(step);
    }
    return command;
}

void InputHistory::push(uint16_t raw, int facing) {
    uint16_t keys = raw & ~(KeyForward | KeyBack);
    if (raw & KeyRight) keys |= facing > 0 ? KeyForward : KeyBack;
    if (raw & KeyLeft) keys |= facing > 0 ? KeyBack : KeyForward;
    history_.push_front(keys);
    if (history_.size() > 120) history_.pop_back();
}

bool InputHistory::down(const Step& step, size_t age) const {
    if (age >= history_.size()) return false;
    uint16_t keys = history_[age];
    if (!step.direction) return (keys & step.keys) == step.keys;
    if (step.fourWay) return (keys & step.keys) != 0;
    return (keys & verticalAndForward) == step.keys;
}

bool InputHistory::fires(const Step& step, size_t age) const {
    if (step.hold) return down(step, age);
    if (step.release) {
        if (down(step, age) || !down(step, age + 1)) return false;
        for (int i = 1; i <= step.charge; ++i)
            if (!down(step, age + i)) return false;
        return true;
    }
    return down(step, age) && !down(step, age + 1);
}

bool InputHistory::matches(const Command& command) const {
    if (command.steps.empty()) return false;
    const Step& last = command.steps.back();
    size_t window = last.hold ? 1 : static_cast<size_t>(std::max(command.buffer, 1));
    for (size_t end = 0; end < window && end < history_.size(); ++end) {
        if (!fires(last, end)) continue;
        size_t age = end;
        bool complete = true;
        for (size_t i = command.steps.size() - 1; i-- > 0;) {
            const Step& step = command.steps[i];
            const Step& next = command.steps[i + 1];
            bool sameTickAllowed = step.release || step.hold || (step.direction && !next.direction);
            size_t from = sameTickAllowed ? age : age + 1;
            size_t found = history_.size();
            for (size_t k = from; k <= end + command.time && k < history_.size(); ++k) {
                if (fires(step, k)) {
                    found = k;
                    break;
                }
            }
            if (found == history_.size()) {
                complete = false;
                break;
            }
            if (next.strict)
                for (size_t k = age + 1; k < found; ++k)
                    if (history_[k] != history_[found]) complete = false;
            if (!complete) break;
            age = found;
        }
        if (complete) return true;
    }
    return false;
}

}
