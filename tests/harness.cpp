// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "harness.hpp"

#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <set>
#include <string>
#include <vector>

#include "match.hpp"
#include "random.hpp"

namespace om_tests {

namespace {

int failures = 0;

std::map<std::string, Run>& areas() {
    static std::map<std::string, Run> all;
    return all;
}

}

Register::Register(const char* name, Run run) { areas()[name] = run; }

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

std::filesystem::path sample(const char* name, const char* text) {
    std::filesystem::path path = std::filesystem::temp_directory_path() / name;
    std::ofstream(path) << text;
    return path;
}

std::filesystem::path testerDef(const char* name, const char* cns, const char* air) {
    std::filesystem::path kfm = std::filesystem::absolute("data/kfm");
    std::string def = "[Info]\nname = tester\n[Files]\n";
    std::ifstream original(kfm / "kfm.air");
    std::string animations((std::istreambuf_iterator<char>(original)), std::istreambuf_iterator<char>());
    def += "anim = " + sample((std::string(name) + ".air").c_str(), (animations + "\n" + air).c_str()).string() + "\n";
    for (const char* entry :
         {"cmd = kfm.cmd", "cns = kfm.cns", "st = kfm.cns", "sprite = kfm.sff", "sound = kfm.snd"}) {
        std::string line = entry;
        size_t at = line.find("= ") + 2;
        def += line.substr(0, at) + (kfm / line.substr(at)).string() + "\n";
    }
    def += "st1 = " + sample((std::string(name) + ".cns").c_str(), cns).string() + "\n";
    return sample((std::string(name) + ".def").c_str(), def.c_str());
}

void idle(om::Match& match, int ticks, uint16_t first, uint16_t second) {
    for (int i = 0; i < ticks; ++i) match.step(first, second);
}

}

// om_tests: every area. om_tests <area>...: those areas. om_tests --expect <area>...: fails unless exactly those
// areas exist, so CMakeLists.txt can't forget one.
int main(int argc, char** argv) {
    auto& areas = om_tests::areas();
    if (argc > 1 && std::strcmp(argv[1], "--expect") == 0) {
        std::set<std::string> expected(argv + 2, argv + argc);
        bool same = true;
        for (const auto& [name, run] : areas)
            if (!expected.count(name)) {
                std::printf("FAIL area %s is not in CMakeLists.txt\n", name.c_str());
                same = false;
            }
        for (const std::string& name : expected)
            if (!areas.count(name)) {
                std::printf("FAIL area %s in CMakeLists.txt does not exist\n", name.c_str());
                same = false;
            }
        if (same) std::printf("ok   %zu areas, all in CMakeLists.txt\n", areas.size());
        return same ? 0 : 1;
    }
    std::vector<std::string> chosen(argv + 1, argv + argc);
    if (chosen.empty())
        for (const auto& [name, run] : areas) chosen.push_back(name);
    for (const std::string& name : chosen) {
        auto it = areas.find(name);
        if (it == areas.end()) {
            std::printf("FAIL unknown area %s\n", name.c_str());
            return 1;
        }
        std::printf("== %s\n", name.c_str());
        om::seedRandom(1);  // each area starts from the same random numbers, whatever ran before it
        it->second();
    }
    std::printf("%d failure(s)\n", om_tests::failures);
    return om_tests::failures ? 1 : 0;
}
