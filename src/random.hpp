// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <random>

namespace om {

// One random sequence for the whole game: the random trigger, the CPU opponent and the stage choice.
// It starts from a different seed on every run; seedRandom repeats a sequence, for tests and replays.
// std::mt19937 produces the same numbers on every platform, unlike std::rand.
inline std::mt19937& randomEngine() {
    static std::mt19937 engine{std::random_device{}()};
    return engine;
}

inline void seedRandom(uint32_t seed) { randomEngine().seed(seed); }

// A number from 0 to count - 1.
inline int randomBelow(int count) {
    return static_cast<int>(randomEngine()() % static_cast<uint32_t>(count));
}

}
