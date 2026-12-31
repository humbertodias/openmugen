// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

// The unit tests are grouped in areas. Each area is a function written with OM_TEST(name) and a ctest of its
// own (engine_<name>); the list of areas is in CMakeLists.txt. om_tests <area> runs one, om_tests runs all.

#pragma once

#include <cstdint>
#include <filesystem>

namespace om {
class Match;
}

namespace om_tests {

using Run = void (*)();

struct Register {
    Register(const char* name, Run run);
};

// Prints ok or FAIL with what was checked; a failure makes the run fail.
void check(bool ok, const char* what);

// Writes text to a file in the temporary folder and returns its path.
std::filesystem::path sample(const char* name, const char* text);

// A character made of Kung Fu Man's files plus the states in cns and the AIR actions in air.
std::filesystem::path testerDef(const char* name, const char* cns, const char* air = "");

// Steps the match for ticks ticks with the same keys held.
void idle(om::Match& match, int ticks, uint16_t first = 0, uint16_t second = 0);

}

#define OM_TEST(name)                                                          \
    static void om_test_##name();                                              \
    static const om_tests::Register om_register_##name(#name, om_test_##name); \
    static void om_test_##name()

using om_tests::check;
using om_tests::idle;
using om_tests::sample;
using om_tests::testerDef;
