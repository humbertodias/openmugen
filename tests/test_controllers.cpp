// SPDX-License-Identifier: MIT

#include <cstdio>
#include <string>

#include <mugen/game/character.hpp>
#include <mugen/game/controllers.hpp>
#include <mugen/game/match.hpp>
#include <mugen/game/triggers.hpp>
#include "harness.hpp"

// The simple controllers, from a state added to Kung Fu Man.
OM_TEST(controllers) {
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    std::filesystem::path def =
        testerDef("controllers",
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
              f.offsetX == 5 && f.offsetY == -3 && fight.events.envColor.time == 10 && fight.events.envColor.under,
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
OM_TEST(explods) {
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    om::Character tester;
    tester.load(testerDef("explods",
                          "[Statedef 9100]\ntype = S\nphysics = S\nctrl = 0\n"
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
OM_TEST(helpers) {
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    om::Character tester;
    tester.load(testerDef("helpers",
                          "[Statedef 9200]\ntype = S\nphysics = S\nctrl = 0\n"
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
    bool made = fight.entities().size() == 3 && fight.entities()[2]->helper && fight.entities()[2]->helperId == 5 &&
                fight.entities()[2]->parent == &f && fight.entities()[2]->x == f.x + 30;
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
OM_TEST(projectiles) {
    const char* fireball =
        "[Begin Action 9900]\nClsn2Default: 1\n Clsn2[0] = -10,-20, 10, 0\n"
        "Clsn1Default: 1\n Clsn1[0] = -10,-20, 10, 0\n0,0, 0,0, 5\n0,0, 0,0, 5\n"
        "[Begin Action 9901]\n0,0, 0,0, 3\n";
    std::string shot =
        "type = Projectile\ntrigger1 = Time = 0\nprojid = 3\nprojanim = 9900\nprojhitanim = 9901\n"
        "offset = 20,-50\nattr = S, SP\ndamage = 40\nhitflag = MAF\n";
    std::string states = "[Statedef 9400]\ntype = S\nphysics = S\nctrl = 0\n[State 9400, shot]\n" + shot +
                         "velocity = 6,0\n"
                         "[State 9400, hit]\ntype = VarSet\ntrigger1 = 1\nv = 1\nvalue = ProjHit3 = 1\n"
                         "[State 9400, other id]\ntype = VarSet\ntrigger1 = 1\nv = 2\nvalue = ProjHit4 = 1\n"
                         "[State 9400, time]\ntype = VarSet\ntrigger1 = 1\nv = 3\n"
                         "value = ProjContact = 1, < 100\n"
                         "[Statedef 9401]\ntype = S\nphysics = S\nctrl = 0\n[State 9401, shot]\n" +
                         shot +
                         "velocity = 6,0\nprojpriority = 2\n"
                         "[Statedef 9402]\ntype = S\nphysics = S\nctrl = 0\n[State 9402, shot]\n" +
                         shot + "velocity = -10,0\n";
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
OM_TEST(targets) {
    const char* reach =
        "[Begin Action 9902]\nClsn2Default: 1\n Clsn2[0] = -10,-60, 10, 0\n"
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
    check(other.stateNo == 9601 && other.life == 1000 && f.moveReversed && other.target == &f && other.hitPause == 4,
          "reversaldef turns the attack back");
    start(9700);
    fight.step(0, 0);
    fight.step(0, 0);
    check(other.stateNo == 9701 && other.life == 990 && f.unsupported.empty() && other.unsupported.empty(),
          "hitoverride");
}

// AILevel: a character reading it has its own AI; a CPU player's level reaches its helpers.
OM_TEST(ai) {
    const char* states =
        "[Statedef -1]\n[State -1, ai]\ntype = ChangeState\ntrigger1 = AILevel >= 3\n"
        "trigger1 = StateNo = 0\nvalue = 9800\n"
        "[Statedef 9800]\ntype = S\nphysics = S\nctrl = 0\n"
        "[State 9800, helper]\ntype = Helper\ntrigger1 = Time = 0\nstateno = 9801\n"
        "[Statedef 9801]\ntype = S\nphysics = N\nctrl = 0\n"
        "[State 9801, level]\ntype = ParentVarSet\ntrigger1 = 1\nv = 4\nvalue = AILevel\n";
    om::Character smart;
    smart.load(testerDef("ai", states), {"data"}, 1);
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    check(smart.hasAI && !kfm.hasAI, "a character reading AILevel has its own AI");
    om::Match fight(smart, smart);
    fight.fighter(1).aiLevel = 5;
    for (int i = 0; i < 3; ++i) fight.step(0, 0);
    check(fight.fighter(0).stateNo == 0 && fight.fighter(1).stateNo == 9800 && fight.fighter(1).vars.at(4).toInt() == 5,
          "the CNS AI runs only for the CPU, and its helpers see its level");
}

// Simul: a partner per team, opponents by distance, a team loses when all its players are down.
OM_TEST(simul) {
    const char* states =
        "[Statedef 9900]\ntype = S\nphysics = S\nctrl = 0\n"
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

// The list of known controllers matches Fighter::execute, and the CNS's other controllers are known on load.
OM_TEST(controllers_known) {
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    // One state per listed controller, each run once in a match of its own.
    std::string cns;
    int number = 9000;
    for (const auto& [type, kind] : om::controllerTypes()) {
        cns += "[Statedef " + std::to_string(number) + "]\ntype = S\nphysics = N\n";
        cns += "[State " + std::to_string(number++) + ", c]\ntype = " + type + "\ntrigger1 = 1\n";
    }
    om::Character every;
    every.load(testerDef("every", cns.c_str()), {"data"}, 1);
    std::string missed;
    number = 9000;
    for (const auto& [type, kind] : om::controllerTypes()) {
        om::Match fight(every, kfm);
        fight.fighter(0).changeState(number++, 0);
        fight.step(0, 0);
        if (fight.fighter(0).unsupported.count("controller " + type)) missed += " " + type;
    }
    if (!missed.empty()) std::printf("     listed but not run by execute:%s\n", missed.c_str());
    check(missed.empty() && om::controllerTypes().size() > 70, "every listed controller is run by execute");

    om::Character tester;
    tester.load(testerDef("unknown",
                          "[Statedef 9950]\ntype = S\n"
                          "[State 9950, made up]\ntype = MadeUp\ntrigger1 = 1\n"
                          "[State 9950, nothing]\ntype = Null\ntrigger1 = 1\n"),
                {"data"}, 1);
    check(tester.problems.count("controller madeup") && !tester.problems.count("controller null"),
          "an unknown controller is reported when the CNS loads");
    om::Match fight(tester, kfm);
    check(fight.fighter(0).unsupported.count("controller madeup") && fight.fighter(1).unsupported.empty(),
          "and listed as unsupported before its state runs");
}

// The list of known triggers matches Fighter::trigger, and the CNS's other triggers are reported on load.
OM_TEST(triggers_known) {
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    om::Match fight(kfm, kfm);
    om::Fighter& p1 = fight.fighter(0);
    std::string missed;
    for (const std::string& name : om::fighterTriggers()) {
        om::Expr call;
        call.kind = om::Expr::Kind::Call;
        call.op = name;
        call.eval(p1);
        if (p1.unsupported.count("trigger " + name)) missed += " " + name;
    }
    if (!missed.empty()) std::printf("     listed but not answered by Fighter::trigger:%s\n", missed.c_str());
    check(missed.empty() && om::fighterTriggers().size() > 70, "every listed trigger is answered");

    om::Character tester;
    tester.load(testerDef("triggers",
                          "[Statedef 9950]\ntype = S\n"
                          "[State 9950, unknown]\ntype = Null\ntriggerall = time >= 0\n"
                          "trigger1 = gametime > 10 && parent, madeup = 2\n"
                          "[State 9950, known]\ntype = Null\ntrigger1 = abs(vel x) > 1 && var(3) = 0\n"),
                {"data"}, 1);
    check(tester.problems.count("trigger gametime") && tester.problems.count("trigger madeup"),
          "an unknown trigger is reported when the CNS loads, redirected or not");
    check(!tester.problems.count("trigger abs") && !tester.problems.count("trigger vel.x") &&
              !tester.problems.count("trigger var") && !tester.problems.count("trigger time"),
          "known triggers are not");

    // Where: the line, and the column of the trigger in its expression or of the controller's type.
    std::vector<om::Diagnostic> found = om::checkStates(
        "[Statedef 1]\ntype = S\n[State 1, a]\ntype = Null\ntrigger1 = time > 1 && gametime\n"
        "[State 1, b]\n  type = madeup\n  trigger1 = 1\n",
        "x.cns");
    for (const om::Diagnostic& d : found) std::printf("     %s\n", om::formatDiagnostic(d).c_str());
    check(found.size() == 2 && found[0].place.line == 5 && found[0].place.column == 24 &&
              found[0].message == "unknown trigger 'gametime'" && found[1].place.line == 7 &&
              found[1].place.column == 10 && found[1].message == "unknown controller 'madeup'",
          "checkStates says where each problem is");
    check(kfm.diagnostics.empty(), "and Kung Fu Man has none");
}

OM_TEST(inspect) {
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    std::filesystem::path def = testerDef("inspect",
                                          "[Statedef 9000]\ntype = S\nphysics = S\nctrl = 0\n"
                                          "[State 9000, 1]\ntype = VarSet\ntrigger1 = 0\ntrigger2 = Time = 0\n"
                                          "v = 3\nvalue = 5\n"
                                          "[State 9000, 2]\ntype = VarSet\ntrigger1 = Time = 0\nfv = 1\nvalue = 1.5\n"
                                          "[State 9000, 3]\ntype = Null\ntrigger1 = Time = 5\n"
                                          "[State 9000, 4]\ntype = ChangeState\ntrigger1 = Time = 1\nvalue = 0\n");
    om::Character tester;
    tester.load(def, {"data"}, 1);
    om::Match fight(tester, kfm);
    std::vector<std::pair<const om::Fighter*, om::Inspection>> seen;
    fight.inspector = [&](const om::Fighter& f, const om::Inspection& inspection) { seen.push_back({&f, inspection}); };
    om::Fighter& f = fight.fighter(0);
    f.changeState(9000, 0);

    fight.step(0, 0);
    check(seen.size() == 2 && seen[0].first == &f && seen[1].first == &fight.fighter(1) && !f.inspection,
          "each player, once a tick, and nothing left set");
    const om::Inspection& first = seen[0].second;
    std::vector<om::ControllerRun> mine;
    for (const om::ControllerRun& run : first.ran)
        if (run.state == 9000) mine.push_back(run);
    std::printf("%s", om::formatInspection(first).c_str());
    check(first.state == 9000 && first.time == 1 && mine.size() == 2 && mine[0].type == "varset" &&
              mine[0].trigger == 2 && mine[0].place.line == 6 && mine[0].place.column == 8 &&
              mine[0].file.filename() == "inspect.cns" && mine[1].trigger == 1 && mine[1].place.line == 12,
          "the controllers that ran, where they are and which trigger held; not those whose triggers didn't");
    check(first.changes.size() == 2 && first.changes[0].kind == "var" && first.changes[0].index == 3 &&
              first.changes[0].after.toInt() == 5 && first.changes[1].kind == "fvar" && first.changes[1].after.v == 1.5,
          "the variables the tick changed");
    std::string text = om::formatInspection(first);
    check(text.find("inspect.cns:6:8: varset (trigger2, statedef 9000)") != std::string::npos &&
              text.find("var(3) 0 -> 5") != std::string::npos && text.find("fvar(1) 0 -> 1.5") != std::string::npos,
          "as a log writes it");

    seen.clear();
    fight.step(0, 0);
    const om::Inspection& second = seen[0].second;
    check(second.state == 0 && second.previousState == 9000 && second.changes.empty(),
          "the next tick: ChangeState to 0, no variable changed");
    bool left = false, inZero = false;
    for (const om::ControllerRun& run : second.ran) {
        left = left || (run.state == 9000 && run.type == "changestate");
        inZero = inZero || (left && run.state == 0);
    }
    check(left && inZero, "and the new state's controllers run the same tick, after it");
    fight.inspector = nullptr;
    fight.step(0, 0);
    check(seen.size() == 2, "nothing once the inspector is unset");
}

OM_TEST(required_parameters) {
    // As M.U.G.E.N's state controller reference lists them: each missing one is said at the controller's type.
    std::vector<om::Diagnostic> found = om::checkStates(
        "[Statedef 1]\ntype = S\n"
        "[State 1, a]\ntype = ChangeState\ntrigger1 = 1\n"                     // 4: no value
        "[State 1, b]\ntype = ChangeState\ntrigger1 = 1\nvalue = 0\n"
        "[State 1, c]\ntype = VarSet\ntrigger1 = 1\nv = 1\n"                  // 11: no value
        "[State 1, d]\ntype = VarSet\ntrigger1 = 1\nvar(1) = 3\n"             // the other syntax
        "[State 1, e]\ntype = VarSet\ntrigger1 = 1\nfv = 1\nvalue = 2.5\n"
        "[State 1, f]\ntype = SndPan\ntrigger1 = 1\nchannel = 0\n"            // 24: no pan or abspan
        "[State 1, g]\ntype = HitBy\ntrigger1 = 1\nvalue2 = SCA\n"
        "[State 1, h]\ntype = AfterImageTime\ntrigger1 = 1\n"                  // 32: no time or value
        "[State 1, i]\ntype = Explod\ntrigger1 = 1\nanim = F60\n"
        "[State 1, j]\ntype = HitDef\ntrigger1 = 1\ndamage = 10\n"            // 39: no attr
        "[State 1, k]\ntype = Null\ntrigger1 = 1\n"
        "[State 1, l]\ntype = VelSet\ntrigger1 = 1\n",
        "x.cns");
    for (const om::Diagnostic& d : found) std::printf("     %s\n", om::formatDiagnostic(d).c_str());
    std::vector<std::pair<int, std::string>> expected = {
        {4, "changestate without value, which it requires"},
        {11, "varset without value, which it requires"},
        {24, "sndpan without pan or abspan, which it requires"},
        {32, "afterimagetime without time or value, which it requires"},
        {39, "hitdef without attr, which it requires"},
    };
    bool same = found.size() == expected.size();
    for (size_t i = 0; same && i < found.size(); ++i)
        same = found[i].place.line == expected[i].first && found[i].message == expected[i].second &&
               found[i].severity == om::Diagnostic::Severity::Warning;
    check(same, "a controller without a parameter it requires is reported, at its type");
}

OM_TEST(air_physics_lands_a_hit_state) {
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    om::Character tester;
    tester.load(testerDef("landing", "[Statedef 9900]\ntype = A\nmovetype = H\nphysics = A\n"), {"data"}, 1);
    om::Match fight(tester, kfm);
    om::Fighter& f = fight.fighter(0);
    f.changeState(9900, 0);
    f.y = -1;
    f.vy = 5;
    fight.step(0, 0);
    check(f.stateNo == 52 && f.y == 0, "lands in state 52");
}

OM_TEST(size_scales_hit_boxes) {
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    om::Match fight(kfm, kfm);
    om::Fighter& f = fight.fighter(0);
    kfm.constants["size.xscale"] = "2";
    kfm.constants["size.yscale"] = "0.5";
    check(f.scaleX() == 2 && f.scaleY() == 0.5, "xscale and yscale");
}

OM_TEST(power_max_comes_from_data) {
    om::Character kfm;
    kfm.load("data/chars/kfm/kfm.def", {"data"}, 1);
    om::Match fight(kfm, kfm);
    kfm.constants["data.power"] = "1500";
    check(fight.fighter(0).powerMax() == 1500, "data.power");
}
