// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <set>
#include <string>

namespace om {

// Whether Fighter::execute runs this state controller type (in lower case). Loading a CNS reports the others
// at once, instead of when their state first runs. A controller added to Fighter::execute goes in the list in
// controllers.cpp too; the controllers_known test fails when the list names one that execute doesn't run.
bool knownController(const std::string& type);
const std::set<std::string>& knownControllers();

}
