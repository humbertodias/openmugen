// SPDX-License-Identifier: MIT

#include <mugen/game/triggers.hpp>

namespace om {

const std::set<std::string>& fighterTriggers() {
    static const std::set<std::string> known = {"ailevel",
                                                "alive",
                                                "anim",
                                                "animelemno",
                                                "animelemtime",
                                                "animexist",
                                                "animtime",
                                                "backedgebodydist",
                                                "backedgedist",
                                                "canrecover",
                                                "ctrl",
                                                "facing",
                                                "frontedgebodydist",
                                                "frontedgedist",
                                                "fvar",
                                                "hitfall",
                                                "hitover",
                                                "hitshakeover",
                                                "id",
                                                "inguarddist",
                                                "ishelper",
                                                "life",
                                                "lifemax",
                                                "numtarget",
                                                "teammode",
                                                "teamside",
                                                "movecontact",
                                                "moveguarded",
                                                "movehit",
                                                "movereversed",
                                                "movetype",
                                                "numenemy",
                                                "numexplod",
                                                "numhelper",
                                                "numpartner",
                                                "p2bodydist.x",
                                                "p2bodydist.y",
                                                "p2dist.x",
                                                "p2dist.y",
                                                "p2life",
                                                "p2movetype",
                                                "p2stateno",
                                                "p2statetype",
                                                "parentdist.x",
                                                "parentdist.y",
                                                "pos.x",
                                                "pos.y",
                                                "power",
                                                "prevstateno",
                                                "projcontacttime",
                                                "projguardedtime",
                                                "projhittime",
                                                "projtime",
                                                "random",
                                                "rootdist.x",
                                                "rootdist.y",
                                                "roundstate",
                                                "selfanimexist",
                                                "stateno",
                                                "statetime",
                                                "statetype",
                                                "sysvar",
                                                "time",
                                                "var",
                                                "vel.x",
                                                "vel.y",
                                                "gethitvar.airtype",
                                                "gethitvar.animtype",
                                                "gethitvar.chainid",
                                                "gethitvar.ctrltime",
                                                "gethitvar.damage",
                                                "gethitvar.fall",
                                                "gethitvar.fall.damage",
                                                "gethitvar.fall.envshake.phase",
                                                "gethitvar.fall.recover",
                                                "gethitvar.fall.recovertime",
                                                "gethitvar.fall.xvel",
                                                "gethitvar.fall.yvel",
                                                "gethitvar.groundtype",
                                                "gethitvar.guarded",
                                                "gethitvar.hitshaketime",
                                                "gethitvar.hittime",
                                                "gethitvar.isbound",
                                                "gethitvar.slidetime",
                                                "gethitvar.xvel",
                                                "gethitvar.yaccel",
                                                "gethitvar.yvel"};
    return known;
}

bool knownTrigger(const std::string& name) {
    static const std::set<std::string> evaluated = {"abs",       "ceil",      "cond",  "const",      "const240p",
                                                    "const480p", "const720p", "floor", "hitdefattr", "ifelse"};
    return evaluated.count(name) != 0 || fighterTriggers().count(name) != 0;
}

void reportUnknownTriggers(const Expr& expr, std::set<std::string>& out) {
    if (expr.kind == Expr::Kind::Call && !knownTrigger(expr.op)) out.insert("trigger " + expr.op);
    for (const auto& arg : expr.args)
        if (arg) reportUnknownTriggers(*arg, out);
}

}
