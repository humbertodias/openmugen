// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cmath>
#include <cstdio>

#include "character.hpp"
#include "fighter_test.hpp"
#include "harness.hpp"
#include "match.hpp"
#include "text.hpp"

// Kung Fu Man's SFF, AIR, SND, CNS and CMD load.
OM_TEST(kfm_files) {
    om::Character kfm;
    kfm.load("data/kfm/kfm.def", {"data"}, 1);
    check(kfm.sprites.size() > 100, "SFF sprites loaded");
    check(kfm.sprites.find(0, 0) != nullptr, "standing sprite");
    check(kfm.animations.count(0) && kfm.animations.count(200), "AIR animations loaded");
    check(!kfm.sounds.waves.empty(), "SND sounds loaded");
    check(kfm.states.count(200) && kfm.states.count(5000) && kfm.states.count(-1), "states loaded");
    check(!kfm.commands.empty(), "commands loaded");
}

// Kung Fu Man walks, crouches, jumps, punches, guards, falls and gets up.
OM_TEST(kfm_moves) {
    om::Character kfm;
    kfm.load("data/kfm/kfm.def", {"data"}, 1);
    om::Match match(kfm, kfm);
    idle(match, 30);
    check(match.fighter(0).stateNo == 0, "starts standing");

    double start = match.fighter(0).x;
    idle(match, 20, om::KeyRight);
    check(match.fighter(0).stateNo == 20 && match.fighter(0).x > start + 20, "walks forward");
    start = match.fighter(0).x;
    idle(match, 20, om::KeyLeft);
    check(match.fighter(0).x < start - 20, "walks backward");

    match.reset();
    idle(match, 30);
    idle(match, 3, om::KeyDown);
    idle(match, 10, om::KeyDown);
    check(match.fighter(0).stateType == 'C', "crouches");
    idle(match, 20);
    check(match.fighter(0).stateNo == 0, "stands up");

    idle(match, 2, om::KeyUp);
    idle(match, 12);
    check(match.fighter(0).stateType == 'A' && match.fighter(0).y < -20, "jumps");
    idle(match, 90);
    check(match.fighter(0).stateNo == 0 && match.fighter(0).y == 0, "lands");

    match.reset();
    idle(match, 10);
    match.fighter(0).x = -20;
    match.fighter(1).x = 20;
    int before = match.fighter(1).life;
    idle(match, 1, om::KeyX);
    check(match.fighter(0).stateNo == 200, "punch starts state 200");
    idle(match, 8);
    check(match.fighter(1).life < before, "punch deals damage");
    check(match.fighter(1).moveType == 'H', "opponent is in hit state");
    idle(match, 80);
    check(match.fighter(1).stateNo == 0 && match.fighter(0).stateNo == 0, "both recover");

    match.reset();
    idle(match, 10);
    match.fighter(0).x = -20;
    match.fighter(1).x = 20;
    idle(match, 1, 0, om::KeyRight);
    idle(match, 1, om::KeyX, om::KeyRight);
    idle(match, 8, 0, om::KeyRight);
    check(match.fighter(1).life == before, "holding back guards");
    idle(match, 60);
    check(match.fighter(1).stateNo == 0 && match.fighter(1).ctrl, "recovers after guarding");

    match.reset();
    idle(match, 10);
    match.fighter(0).x = -20;
    match.fighter(1).x = 20;
    match.fighter(1).life = 1;
    idle(match, 1, om::KeyX);
    idle(match, 120);
    check(match.winner == 0, "KO gives the round");
    check(match.fighter(1).stateNo == 5110, "loser stays down");

    match.reset();
    idle(match, 10);
    match.fighter(1).changeState(5110, 0);
    idle(match, 150);
    check(match.fighter(1).stateNo == 0 && match.fighter(1).ctrl, "gets up after being knocked down");

    match.noKnockout = true;
    match.reset();
    idle(match, 10);
    match.fighter(0).x = -20;
    match.fighter(1).x = 20;
    match.fighter(1).life = 1;
    idle(match, 1, om::KeyX);
    idle(match, 120);
    check(match.fighter(1).life == 1 && match.winner < 0, "training never knocks out");

    for (int i = 0; i < 2; ++i)
        for (const std::string& u : match.fighter(i).unsupported) std::printf("unsupported %s\n", u.c_str());
    for (const std::string& p : kfm.problems) std::printf("problem %s\n", p.c_str());
}

// Kung Fu Knee's second hit (state 1056) catches the opponent while it falls from the first, and only
// while it has juggle points left.
OM_TEST(juggle) {
    om::Character kfm;
    kfm.load("data/kfm/kfm.def", {"data"}, 1);
    om::TestFile juggle = om::loadTestFile(sample(
        "juggle.test", "[setup]\np1 = kfm\np2 = kfm\n[case knee twice]\ninput = 2, 3, 6+a, 5 x25, a\nticks = 120\n"));
    auto knee = [&](bool spent) {
        om::Match fight(kfm, kfm);
        om::CaseRun run(fight, juggle.cases.at(0));
        bool launched = false;
        while (run.step()) {
            om::Fighter& victim = fight.fighter(1);
            if (spent && !launched && victim.stateNo == 5030) victim.jugglePoints = 0;
            launched = launched || victim.stateNo == 5030;
        }
        return 1000 - fight.fighter(1).life;
    };
    int twoHits = knee(false);
    int oneHit = knee(true);
    check(twoHits > oneHit && oneHit > 0, "a falling fighter is juggled only while it has juggle points");
}

// Fast Kung Fu Palm blinks yellow (PalFX) and leaves a trail (AfterImage).
OM_TEST(palm) {
    om::Character kfm;
    kfm.load("data/kfm/kfm.def", {"data"}, 1);
    om::TestFile palm = om::loadTestFile(sample(
        "palm.test", "[setup]\np1 = kfm\np2 = kfm\n[case palm]\ninput = 2, 3, 6+x+y\npower = 330\nticks = 40\n"));
    {
        om::Match fight(kfm, kfm);
        om::CaseRun run(fight, palm.cases.at(0));
        bool tinted = false;
        size_t trail = 0;
        while (run.step()) {
            tinted = tinted || fight.fighter(0).palFx.active();
            trail = std::max(trail, fight.fighter(0).afterImage.ghosts.size());
        }
        check(tinted && trail >= 4 && fight.fighter(0).unsupported.empty(), "fast kung fu palm effects");
    }
}

// HD characters: Kung Fu Man with localcoord 640,480 is a half-size Kung Fu Man, going through the same
// states with every position halved, its hits pushing at half the speed.
OM_TEST(hd_characters) {
    std::string def = om::readFile(testerDef("hd", ""));
    def.insert(def.find("[Info]") + 6, "\nlocalcoord = 640,480");  // sample() may write CRLF
    om::Character hd, sd;
    hd.load(sample("hd.def", def.c_str()), {"data"}, 1);
    sd.load(testerDef("sd", ""), {"data"}, 1);
    check(hd.unit == 0.5 && sd.unit == 1, "localcoord gives the unit");
    om::Match big(sd, sd), half(hd, hd);
    bool same = true;
    double highest = 0;
    for (int i = 0; i < 90; ++i) {
        uint16_t keys = i < 20 ? om::KeyRight : i < 24 ? om::KeyUp : 0;  // walk, then a neutral jump
        big.step(keys, 0);
        half.step(keys, 0);
        const om::Fighter& a = big.fighter(0);
        const om::Fighter& b = half.fighter(0);
        highest = std::min(highest, b.y);
        same = same && a.stateNo == b.stateNo &&
               std::fabs((a.x - big.bounds.startLeft) * 0.5 - (b.x - half.bounds.startLeft)) < 1e-6 &&
               std::fabs(a.y * 0.5 - b.y) < 1e-6;
    }
    check(same && highest < -20, "a 640x480 character walks and jumps at half the size");
    auto push = [&](om::Character& attacker) {
        om::Match m(attacker, sd);
        m.fighter(1).x = m.fighter(0).x + 25;
        m.step(om::KeyX, 0);  // standing light punch
        for (int i = 0; i < 12 && m.fighter(1).moveType != 'H'; ++i) m.step(0, 0);
        return m.fighter(1).moveType == 'H' ? m.fighter(1).getHit.xvel : 0.0;
    };
    double full = push(sd), small = push(hd);
    check(full != 0 && std::fabs(small - full * 0.5) < 1e-6, "its hits push at half the speed");
}
