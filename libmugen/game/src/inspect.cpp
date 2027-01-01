// SPDX-License-Identifier: MIT

#include <mugen/game/inspect.hpp>

#include <cstdio>

namespace om {

namespace {

std::string text(const Value& value) {
    char buffer[32];
    if (value.integer) std::snprintf(buffer, sizeof buffer, "%.0f", value.v);
    else std::snprintf(buffer, sizeof buffer, "%g", value.v);
    return buffer;
}

bool same(const Value& a, const Value& b) { return a.v == b.v && a.integer == b.integer; }

}

std::vector<VarChange> changedVariables(const Variables& before, const Variables& after) {
    std::vector<VarChange> out;
    auto compare = [&](const char* kind, const std::map<int, Value>& was, const std::map<int, Value>& is, bool real) {
        Value zero{0, !real};
        std::map<int, std::pair<Value, Value>> both;
        for (const auto& [index, value] : was) both[index] = {value, zero};
        for (auto& [index, values] : both) values.second = is.count(index) ? is.at(index) : zero;
        for (const auto& [index, value] : is)
            if (!both.count(index)) both[index] = {zero, value};
        for (const auto& [index, values] : both)
            if (!same(values.first, values.second)) out.push_back({kind, index, values.first, values.second});
    };
    compare("var", before.vars, after.vars, false);
    compare("fvar", before.fvars, after.fvars, true);
    compare("sysvar", before.sysvars, after.sysvars, false);
    return out;
}

std::string formatInspection(const Inspection& inspection) {
    std::string out = "state " + std::to_string(inspection.state) + " (from " +
                      std::to_string(inspection.previousState) + ") time " + std::to_string(inspection.time) + "\n";
    for (const ControllerRun& run : inspection.ran) {
        out += "  " + run.file.filename().generic_string();
        if (run.place.line > 0) out += ":" + std::to_string(run.place.line) + ":" + std::to_string(run.place.column);
        out += ": " + run.type + " (trigger" + std::to_string(run.trigger) + ", statedef " + std::to_string(run.state) +
               ")\n";
    }
    for (const VarChange& change : inspection.changes)
        out += "  " + change.kind + "(" + std::to_string(change.index) + ") " + text(change.before) + " -> " +
               text(change.after) + "\n";
    return out;
}

}
