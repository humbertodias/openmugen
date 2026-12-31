// SPDX-License-Identifier: MIT

#pragma once

#include <set>
#include <string>

#include <mugen/game/expr.hpp>

namespace om {

// The triggers Fighter::trigger answers, by their compiled name in lower case: "vel.x", "gethitvar.fall.yvel".
// A trigger added to Fighter::trigger goes here too; the triggers_known test fails when the list names one
// that Fighter::trigger doesn't answer.
const std::set<std::string>& fighterTriggers();
// Those, and the ones Expr::eval answers itself (abs, const, ifelse...).
bool knownTrigger(const std::string& name);

// Adds "trigger <name>" to out for each trigger in the expression that is not known, so that loading a CNS
// reports them at once instead of when they are first evaluated.
void reportUnknownTriggers(const Expr& expr, std::set<std::string>& out);

}
