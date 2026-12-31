// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "controllers.hpp"

namespace om {

const std::set<std::string>& knownControllers() {
    static const std::set<std::string> known = {
        "afterimage",     "afterimagetime", "allpalfx",     "angleadd",     "angledraw",      "anglemul",
        "angleset",       "assertspecial",  "attackmulset", "bgpalfx",      "bindtoparent",   "bindtoroot",
        "bindtotarget",   "changeanim",     "changeanim2",  "changestate",  "ctrlset",        "defencemulset",
        "destroyself",    "envcolor",       "envshake",     "explod",       "explodbindtime", "fallenvshake",
        "forcefeedback",  "helper",         "hitadd",       "hitby",        "hitdef",         "hitfalldamage",
        "hitfallset",     "hitfallvel",     "hitoverride",  "hitvelset",    "lifeadd",        "lifeset",
        "makedust",       "modifyexplod",   "nothitby",     "null",         "offset",         "palfx",
        "parentvaradd",   "parentvarset",   "pause",        "playerpush",   "playsnd",        "posadd",
        "posfreeze",      "posset",         "poweradd",     "powerset",     "projectile",     "removeexplod",
        "reversaldef",    "screenbound",    "selfstate",    "sndpan",       "sprpriority",    "statetypeset",
        "stopsnd",        "superpause",     "targetbind",   "targetdrop",   "targetfacing",   "targetlifeadd",
        "targetpoweradd", "targetstate",    "targetveladd", "targetvelset", "trans",          "turn",
        "varadd",         "varrandom",      "varrangeset",  "varset",       "veladd",         "velmul",
        "velset",         "victoryquote",   "width"};
    return known;
}

bool knownController(const std::string& type) { return knownControllers().count(type) != 0; }

}
