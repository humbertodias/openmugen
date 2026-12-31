// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "integer.hpp"

namespace om {

struct Value {
    double v = 0;
    bool integer = true;

    static Value of(int i) { return {static_cast<double>(i), true}; }
    static Value of(bool b) { return {b ? 1.0 : 0.0, true}; }
    static Value real(double d) { return {d, false}; }
    bool truth() const { return v != 0; }
    int toInt() const { return om::toInt(v); }
};

struct Context {
    virtual ~Context() = default;
    virtual Value trigger(const std::string& name, const std::vector<Value>& args) = 0;
    virtual bool command(const std::string& name) = 0;
    virtual Value constant(const std::string& name) = 0;
    virtual bool hitAttr(const std::string&) { return false; }
    // Another context for "parent, trigger" and the like; argument is null without "(expr)". Null: none.
    virtual Context* redirect(const std::string&, const Value*) { return nullptr; }
};

struct Expr {
    enum class Kind { Number, Text, Unary, Binary, Call, Command, AnimElem, TimeMod, Range, Redirect, Proj };

    Kind kind = Kind::Number;
    std::string op;
    Value number;
    bool openLow = false;
    bool openHigh = false;
    std::vector<std::shared_ptr<Expr>> args;

    Value eval(Context& context) const;
};

using ExprPtr = std::shared_ptr<Expr>;

ExprPtr compile(const std::string& source);

}
