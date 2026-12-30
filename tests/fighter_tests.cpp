// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

// Headless runner for the scripted move tests (format: docs/testing.md), used by ctest.
// openmugen --test runs the same cases on screen.

#include <cstdio>

#include "character.hpp"
#include "fighter_test.hpp"

namespace {

int runFile(const std::filesystem::path& path, bool record) {
    om::TestFile file = om::loadTestFile(path);
    om::Character first;
    om::Character second;
    first.load(om::testCharacter("data", file.p1), {"data"}, 1);
    second.load(om::testCharacter("data", file.p2), {"data"}, 2);
    om::Match match(first, second);

    std::printf("TEST: %s\n", path.string().c_str());
    int passed = 0;
    int failed = 0;
    std::vector<std::vector<std::string>> recordings;
    for (const om::TestCase& c : file.cases) {
        if (c.section.get("trace") == "1") std::printf("trace %s\n", c.name.c_str());
        om::CaseRun run(match, c);
        while (run.step()) {
        }
        recordings.push_back(run.recorded());
        std::vector<std::string> failures = run.failures();
        if (failures.empty()) {
            ++passed;
            continue;
        }
        ++failed;
        for (const std::string& f : failures) std::printf("FAIL %s: %s\n", c.name.c_str(), f.c_str());
    }
    std::printf("TESTS %d passed, %d failed\n", passed, failed);
    if (record) {
        om::writeRecording(path, recordings);
        std::printf("recorded %s.recorded\n", path.string().c_str());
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
