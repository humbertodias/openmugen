// SPDX-License-Identifier: MIT

#pragma once

#include <filesystem>
#include <map>
#include <string>
#include <vector>

#include <mugen/formats/text.hpp>
#include <mugen/game/expr.hpp>

namespace om {

// A state controller that ran in a tick, in the order the game ran them.
struct ControllerRun {
    int state = 0;     // the statedef it is in: -3, -2, -1 or the fighter's own
    std::string type;  // as written, in lower case
    std::filesystem::path file;
    Place place;      // its type entry, or its [State] header without one
    int trigger = 0;  // the triggerN group that held, with every triggerall
};

// A var, fvar or sysvar the tick changed: one it didn't have reads 0.
struct VarChange {
    std::string kind;  // var, fvar or sysvar
    int index = 0;
    Value before;
    Value after;
};

// What one fighter did in one tick of a match: its state after it, the controllers that ran and the variables they
// changed. Lua states' controllers are not in ran; their variable changes are in changes.
struct Inspection {
    int state = 0;
    int previousState = 0;
    int time = 0;  // in the state, after the tick
    std::vector<ControllerRun> ran;
    std::vector<VarChange> changes;
};

// The values of a fighter's variables, to find what a tick changed.
struct Variables {
    std::map<int, Value> vars, fvars, sysvars;
};
std::vector<VarChange> changedVariables(const Variables& before, const Variables& after);

// One line for the state, then one for each controller (file:line:column: type, the trigger and the statedef) and
// each variable change ("var(3) 0 -> 1"), indented, for a log.
std::string formatInspection(const Inspection& inspection);

}
