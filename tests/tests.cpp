// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <iterator>

#include "character.hpp"
#include "fighter_test.hpp"
#include "grid.hpp"
#include "match.hpp"
#include "png.hpp"
#include "random.hpp"
#include "screenpack.hpp"
#include "settings.hpp"
#include "stage.hpp"
#include "storyboard.hpp"
#include "music.hpp"

namespace {

int failures = 0;

void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

struct Fake : om::Context {
    int time = 7;
    Fake* other = nullptr;  // where "parent," and "helper(n)," lead; "root," leads nowhere
    double argument = -1;
    om::Context* redirect(const std::string& name, const om::Value* arg) override {
        argument = arg ? arg->v : -1;
        return name == "parent" || name == "helper" ? other : nullptr;
    }
    om::Value trigger(const std::string& name, const std::vector<om::Value>& args) override {
        if (name == "time") return om::Value::of(time);
        if (name == "statetype") return om::Value::of(static_cast<int>('S'));
        if (name == "animelemtime") return om::Value::of(args[0].toInt() == 3 ? 0 : -5);
        if (name == "vel.x") return om::Value::real(2.5);
        return om::Value::of(0);
    }
    bool command(const std::string& name) override { return name == "holdfwd"; }
    om::Value constant(const std::string&) override { return om::Value::real(1.5); }
};

Fake* lastFake = nullptr;

double eval(const char* source) {
    static Fake other;
    other.time = 99;
    static Fake fake;
    fake = Fake{};
    fake.other = &other;
    lastFake = &fake;
    return om::compile(source)->eval(fake).v;
}

std::filesystem::path sample(const char* name, const char* text) {
    std::filesystem::path path = std::filesystem::temp_directory_path() / name;
    std::ofstream(path) << text;
    return path;
}

// A character made of Kung Fu Man's files plus the states in cns and the AIR actions in air.
std::filesystem::path testerDef(const char* name, const char* cns, const char* air = "") {
    std::filesystem::path kfm = std::filesystem::absolute("data/kfm");
    std::string def = "[Info]\nname = tester\n[Files]\n";
    std::ifstream original(kfm / "kfm.air");
    std::string animations((std::istreambuf_iterator<char>(original)), std::istreambuf_iterator<char>());
    def += "anim = " + sample((std::string(name) + ".air").c_str(), (animations + "\n" + air).c_str()).string() + "\n";
    for (const char* entry : {"cmd = kfm.cmd", "cns = kfm.cns", "st = kfm.cns", "sprite = kfm.sff",
                              "sound = kfm.snd"}) {
        std::string line = entry;
        size_t at = line.find("= ") + 2;
        def += line.substr(0, at) + (kfm / line.substr(at)).string() + "\n";
    }
    def += "st1 = " + sample((std::string(name) + ".cns").c_str(), cns).string() + "\n";
    return sample((std::string(name) + ".def").c_str(), def.c_str());
}

void idle(om::Match& match, int ticks, uint16_t first = 0, uint16_t second = 0) {
    for (int i = 0; i < ticks; ++i) match.step(first, second);
}

}

int main() {
    om::seedRandom(1);  // the match tests below must not depend on luck

    om::seedRandom(42);
    int first[3] = {om::randomBelow(1000), om::randomBelow(1000), om::randomBelow(1000)};
    om::seedRandom(42);
    bool same = true;
    for (int n : first) same = same && om::randomBelow(1000) == n;
    check(same, "same seed repeats the random sequence");
    bool inRange = true;
    for (int i = 0; i < 1000; ++i) inRange = inRange && om::randomBelow(4) >= 0 && om::randomBelow(4) < 4;
    check(inRange, "random numbers stay in range");
    om::seedRandom(1);

    check(eval("1 + 2 * 3") == 7, "operator precedence");
    check(eval("7 / 2") == 3, "integer division");
    check(eval("7 / 2.0") == 3.5, "float division");
    check(eval("time = [5,9]") == 1, "inclusive range");
    check(eval("time = (7,9]") == 0, "exclusive range");
    check(eval("(time = 7) && statetype = S") == 1, "state letters");
    check(eval("statetype != A") == 1, "state letter inequality");
    check(eval("command = \"holdfwd\" && command != \"holdback\"") == 1, "command triggers");
    check(eval("animelem = 3") == 1, "animelem");
    check(eval("animelem = 4, >= 0") == 0, "animelem with operator");
    check(eval("vel x > 2 && const(velocity.walk.fwd.x) = 1.5") == 1, "axis selector and const");
    check(eval("ifelse(time < 0, 1, -2)") == -2, "ifelse");
    check(eval("parent, time") == 99, "redirect");
    check(eval("parent, time = 99 && time = 7") == 1, "a redirect covers only the trigger after it");
    check(eval("helper(1200), time + 1") == 100 && lastFake->argument == 1200, "redirect with an argument");
    check(eval("root, time") == 0, "a redirect that leads nowhere gives 0");
    check(eval("ifelse(parent, time = 99, 1, 2)") == 1, "redirect inside a function call");

    om::Command motion = om::parseCommand("qcf", "~D, DF, F, x", 15, 1);
    om::InputHistory history;
    for (uint16_t keys : {om::KeyDown, om::KeyDown, static_cast<om::Key>(om::KeyDown | om::KeyRight), om::KeyRight})
        history.push(keys, 1);
    history.push(om::KeyRight | om::KeyX, 1);
    check(history.matches(motion), "quarter circle forward");
    history.clear();
    for (uint16_t keys : {om::KeyDown, om::KeyRight}) history.push(keys, 1);
    check(!history.matches(motion), "incomplete motion is rejected");

    om::Character kfm;
    kfm.load("data/kfm/kfm.def", {"data"}, 1);
    check(kfm.sprites.size() > 100, "SFF sprites loaded");
    check(kfm.sprites.find(0, 0) != nullptr, "standing sprite");
    check(kfm.animations.count(0) && kfm.animations.count(200), "AIR animations loaded");
    check(!kfm.sounds.waves.empty(), "SND sounds loaded");
    check(kfm.states.count(200) && kfm.states.count(5000) && kfm.states.count(-1), "states loaded");
    check(!kfm.commands.empty(), "commands loaded");

    om::Stage stage;
    stage.load(sample("om_stage.def",
                      "[BGdef]\n[BG back]\ntype = normal\nspriteno = 0,0\n"
                      "[BG front]\ntype = normal\nspriteno = 1,0\ntrans = add\nlayerno = 1\n"));
    check(stage.layers.size() == 2 && !stage.layers[0].masked && stage.layers[1].masked && stage.layers[1].front,
          "stage layers loaded");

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

    om::Screenpack pack;
    pack.load(sample("om_fight.def", "[Lifebar]\np1.range.x = 0,-127\n"));
    check(pack.number("lifebar.p1.range.x", 1) == -127, "screenpack values");

    for (int i = 0; i < 2; ++i)
        for (const std::string& u : match.fighter(i).unsupported) std::printf("unsupported %s\n", u.c_str());
    for (const std::string& p : kfm.problems) std::printf("problem %s\n", p.c_str());
    // Kung Fu Knee's second hit (state 1056) catches the opponent while it falls from the first, and only
    // while it has juggle points left.
    om::TestFile juggle = om::loadTestFile(
        sample("juggle.test",
               "[setup]\np1 = kfm\np2 = kfm\n[case knee twice]\ninput = 2, 3, 6+a, 5 x25, a\nticks = 120\n"));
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

    om::PalFx tint;
    tint.time = 5;
    tint.add[0] = 32;
    tint.mul[2] = 128;
    check(tint.apply(0xFF102030u) == 0xFF302018u, "palfx adds, then multiplies by mul / 256");
    tint = {};
    tint.color = 0;
    check(tint.apply(0xFFFF0000u) == 0xFF4C4C4Cu, "palfx color 0 grays");
    tint = {};
    tint.invert = true;
    check(tint.apply(0xFF0000FFu) == 0xFFFFFF00u && !tint.active(), "palfx invertall, inactive without time");

    // Fast Kung Fu Palm blinks yellow (PalFX) and leaves a trail (AfterImage).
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

    // The simple controllers, from a state added to Kung Fu Man.
    {
        std::filesystem::path def = testerDef("controllers",
                                       "[Statedef 9000]\ntype = S\nphysics = S\nctrl = 0\n"
                                       "[State 9000, 1]\ntype = LifeSet\ntrigger1 = Time = 0\nvalue = 500\n"
                                       "[State 9000, 2]\ntype = PowerSet\ntrigger1 = Time = 0\nvalue = 1234\n"
                                       "[State 9000, 3]\ntype = VarRandom\ntrigger1 = Time = 0\nv = 5\nrange = 10,12\n"
                                       "[State 9000, 4]\ntype = VarRangeSet\ntrigger1 = Time = 0\nfirst = 10\n"
                                       "last = 12\n"
                                       "value = 7\n"
                                       "[State 9000, 5]\ntype = AttackMulSet\ntrigger1 = Time = 0\nvalue = 2\n"
                                       "[State 9000, 6]\ntype = AngleSet\ntrigger1 = Time = 0\nvalue = 30\n"
                                       "[State 9000, 7]\ntype = AngleAdd\ntrigger1 = Time = 0\nvalue = 15\n"
                                       "[State 9000, 8]\ntype = AngleMul\ntrigger1 = Time = 0\nvalue = 2\n"
                                       "[State 9000, 9]\ntype = AngleDraw\ntrigger1 = 1\nscale = 2,1\n"
                                       "[State 9000, 10]\ntype = Trans\ntrigger1 = 1\ntrans = add\nalpha = 128,128\n"
                                       "[State 9000, 11]\ntype = Offset\ntrigger1 = 1\nx = 5\ny = -3\n"
                                       "[State 9000, 12]\ntype = EnvColor\ntrigger1 = Time = 0\nvalue = 255,0,0\n"
                                       "time = 10\nunder = 1\n"
                                       "[State 9000, 13]\ntype = VictoryQuote\ntrigger1 = Time = 0\nvalue = 3\n"
                                       "[State 9000, 14]\ntype = PlaySnd\ntrigger1 = Time = 0\nvalue = 0,0\n"
                                       "channel = 1\n"
                                       "abspan = 160\nvolumescale = 50\n"
                                       "[State 9000, 15]\ntype = StopSnd\ntrigger1 = Time = 0\nchannel = 1\n"
                                       "[State 9000, 16]\ntype = MakeDust\ntrigger1 = 1\npos = 10,0\npos2 = -10,0\n"
                                       "spacing = 3\n");
        om::Character tester;
        tester.load(def, {"data"}, 1);
        om::Match fight(tester, kfm);
        om::Fighter& f = fight.fighter(0);
        f.changeState(9000, 0);
        fight.step(0, 0);
        const auto& sounds = fight.events.sounds;
        bool played = sounds.size() == 2 && sounds[0].channel == 1 && sounds[0].pan == 1 && sounds[0].volume == 0.5 &&
                      sounds[1].action == om::Sound::Action::Stop && sounds[1].player == &f;
        int random = f.vars[5].toInt();
        check(f.life == 500 && f.power == 1234 && random >= 10 && random <= 12 && f.vars[11].toInt() == 7 &&
                  f.vars[13].toInt() == 0 && f.attackMul == 2 && f.victoryQuote == 3,
              "life, power, variables, attack and victory quote controllers");
        check(f.angle == 90 && f.angleDraw && f.drawScaleX == 2 && f.trans == 'A' && f.transAlpha == 128 &&
                  f.offsetX == 5 && f.offsetY == -3 && fight.events.envColor.time == 10 &&
                  fight.events.envColor.under,
              "drawing controllers");
        check(played, "playsnd channel, abspan and volumescale, then stopsnd");
        bool puffs = fight.sparks.size() == 2 && fight.sparks[0].dust && fight.sparks[0].x == f.x + 10 &&
                     fight.sparks[1].x == f.x - 10;
        fight.step(0, 0);
        fight.step(0, 0);
        bool spaced = fight.sparks.size() == 2;
        fight.step(0, 0);
        check(puffs && spaced && fight.sparks.size() == 4, "makedust at pos and pos2, every spacing ticks");
        check(f.unsupported.empty(), "no unsupported controller");
    }

    // Explods: placed by player 1 or 2, moving, bound, modified, counted and removed.
    {
        om::Character tester;
        tester.load(testerDef("explods", "[Statedef 9100]\ntype = S\nphysics = S\nctrl = 0\n"
                                         "[State 9100, moving]\ntype = Explod\ntrigger1 = Time = 0\nanim = 0\n"
                                         "id = 7\npos = 10,-20\nvel = 1,0\nremovetime = 5\n"
                                         "[State 9100, bound]\ntype = Explod\ntrigger1 = Time = 0\nanim = 0\n"
                                         "id = 8\npostype = p2\npos = 0,-50\nbindtime = -1\n"
                                         "[State 9100, until the end]\ntype = Explod\ntrigger1 = Time = 0\n"
                                         "anim = 0\nid = 9\n"
                                         "[State 9100, bigger]\ntype = ModifyExplod\ntrigger1 = Time = 1\nid = 8\n"
                                         "scale = 2,2\n"
                                         "[State 9100, count]\ntype = VarSet\ntrigger1 = 1\nv = 1\n"
                                         "value = NumExplod(7) * 10 + NumExplod\n"
                                         "[State 9100, remove]\ntype = RemoveExplod\ntrigger1 = Time = 3\nid = 8\n"),
                    {"data"}, 1);
        om::Match fight(tester, kfm);
        om::Fighter& f = fight.fighter(0);
        const om::Fighter& other = fight.fighter(1);
        auto find = [&](int id) -> const om::Explod* {
            for (const om::Explod& e : f.explods)
                if (e.id == id) return &e;
            return nullptr;
        };
        double startX = f.x;
        f.changeState(9100, 0);
        fight.step(0, 0);
        const om::Explod* moving = find(7);
        const om::Explod* bound = find(8);
        check(f.explods.size() == 3 && f.vars[1].toInt() == 13, "explods created and counted by NumExplod");
        check(moving && moving->x == startX + 11 && moving->y == -20, "an explod starts at pos and moves by vel");
        check(bound && bound->x == other.x && bound->y == other.y - 50, "postype = p2 places it on player 2");
        fight.step(0, 0);
        bound = find(8);
        check(bound && bound->scaleX == 2 && bound->x == other.x, "modifyexplod, and bindtime keeps it on player 2");
        fight.step(0, 0);
        fight.step(0, 0);
        check(!find(8) && find(7), "removeexplod by id");
        fight.step(0, 0);
        check(!find(7), "removetime");
        int length = kfm.animations.at(0).totalTime();
        int ticks = 5;
        while (find(9) && ticks < 1000) {
            fight.step(0, 0);
            ++ticks;
        }
        check(length > 5 && ticks == length && f.unsupported.empty(), "removetime = -2 waits for the animation to end");
    }

    // Helpers: made by the player, reached through redirects, bound to their parent, destroyed.
    {
        om::Character tester;
        tester.load(testerDef("helpers", "[Statedef 9200]\ntype = S\nphysics = S\nctrl = 0\n"
                                         "[State 9200, make]\ntype = Helper\ntrigger1 = Time = 0\nid = 5\n"
                                         "stateno = 9201\npos = 30,0\n"
                                         "[State 9200, count]\ntype = VarSet\ntrigger1 = 1\nv = 1\n"
                                         "value = NumHelper(5)\n"
                                         "[State 9200, read]\ntype = VarSet\ntrigger1 = 1\nv = 2\n"
                                         "value = helper(5), var(7)\n"
                                         "[State 9200, enemy]\ntype = VarSet\ntrigger1 = 1\nv = 3\n"
                                         "value = enemy, life\n"
                                         "[Statedef 9201]\ntype = S\nphysics = N\nctrl = 0\n"
                                         "[State 9201, own]\ntype = VarSet\ntrigger1 = 1\nv = 7\nvalue = 42\n"
                                         "[State 9201, parent]\ntype = ParentVarSet\ntrigger1 = Time = 0\nv = 9\n"
                                         "value = 77\n"
                                         "[State 9201, root]\ntype = VarSet\ntrigger1 = 1\nv = 8\n"
                                         "value = (root, ID) * 10 + IsHelper(5)\n"
                                         "[State 9201, bind]\ntype = BindToParent\ntrigger1 = 1\npos = 0,-40\n"
                                         "[State 9201, done]\ntype = DestroySelf\ntrigger1 = Time = 5\n"
                                         "[Statedef 9300]\ntype = S\nphysics = S\nctrl = 0\n"
                                         "[State 9300, make]\ntype = Helper\ntrigger1 = Time = 0\nid = 6\n"
                                         "stateno = 200\npostype = p2\npos = 40,0\nfacing = -1\n"),
                    {"data"}, 1);
        om::Match fight(tester, kfm);
        om::Fighter& f = fight.fighter(0);
        f.changeState(9200, 0);
        fight.step(0, 0);
        bool made = fight.entities().size() == 3 && fight.entities()[2]->helper &&
                    fight.entities()[2]->helperId == 5 && fight.entities()[2]->parent == &f &&
                    fight.entities()[2]->x == f.x + 30;
        check(made, "helper made at pos from its parent");
        fight.step(0, 0);
        fight.step(0, 0);
        const om::Fighter& h = *fight.entities()[2];
        check(f.vars[1].toInt() == 1 && f.vars[2].toInt() == 42 && f.vars[3].toInt() == 1000,
              "numhelper, and the helper and enemy redirects");
        check(f.vars[9].toInt() == 77 && h.vars.at(8).toInt() == 11, "parentvarset, and the root redirect");
        check(h.x == f.x && h.y == f.y - 40, "bindtoparent");
        for (int i = 0; i < 4; ++i) fight.step(0, 0);
        check(fight.entities().size() == 2, "destroyself");
        fight.step(0, 0);
        check(f.vars[1].toInt() == 0 && f.vars[2].toInt() == 0 && f.unsupported.empty(),
              "redirect to a destroyed helper gives 0");

        fight.reset();
        f.changeState(9300, 0);
        for (int i = 0; i < 30; ++i) fight.step(0, 0);
        check(fight.fighter(1).life < 1000 && fight.landed[0] == 1, "a helper hits the other player");
    }

    // Projectiles: hitting player 2, cancelling each other by projpriority, leaving the screen.
    {
        const char* fireball = "[Begin Action 9900]\nClsn2Default: 1\n Clsn2[0] = -10,-20, 10, 0\n"
                               "Clsn1Default: 1\n Clsn1[0] = -10,-20, 10, 0\n0,0, 0,0, 5\n0,0, 0,0, 5\n"
                               "[Begin Action 9901]\n0,0, 0,0, 3\n";
        std::string shot = "type = Projectile\ntrigger1 = Time = 0\nprojid = 3\nprojanim = 9900\nprojhitanim = 9901\n"
                           "offset = 20,-50\nattr = S, SP\ndamage = 40\nhitflag = MAF\n";
        std::string states = "[Statedef 9400]\ntype = S\nphysics = S\nctrl = 0\n[State 9400, shot]\n" + shot +
                             "velocity = 6,0\n"
                             "[State 9400, hit]\ntype = VarSet\ntrigger1 = 1\nv = 1\nvalue = ProjHit3 = 1\n"
                             "[State 9400, other id]\ntype = VarSet\ntrigger1 = 1\nv = 2\nvalue = ProjHit4 = 1\n"
                             "[State 9400, time]\ntype = VarSet\ntrigger1 = 1\nv = 3\n"
                             "value = ProjContact = 1, < 100\n"
                             "[Statedef 9401]\ntype = S\nphysics = S\nctrl = 0\n[State 9401, shot]\n" + shot +
                             "velocity = 6,0\nprojpriority = 2\n"
                             "[Statedef 9402]\ntype = S\nphysics = S\nctrl = 0\n[State 9402, shot]\n" + shot +
                             "velocity = -10,0\n";
        om::Character shooter;
        shooter.load(testerDef("projectiles", states.c_str(), fireball), {"data"}, 1);
        om::Match fight(shooter, shooter);
        om::Fighter& f = fight.fighter(0);
        om::Fighter& other = fight.fighter(1);
        auto run = [&](int first, int second, int ticks) {
            fight.reset();
            f.changeState(first, 0);
            if (second >= 0) other.changeState(second, 0);
            for (int i = 0; i < ticks; ++i) fight.step(0, 0);
        };
        run(9400, -1, 40);
        check(other.life == 960 && fight.landed[0] == 1 && f.projectiles.empty(), "a projectile hits, then ends");
        check(f.vars[1].toInt() == 1 && f.vars[2].toInt() == 0 && f.vars[3].toInt() == 1 &&
                  f.trigger("projhittime", {om::Value::of(3)}).toInt() > 0,
              "projhit by projid, projcontact with a time, projhittime");
        run(9400, 9400, 40);
        check(f.life == 1000 && other.life == 1000 && f.projectiles.empty() && other.projectiles.empty(),
              "projectiles of equal priority cancel each other");
        run(9401, 9400, 40);
        check(f.life == 1000 && other.life == 960, "the higher projpriority wins");
        run(9402, -1, 40);
        check(f.projectiles.empty() && other.life == 1000 && f.unsupported.empty(),
              "a projectile leaving the screen is removed");
    }

    // Target controllers, ReversalDef and HitOverride, with a reach of 50 pixels in front.
    {
        const char* reach = "[Begin Action 9902]\nClsn2Default: 1\n Clsn2[0] = -10,-60, 10, 0\n"
                            "Clsn1Default: 1\n Clsn1[0] = 0,-60, 50, 0\n0,0, 0,0, 5\n0,0, 0,0, 5\n";
        const char* states =
            "[Statedef 9500]\ntype = S\nphysics = N\nctrl = 0\nanim = 9902\n"
            "[State 9500, hit]\ntype = HitDef\ntrigger1 = Time = 0\nattr = S, NA\ndamage = 10\npausetime = 0,30\n"
            "[State 9500, vel]\ntype = TargetVelSet\ntrigger1 = MoveHit\nx = -3\ny = -2\n"
            "[State 9500, power]\ntype = TargetPowerAdd\ntrigger1 = MoveHit\npersistent = 0\nvalue = 500\n"
            "[State 9500, combo]\ntype = HitAdd\ntrigger1 = MoveHit\npersistent = 0\nvalue = 2\n"
            "[State 9500, push]\ntype = PlayerPush\ntrigger1 = 1\nvalue = 0\n"
            "[State 9500, bind]\ntype = BindToTarget\ntrigger1 = MoveHit\npos = 10,-30\n"
            "[State 9500, drop]\ntype = TargetDrop\ntrigger1 = Time = 8\n"
            "[Statedef 9600]\ntype = S\nphysics = N\nctrl = 0\nanim = 9902\n"
            "[State 9600, reverse]\ntype = ReversalDef\ntrigger1 = 1\nreversal.attr = SCA, NA, SA\n"
            "p1stateno = 9601\npausetime = 5,5\n"
            "[Statedef 9601]\ntype = S\nphysics = N\nctrl = 0\n"
            "[Statedef 9700]\ntype = S\nphysics = N\nctrl = 0\n"
            "[State 9700, override]\ntype = HitOverride\ntrigger1 = 1\nattr = SCA, NA\nstateno = 9701\n"
            "[Statedef 9701]\ntype = S\nphysics = N\nctrl = 0\n";
        om::Character tester;
        tester.load(testerDef("targets", states, reach), {"data"}, 1);
        om::Match fight(tester, tester);
        om::Fighter& f = fight.fighter(0);
        om::Fighter& other = fight.fighter(1);
        auto start = [&](int second) {
            fight.reset();
            other.x = f.x + 40;
            other.changeState(second, 0);
            f.changeState(9500, 0);
        };
        start(0);
        for (int i = 0; i < 3; ++i) fight.step(0, 0);
        check(other.life == 990 && other.vx == -3 && other.vy == -2 && other.power == 505 && fight.landed[0] == 3,
              "targetvelset, targetpoweradd and hitadd");
        check(f.x == other.x + 10 * other.facing && f.y == other.y - 30, "bindtotarget");
        for (int i = 0; i < 8; ++i) fight.step(0, 0);
        check(!f.target, "targetdrop");
        start(9600);
        fight.step(0, 0);
        check(other.stateNo == 9601 && other.life == 1000 && f.moveReversed && other.target == &f &&
                  other.hitPause == 4,
              "reversaldef turns the attack back");
        start(9700);
        fight.step(0, 0);
        fight.step(0, 0);
        check(other.stateNo == 9701 && other.life == 990 && f.unsupported.empty() && other.unsupported.empty(),
              "hitoverride");
    }

    // AILevel: a character reading it has its own AI; a CPU player's level reaches its helpers.
    {
        const char* states = "[Statedef -1]\n[State -1, ai]\ntype = ChangeState\ntrigger1 = AILevel >= 3\n"
                             "trigger1 = StateNo = 0\nvalue = 9800\n"
                             "[Statedef 9800]\ntype = S\nphysics = S\nctrl = 0\n"
                             "[State 9800, helper]\ntype = Helper\ntrigger1 = Time = 0\nstateno = 9801\n"
                             "[Statedef 9801]\ntype = S\nphysics = N\nctrl = 0\n"
                             "[State 9801, level]\ntype = ParentVarSet\ntrigger1 = 1\nv = 4\nvalue = AILevel\n";
        om::Character smart;
        smart.load(testerDef("ai", states), {"data"}, 1);
        om::Character kfm;
        kfm.load("data/kfm/kfm.def", {"data"}, 1);
        check(smart.hasAI && !kfm.hasAI, "a character reading AILevel has its own AI");
        om::Match fight(smart, smart);
        fight.fighter(1).aiLevel = 5;
        for (int i = 0; i < 3; ++i) fight.step(0, 0);
        check(fight.fighter(0).stateNo == 0 && fight.fighter(1).stateNo == 9800 &&
                  fight.fighter(1).vars.at(4).toInt() == 5,
              "the CNS AI runs only for the CPU, and its helpers see its level");
    }

    // Saved options: read back as written, the rest of openmugen.cfg kept, bad values clamped.
    {
        // Written with \r\n line ends, as on Windows, which saving turns into \n.
        std::filesystem::path config = std::filesystem::temp_directory_path() / "options.cfg";
        std::ofstream(config, std::ios::binary) << "; my install\r\nmugen = \"/games/mugen\"\r\n"
                                                   "[Options]\r\nvolume = 10\r\n[Other]\r\nkeep = 1\r\n";
        om::Settings saved;
        om::loadOptions(saved, config);
        check(saved.volume == 10 && saved.rounds == 2, "options load, missing ones keep their default");
        saved.difficulty = 7;
        saved.roundSeconds = 0;
        saved.keys[1][4] = "Keypad 7";
        saved.keys[0][10] = ";";
        om::saveOptions(saved, config);
        om::Settings loaded;
        loaded.volume = 55;
        om::loadOptions(loaded, config);
        std::string text = om::readFile(config);
        check(loaded.difficulty == 7 && loaded.roundSeconds == 0 && loaded.volume == 10 &&
                  loaded.keys[1][4] == "Keypad 7" && loaded.keys[0][10] == ";" && loaded.keys[0][0].empty(),
              "options and keys saved and loaded");
        bool kept = text.find("; my install\nmugen = \"/games/mugen\"\n") == 0 &&
                    text.find("[Other]\nkeep = 1") != std::string::npos;
        check(kept && text.find("[Options]") == text.rfind("[Options]"),
              "saving keeps the rest of the file");
        std::filesystem::path sized = sample("roster.cfg", "");
        saved.selectColumns = 8;
        saved.selectRows = 4;
        om::saveOptions(saved, sized);
        om::Settings grid;
        om::loadOptions(grid, sized);
        check(grid.selectColumns == 8 && grid.selectRows == 4, "the roster size is saved and loaded");
        om::SelectGrid motif;
        om::SelectGrid same = om::resizeGrid(motif, 0, 0, 320);
        om::SelectGrid big = om::resizeGrid(motif, 12, 6, 320);
        check(same.columns == 5 && same.rows == 2 && same.x == 90 && same.scale == 1,
              "the motif's roster grid by default");
        check(big.columns == 12 && big.rows == 6 && big.x >= 0 && big.x + 12 * big.cellW + 11 * big.gap <= 320 &&
                  big.y + 6 * big.cellH + 5 * big.gap <= 170 + 56 + 0.001,
              "a bigger roster grid shrinks to fit");
        om::Settings wild;
        om::loadOptions(wild, sample("wild.cfg", "[options]\ndifficulty = 40\nrounds = -2\n"));
        check(wild.difficulty == 8 && wild.rounds == 1, "options out of range are clamped");
    }

    // Simul: a partner per team, opponents by distance, a team loses when all its players are down.
    {
        const char* states = "[Statedef 9900]\ntype = S\nphysics = S\nctrl = 0\n"
                             "[State 9900, count]\ntype = VarSet\ntrigger1 = 1\nv = 1\n"
                             "value = NumPartner * 10 + NumEnemy\n"
                             "[State 9900, partner]\ntype = VarSet\ntrigger1 = 1\nv = 2\nvalue = partner, ID\n"
                             "[State 9900, second enemy]\ntype = VarSet\ntrigger1 = 1\nv = 3\nvalue = enemy(1), ID\n";
        om::Character team;
        team.load(testerDef("simul", states), {"data"}, 1);
        om::Match fight(team, team);
        fight.addPartner(team, 0);
        fight.addPartner(team, 1);
        om::Fighter& p1 = fight.fighter(0);
        om::Fighter* p3 = fight.partner(0);
        om::Fighter* p4 = fight.partner(1);
        check(fight.players() == 4 && p3 && p4 && p3->side == 0 && p4->side == 1 && p3->playerId == 3 &&
                  p4->playerId == 4 && p3->x < p1.x && p4->x > fight.fighter(1).x,
              "partners join behind their leaders");
        p1.changeState(9900, 0);
        fight.step(0, 0);
        check(p1.vars[1].toInt() == 12 && p1.vars[2].toInt() == 3 && p1.vars[3].toInt() == 4,
              "numpartner, numenemy, partner and enemy(n) redirects");
        check(p3->opponent == &fight.fighter(1) && p4->opponent == &p1, "each player faces the nearest enemy");
        fight.fighter(1).life = 0;
        for (int i = 0; i < 3; ++i) fight.step(0, 0);
        check(fight.winner < 0 && p1.opponent == p4 && p3->opponent == p4,
              "a team with a player standing goes on, facing the one left");
        p4->life = 0;
        fight.step(0, 0);
        check(fight.winner == 0, "a team loses when all its players are down");
        fight.reset();
        check(fight.players() == 4 && fight.entities().size() == 4 && fight.partner(1)->life == 1000,
              "a new round brings every player back");
        fight.timeLimit = 2;
        fight.reset();
        p1.life = 100;
        fight.partner(0)->life = 1000;
        fight.fighter(1).life = 600;
        fight.partner(1)->life = 600;
        for (int i = 0; i < 3; ++i) fight.step(0, 0);
        check(fight.winner == 1, "time over goes to the team with more life in all");
    }

    // PNG: every color type and depth MUGEN content uses, all filters, stored, fixed and dynamic Huffman
    // blocks and Adam7 interlacing; tests/png holds the files, made with Python's zlib.
    {
        auto png = [](const char* name) { return om::decodePng(om::readFile(std::string("tests/png/") + name)); };
        auto every = [](int w, int h, auto test) {
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                    if (!test(x, y)) return false;
            return true;
        };
        auto argb = [](int a, int r, int g, int b) {
            return static_cast<uint32_t>(a) << 24 | static_cast<uint32_t>(r) << 16 | g << 8 | b;
        };
        om::PngImage i8 = png("indexed8.png");
        check(i8.indexed && i8.width == 37 && i8.height == 23 && i8.palette.size() == 16 &&
                  i8.palette[0] == argb(0, 0, 255, 0) && i8.palette[1] == argb(128, 16, 239, 1) &&
                  every(37, 23, [&](int x, int y) { return i8.indices[y * 37 + x] == (x * 3 + y * 5) % 16; }),
              "PNG: 8-bit palette with tRNS");
        om::PngImage i4 = png("indexed4.png");
        check(i4.indexed && every(13, 9, [&](int x, int y) { return i4.indices[y * 13 + x] == (x + y) % 16; }),
              "PNG: 4-bit palette, stored blocks");
        om::PngImage g16 = png("gray16.png");
        check(!g16.indexed && every(11, 7, [&](int x, int y) {
                  int v = ((x * 5000 + y * 300) % 65536) >> 8;
                  return g16.rgba[y * 11 + x] == argb(255, v, v, v);
              }),
              "PNG: 16-bit gray, fixed Huffman");
        om::PngImage rgb = png("rgb.png");
        check(every(19, 17, [&](int x, int y) {
                  return rgb.rgba[y * 19 + x] == argb(255, x * 13 % 256, y * 15 % 256, (x * y) % 256);
              }),
              "PNG: RGB with every filter");
        om::PngImage rgba = png("rgba.png");
        check(every(33, 21, [&](int x, int y) {
                  return rgba.rgba[y * 33 + x] == argb(x * 40 % 256, x * 7 % 256, y * 11 % 256, (x + y) % 256);
              }),
              "PNG: RGBA");
        om::PngImage laced = png("interlaced.png");
        check(laced.width == 21 && every(21, 19, [&](int x, int y) {
                  return laced.rgba[y * 21 + x] == argb(255, x * 7 % 256, y * 11 % 256, (x + y) % 256);
              }),
              "PNG: Adam7 interlacing");
        std::string broken = om::readFile("tests/png/rgba.png");
        broken.resize(broken.size() - 40);
        bool threw = false;
        try {
            om::decodePng(broken);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        check(threw, "PNG: a cut file is an error, not a crash");
        std::string zeroDepth = om::readFile("tests/png/indexed8.png");
        zeroDepth[24] = 0;  // IHDR bit depth
        threw = false;
        try {
            om::decodePng(zeroDepth);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        check(threw, "PNG: a bit depth of 0 is an error");

        om::SpriteFile sff;
        sff.load("tests/png/png_sprites.sff");
        const om::Sprite* s8 = sff.find(0, 0);
        const om::Sprite* s32 = sff.find(0, 1);
        check(s8 && !s8->truecolor() && s8->width == 6 && s8->palette && s8->pixels[1 * 6 + 2] == 3 &&
                  (*s8->palette)[3] == argb(255, 48, 207, 3) && s8->axisX == 1 && s8->axisY == 2,
              "SFF v2: a PNG8 sprite keeps its indices and uses the SFF palette");
        check(s32 && s32->truecolor() && s32->width == 5 && s32->height == 3 &&
                  s32->rgba[2 * 5 + 4] == argb(200, 200, 200, 7),
              "SFF v2: a PNG32 sprite has its own colors");
    }

    // Stage zoom: read from [Camera], out as the players part, in as they meet, 1 without it.
    {
        om::Stage stage;
        stage.load(sample("zoom.def", "[Camera]\nboundleft = -160\nboundright = 160\nzoomin = 1.5\nzoomout = 0.5\n"));
        om::Character kfm;
        kfm.load("data/kfm/kfm.def", {"data"}, 1);
        om::Match fight(kfm, kfm, stage.bounds);
        auto place = [&](double left, double right, int ticks) {
            for (int i = 0; i < ticks; ++i) {
                fight.fighter(0).x = left;
                fight.fighter(1).x = right;
                fight.step(0, 0);
            }
        };
        place(-250, 250, 1);
        check(std::fabs(fight.zoom - 160.0 / 310) < 0.001 && fight.fighter(0).x == -250,
              "the camera zooms out at once");
        place(-20, 20, 1);
        check(fight.zoom < 0.54, "and back in gradually");
        place(-20, 20, 120);
        check(fight.zoom == 1.5, "up to zoomin");
        place(-900, 900, 1);
        check(fight.zoom == 0.5 && fight.fighter(0).x > -320 && fight.fighter(1).x < 320,
              "zoomout limits how far the players part");
        om::Match plain(kfm, kfm);
        plain.fighter(0).x = -900;
        plain.step(0, 0);
        check(plain.zoom == 1 && plain.fighter(0).x > -360, "no zoom by default");
    }

    // HD characters: Kung Fu Man with localcoord 640,480 is a half-size Kung Fu Man, going through the same
    // states with every position halved, its hits pushing at half the speed.
    {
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
            same = same && a.stateNo == b.stateNo && std::fabs((a.x - big.bounds.startLeft) * 0.5 -
                                                               (b.x - half.bounds.startLeft)) < 1e-6 &&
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

    // HD stages: the same dojo declared in 640x480 pixels is half the size in the world.
    {
        om::Stage plain, hd;
        plain.load("data/stages/dojo.def");
        std::string text = om::readFile("data/stages/dojo.def");
        size_t info = om::lower(text).find("[stageinfo]");
        text.insert(text.find('\n', info) + 1, "localcoord = 640,480\n");
        std::filesystem::path copy = std::filesystem::absolute("data/stages") / "dojo_hd_test.def";
        std::ofstream(copy, std::ios::binary) << text;
        hd.load(copy);
        std::filesystem::remove(copy);
        bool layers = hd.layers.size() == plain.layers.size();
        for (size_t i = 0; layers && i < hd.layers.size(); ++i)
            layers = hd.layers[i].scale == 0.5 && hd.layers[i].startX == plain.layers[i].startX * 0.5 &&
                     hd.layers[i].startY == plain.layers[i].startY * 0.5;
        check(hd.unit == 0.5 && plain.unit == 1 && hd.ground == plain.ground * 0.5 &&
                  hd.bounds.left == plain.bounds.left * 0.5 && hd.bounds.startRight == plain.bounds.startRight * 0.5 &&
                  layers && !hd.layers.empty(),
              "a 640x480 stage is scaled to the world");
    }

    // Storyboards: Kung Fu Man's intro, scenes carrying clearcolor and layerall.pos, fades, skipping.
    {
        om::Character kfm;
        kfm.load("data/kfm/kfm.def", {"data"}, 1);
        check(kfm.intro.filename() == "intro.def" && kfm.ending.filename() == "ending.def",
              "[Arcade] names the storyboards");
        om::Storyboard intro;
        intro.load(kfm.intro);
        const auto& scenes = intro.scenes;
        check(scenes.size() == 5 && scenes[1].clearColor == std::array<int, 3>{255, 255, 255} &&
                  scenes[4].layers.size() == 3 && scenes[4].layers[1].x == 160 + 53 &&
                  scenes[4].layers[1].y == 85 && scenes[4].endTime == 600 && intro.sprites.find(40, 0),
              "storyboard scenes, layers and sprites load, clearcolor and layerall.pos carry over");
        om::StoryPlayer player(intro);
        std::array<int, 3> color{};
        int start = player.fade(color);
        bool black = color == std::array<int, 3>{0, 0, 0};
        for (int i = 0; i < 60; ++i) player.step(false);
        int clear = player.fade(color);
        for (int i = 0; i < 239; ++i) player.step(false);
        int late = player.fade(color);
        bool white = color == std::array<int, 3>{255, 255, 255};
        player.step(false);
        check(start == 255 && black && clear == 0 && late == 255 && white && player.sceneNumber() == 1 &&
                  player.tick() == 0,
              "storyboard fades in from black, out to white, then the next scene");
        player.step(true);
        check(player.finished(), "a storyboard can be skipped");
    }

    // Music: a quarter second of a 440 Hz tone at 22050 Hz, as WAV, MP3 and Ogg Vorbis, comes out as 44.1 kHz
    // stereo of the same length and pitch.
    {
        for (const char* name : {"tone.wav", "tone.mp3", "tone.ogg"}) {
            bool ok = false;
            try {
                om::Music m = om::loadMusic(std::filesystem::path("tests/music") / name);
                int crossings = 0;  // over the middle tenth of a second, away from any encoder padding: 88
                size_t middle = m.frames() / 2;
                for (size_t f = middle - 2204; f < middle + 2205 && f < m.frames(); ++f)
                    crossings += (m.samples[(f - 1) * 2] < 0) != (m.samples[f * 2] < 0);
                double seconds = m.frames() / 44100.0;
                ok = seconds > 0.22 && seconds < 0.32 && crossings >= 86 && crossings <= 90 && m.loopStart == 0 &&
                     m.loopEnd == m.frames() && m.samples[0] == m.samples[1];
                if (!ok) std::printf("     %s: %.3f s, %d crossings\n", name, seconds, crossings);
            } catch (const std::exception& e) {
                std::printf("     %s: %s\n", name, e.what());
            }
            check(ok, (std::string("music decodes ") + name).c_str());
        }
        om::Music looped = om::loadMusic("tests/music/tone.wav", 1000, 4000);
        check(looped.loopStart == 2000 && looped.loopEnd == 8000, "music loop points follow the sample rate");
        auto fails = [](const std::string& bytes) {
            try {
                om::decodeMusic(bytes);
            } catch (const std::exception&) {
                return true;
            }
            return false;
        };
        std::string wav = om::readFile("tests/music/tone.wav");
        check(fails("") && fails("not music") && fails(wav.substr(0, 30)) && fails("OggS" + std::string(60, 'x')) &&
                  fails("ID3" + std::string(60, '\0')),
              "broken music files are refused");
        std::filesystem::path dir = std::filesystem::temp_directory_path() / "om_music_test";
        std::filesystem::create_directories(dir / "stages");
        std::filesystem::create_directories(dir / "sound");
        std::filesystem::copy_file("tests/music/tone.ogg", dir / "sound" / "Theme.ogg",
                                   std::filesystem::copy_options::overwrite_existing);
        std::ofstream(dir / "stages" / "s.def", std::ios::binary)
            << "[Info]\nname = s\n[Music]\nbgmusic = sound/theme.ogg\nbgvolume = -51\nbgmloopstart = 100\n";
        om::Stage stage;
        stage.load(dir / "stages" / "s.def");
        std::filesystem::path theme = dir / "sound" / "Theme.ogg";
        bool found = !stage.music.file.empty() && std::filesystem::equivalent(stage.music.file, theme);
        check(found && std::fabs(stage.music.volume - 0.8) < 1e-9 &&
                  stage.music.loopStart == 100 && stage.music.loopEnd == -1 && stage.music.loop,
              "stage music is found in the MUGEN folder, case aside");
        std::ofstream(dir / "story.def", std::ios::binary)
            << "[SceneDef]\n[Scene 0]\nbgm = sound/theme.ogg\nbgm.loop = 1\nend.time = 5\n[Scene 1]\nend.time = 5\n"
               "[Scene 2]\nbgm =\nend.time = 5\n";
        om::Storyboard story;
        story.load(dir / "story.def");
        check(story.scenes.size() == 3 && story.scenes[0].music.loop && !story.scenes[0].music.file.empty() &&
                  story.scenes[1].music == story.scenes[0].music && story.scenes[2].music.file.empty(),
              "storyboard music carries over until a scene changes it");
        std::filesystem::remove_all(dir);
    }

#ifdef OM_LUA
    // States written in Lua: triggers, controllers, their own statedef, and errors that don't stop the match.
    {
        std::string def = om::readFile(testerDef("lua", ""));
        def.insert(def.find("[Files]") + 7, "\nlua = " + sample("moves.lua", R"lua(
            function state_m2(self)
                if self:stateno() == 0 and self:time() == 0 then self:changeState{ value = 9500 } end
            end
            statedef_9500 = { type = "S", physics = "N", ctrl = 0 }
            function state_9500(self)
                if self:time() == 0 then
                    self:varSet{ v = 1, value = 7 }
                    self:posAdd{ x = 10 }
                    self:velSet{ x = "1 + var(1)" }
                end
                if self:var(1) == 7 and self:statetype() == "S" then self:varSet{ v = 2, value = 1 } end
                if self:time() == 2 then
                    self:changeState{ value = 9501 }
                    self:varSet{ v = 3, value = 1 }
                end
            end
            statedef_9501 = { type = "S" }
            function state_9501(self)
                if dofile or load or io or os then self:varSet{ v = 4, value = 1 } end
                while true do end
            end
        )lua").generic_string());
        om::Character scripted;
        scripted.load(sample("lua.def", def.c_str()), {"data"}, 1);
        om::Match fight(scripted, scripted);
        om::Fighter& p1 = fight.fighter(0);
        double start = p1.x;
        fight.step(0, 0);
        check(p1.stateNo == 9500 && p1.vars[1].toInt() == 7 && p1.x > start && p1.vx == 8, "a Lua state runs");
        for (int i = 0; i < 4; ++i) fight.step(0, 0);
        check(p1.stateNo == 9501 && p1.vars[2].toInt() == 1 && p1.vars[3].toInt() == 0,
              "leaving a Lua state ends it");
        check(p1.vars[4].toInt() == 0 && !p1.unsupported.empty(), "scripts are sandboxed and cannot hang");
    }
#endif

    std::printf("%d failure(s)\n", failures);
    return failures ? 1 : 0;
}
