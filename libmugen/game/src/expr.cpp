// SPDX-License-Identifier: MIT

#include <mugen/game/expr.hpp>

#include <cmath>

#include <mugen/formats/text.hpp>

namespace om {

namespace {

struct Token {
    enum class Kind { Number, Name, Text, Symbol, End };
    Kind kind;
    std::string text;
};

std::vector<Token> tokenize(const std::string& s) {
    std::vector<Token> out;
    size_t i = 0;
    auto isName = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '.'; };
    while (i < s.size()) {
        char c = s[i];
        if (std::isspace(static_cast<unsigned char>(c))) {
            ++i;
        } else if (std::isdigit(static_cast<unsigned char>(c)) ||
                   (c == '.' && i + 1 < s.size() && std::isdigit(static_cast<unsigned char>(s[i + 1])))) {
            size_t start = i;
            while (i < s.size() && (std::isdigit(static_cast<unsigned char>(s[i])) || s[i] == '.')) ++i;
            out.push_back({Token::Kind::Number, s.substr(start, i - start)});
        } else if (isName(c)) {
            size_t start = i;
            while (i < s.size() && isName(s[i])) ++i;
            out.push_back({Token::Kind::Name, lower(s.substr(start, i - start))});
        } else if (c == '"') {
            size_t end = s.find('"', i + 1);
            if (end == std::string::npos) end = s.size();
            out.push_back({Token::Kind::Text, s.substr(i + 1, end - i - 1)});
            i = end + 1;
        } else {
            static const char* pairs[] = {"||", "&&", "^^", "!=", "<=", ">=", "**", ":="};
            std::string symbol(1, c);
            for (const char* p : pairs)
                if (s.compare(i, 2, p) == 0) symbol = p;
            out.push_back({Token::Kind::Symbol, symbol});
            i += symbol.size();
        }
    }
    out.push_back({Token::Kind::End, ""});
    return out;
}

ExprPtr make(Expr::Kind kind, const std::string& op, std::vector<ExprPtr> args = {}) {
    auto e = std::make_shared<Expr>();
    e->kind = kind;
    e->op = op;
    e->args = std::move(args);
    return e;
}

ExprPtr literal(Value v) {
    auto e = make(Expr::Kind::Number, "");
    e->number = v;
    return e;
}

int precedence(const std::string& op) {
    static const std::map<std::string, int> table = {{"||", 1}, {"^^", 2}, {"&&", 3}, {"|", 4},  {"^", 5},  {"&", 6},
                                                     {"=", 7},  {"!=", 7}, {"<", 8},  {"<=", 8}, {">", 8},  {">=", 8},
                                                     {"+", 9},  {"-", 9},  {"*", 10}, {"/", 10}, {"%", 10}, {"**", 11}};
    auto it = table.find(op);
    return it == table.end() ? 0 : it->second;
}

struct Parser {
    std::vector<Token> tokens;
    size_t at = 0;

    const Token& peek(size_t ahead = 0) const { return tokens[std::min(at + ahead, tokens.size() - 1)]; }
    Token take() {
        Token t = peek();
        if (at < tokens.size() - 1) ++at;
        return t;
    }
    bool eat(const std::string& symbol) {
        if (peek().kind != Token::Kind::Symbol || peek().text != symbol) return false;
        take();
        return true;
    }
    void expect(const std::string& symbol) {
        if (!eat(symbol)) throw std::runtime_error("expected " + symbol);
    }

    ExprPtr binary(int minimum) {
        ExprPtr left = unary();
        while (peek().kind == Token::Kind::Symbol) {
            std::string op = peek().text;
            int level = precedence(op);
            if (level == 0 || level < minimum) break;
            take();
            if ((op == "=" || op == "!=") && isRangeStart()) {
                left = range(op, left);
                continue;
            }
            left = make(Expr::Kind::Binary, op, {left, binary(level + 1)});
        }
        return left;
    }

    bool isRangeStart() const {
        if (peek().kind != Token::Kind::Symbol) return false;
        if (peek().text == "[") return true;
        if (peek().text != "(") return false;
        int depth = 0;
        for (size_t i = at; i < tokens.size(); ++i) {
            const std::string& t = tokens[i].text;
            if (tokens[i].kind != Token::Kind::Symbol) continue;
            if (t == "(" || t == "[") ++depth;
            if (t == ")" || t == "]") {
                if (--depth == 0) return false;
            }
            if (t == "," && depth == 1) return true;
        }
        return false;
    }

    ExprPtr range(const std::string& op, ExprPtr subject) {
        bool openLow = take().text == "(";
        ExprPtr low = binary(1);
        expect(",");
        ExprPtr high = binary(1);
        bool openHigh = take().text == ")";
        auto e = make(Expr::Kind::Range, op, {subject, low, high});
        e->openLow = openLow;
        e->openHigh = openHigh;
        return e;
    }

    ExprPtr unary() {
        if (eat("-")) return make(Expr::Kind::Unary, "-", {unary()});
        if (eat("!")) return make(Expr::Kind::Unary, "!", {unary()});
        if (eat("~")) return make(Expr::Kind::Unary, "~", {unary()});
        if (eat("+")) return unary();
        return primary();
    }

    ExprPtr primary() {
        Token t = take();
        if (t.kind == Token::Kind::Number) {
            if (t.text.find('.') == std::string::npos) return literal(Value::of(std::atoi(t.text.c_str())));
            return literal(Value::real(std::strtod(t.text.c_str(), nullptr)));
        }
        if (t.kind == Token::Kind::Text) return make(Expr::Kind::Text, t.text);
        if (t.kind == Token::Kind::Symbol) {
            if (t.text != "(") throw std::runtime_error("unexpected " + t.text);
            ExprPtr inside = binary(1);
            expect(")");
            return inside;
        }
        if (t.kind == Token::Kind::End) throw std::runtime_error("unexpected end");
        return name(t.text);
    }

    // After "parent", "root", "helper(2)"...: is a comma, so this is a redirect?
    bool redirects(const std::string& id) const {
        static const std::vector<std::string> plain = {"parent", "root", "partner"};
        static const std::vector<std::string> numbered = {"helper", "target", "enemy", "enemynear", "playerid"};
        bool isPlain = std::find(plain.begin(), plain.end(), id) != plain.end();
        bool isNumbered = std::find(numbered.begin(), numbered.end(), id) != numbered.end();
        if (!isPlain && !isNumbered) return false;
        size_t i = at;
        if (isNumbered && tokens[i].kind == Token::Kind::Symbol && tokens[i].text == "(") {
            int depth = 0;
            for (; i < tokens.size(); ++i) {
                if (tokens[i].kind != Token::Kind::Symbol) continue;
                if (tokens[i].text == "(") ++depth;
                if (tokens[i].text == ")" && --depth == 0) break;
            }
            ++i;
        }
        return i < tokens.size() && tokens[i].kind == Token::Kind::Symbol && tokens[i].text == ",";
    }

    ExprPtr name(const std::string& id) {
        if (redirects(id)) {
            // The redirect applies to the one trigger after the comma, as in "parent, var(3) = 1".
            std::vector<ExprPtr> args;
            if (eat("(")) {
                args.push_back(binary(1));
                expect(")");
            }
            expect(",");
            Token t = take();
            if (t.kind != Token::Kind::Name) throw std::runtime_error("trigger expected after " + id + ",");
            args.insert(args.begin(), name(t.text));
            return make(Expr::Kind::Redirect, id, std::move(args));
        }
        if (id == "teammode" && (peek().text == "=" || peek().text == "!=")) {
            std::string op = take().text;
            std::string word = take().text;
            std::transform(word.begin(), word.end(), word.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            int mode = word == "single" ? 0 : word == "simul" ? 1 : 2;
            return make(Expr::Kind::Binary, op, {make(Expr::Kind::Call, "teammode"), literal(Value::of(mode))});
        }
        if (id == "command" && (peek().text == "=" || peek().text == "!=")) {
            std::string op = take().text;
            return make(Expr::Kind::Command, op, {make(Expr::Kind::Text, take().text)});
        }
        if (id == "hitdefattr" && (peek().text == "=" || peek().text == "!=")) {
            std::string op = take().text;
            std::string list = take().text;
            while (eat(",")) list += "," + take().text;
            return make(Expr::Kind::Call, "hitdefattr", {make(Expr::Kind::Text, op), make(Expr::Kind::Text, list)});
        }
        // ProjContact, ProjHit and ProjGuarded, with an optional projid in the name: "ProjHit1200 = 1, < 15".
        for (const char* kind : {"projcontact", "projhit", "projguarded"}) {
            std::string prefix = kind;
            if (id.rfind(prefix, 0) != 0 || (peek().text != "=" && peek().text != "!=")) continue;
            std::string digits = id.substr(prefix.size());
            auto digit = [](char c) { return std::isdigit(static_cast<unsigned char>(c)) != 0; };
            if (!std::all_of(digits.begin(), digits.end(), digit)) continue;
            int which = prefix == "projcontact" ? 0 : prefix == "projhit" ? 1 : 2;
            bool negated = take().text == "!=";
            ExprPtr value = binary(8);
            std::string op;
            ExprPtr time = literal(Value::of(0));
            if (eat(",")) {
                op = precedence(peek().text) >= 7 ? take().text : "=";
                time = binary(8);
            }
            int projId = digits.empty() ? -1 : std::atoi(digits.c_str());
            auto e = make(Expr::Kind::Proj, op, {literal(Value::of(which)), literal(Value::of(projId)), value, time});
            return negated ? make(Expr::Kind::Unary, "!", {e}) : e;
        }
        if (id == "animelem" && peek().text == "=") {
            take();
            ExprPtr element = binary(8);
            std::string op = "=";
            ExprPtr offset = literal(Value::of(0));
            if (eat(",")) {
                if (precedence(peek().text) >= 7) op = take().text;
                offset = binary(8);
            }
            return make(Expr::Kind::AnimElem, op, {element, offset});
        }
        if (id == "timemod" && peek().text == "=") {
            take();
            ExprPtr divisor = binary(8);
            expect(",");
            return make(Expr::Kind::TimeMod, "", {divisor, binary(8)});
        }
        if (id == "const" && peek().text == "(") {
            take();
            std::string key = take().text;
            expect(")");
            return make(Expr::Kind::Call, "const", {make(Expr::Kind::Text, key)});
        }
        if (id == "gethitvar" && peek().text == "(") {
            take();
            std::string key = take().text;
            expect(")");
            return make(Expr::Kind::Call, "gethitvar." + key);
        }
        if (peek().text == "(") {
            take();
            std::vector<ExprPtr> args;
            if (!eat(")")) {
                do {
                    args.push_back(binary(1));
                } while (eat(","));
                expect(")");
            }
            return make(Expr::Kind::Call, id, std::move(args));
        }
        if (id.size() == 1 && std::string("scalnhiu").find(id) != std::string::npos)
            return literal(Value::of(std::toupper(id[0])));
        static const std::vector<std::string> axes = {"vel",    "pos",        "p2dist",   "p2bodydist",
                                                      "p1dist", "parentdist", "rootdist", "screenpos"};
        if (std::find(axes.begin(), axes.end(), id) != axes.end() && peek().kind == Token::Kind::Name &&
            (peek().text == "x" || peek().text == "y"))
            return make(Expr::Kind::Call, id + "." + take().text);
        return make(Expr::Kind::Call, id);
    }
};

Value compare(const std::string& op, double a, double b) {
    if (op == "=") return Value::of(a == b);
    if (op == "!=") return Value::of(a != b);
    if (op == "<") return Value::of(a < b);
    if (op == "<=") return Value::of(a <= b);
    if (op == ">") return Value::of(a > b);
    return Value::of(a >= b);
}

Value arithmetic(const std::string& op, Value a, Value b) {
    bool integer = a.integer && b.integer;
    double r = 0;
    if (op == "+") r = a.v + b.v;
    else if (op == "-") r = a.v - b.v;
    else if (op == "*") r = a.v * b.v;
    else if (op == "**") r = std::pow(a.v, b.v);
    else if (op == "/") {
        if (b.v == 0) return Value::of(0);
        r = a.v / b.v;
        if (integer) r = std::trunc(r);
    } else if (op == "%") {
        if (b.toInt() == 0 || b.toInt() == -1) return Value::of(0);
        return Value::of(a.toInt() % b.toInt());
    } else if (op == "|") return Value::of(a.toInt() | b.toInt());
    else if (op == "&") return Value::of(a.toInt() & b.toInt());
    else if (op == "^") return Value::of(a.toInt() ^ b.toInt());
    else return compare(op, a.v, b.v);
    return {r, integer};
}

}

Value Expr::eval(Context& context) const {
    switch (kind) {
        case Kind::Number: return number;
        case Kind::Text: return Value::of(0);
        case Kind::Unary: {
            Value a = args[0]->eval(context);
            if (op == "-") return {-a.v, a.integer};
            if (op == "!") return Value::of(!a.truth());
            return Value::of(~a.toInt());
        }
        case Kind::Binary: {
            Value a = args[0]->eval(context);
            if (op == "&&") return Value::of(a.truth() && args[1]->eval(context).truth());
            if (op == "||") return Value::of(a.truth() || args[1]->eval(context).truth());
            Value b = args[1]->eval(context);
            if (op == "^^") return Value::of(a.truth() != b.truth());
            return arithmetic(op, a, b);
        }
        case Kind::Command: {
            bool active = context.command(args[0]->op);
            return Value::of(op == "=" ? active : !active);
        }
        case Kind::AnimElem: {
            int element = args[0]->eval(context).toInt();
            Value time = context.trigger("animelemtime", {Value::of(element)});
            int offset = args[1]->eval(context).toInt();
            if (time.v < -100000) return Value::of(false);
            if (offset == 0 && op == "=") return Value::of(time.toInt() == 0);
            return compare(op, time.v, offset);
        }
        case Kind::TimeMod: {
            int divisor = args[0]->eval(context).toInt();
            if (divisor == 0) return Value::of(false);
            return Value::of(context.trigger("time", {}).toInt() % divisor == args[1]->eval(context).toInt());
        }
        case Kind::Range: {
            double x = args[0]->eval(context).v;
            double a = args[1]->eval(context).v;
            double b = args[2]->eval(context).v;
            bool inside = (openLow ? x > a : x >= a) && (openHigh ? x < b : x <= b);
            return Value::of(op == "=" ? inside : !inside);
        }
        case Kind::Proj: {
            // Contact without a time: since the current state began. With one: the ticks since it compared.
            int since = context.trigger("projtime", {args[0]->number, args[1]->number}).toInt();
            bool contact = since >= 0 && (op.empty() ? since <= context.trigger("time", {}).toInt()
                                                     : compare(op, since, args[3]->eval(context).v).truth());
            return Value::of(contact == args[2]->eval(context).truth());
        }
        case Kind::Redirect: {
            Value argument;
            if (args.size() > 1) argument = args[1]->eval(context);
            Context* other = context.redirect(op, args.size() > 1 ? &argument : nullptr);
            return other ? args[0]->eval(*other) : Value::of(0);
        }
        case Kind::Call: break;
    }
    if (op == "const") return context.constant(args[0]->op);
    if (op == "hitdefattr") return Value::of(context.hitAttr(args[1]->op) == (args[0]->op == "="));
    if (op == "ifelse" || op == "cond") {
        if (args.size() != 3) return Value::of(0);
        return args[args[0]->eval(context).truth() ? 1 : 2]->eval(context);
    }
    std::vector<Value> values;
    for (const auto& a : args) values.push_back(a->eval(context));
    if (!values.empty()) {
        Value a = values[0];
        if (op == "abs") return {std::fabs(a.v), a.integer};
        if (op == "floor") return Value::of(toInt(std::floor(a.v)));
        if (op == "ceil") return Value::of(toInt(std::ceil(a.v)));
        if (op == "const720p" || op == "const480p" || op == "const240p") {
            double scale = op == "const720p" ? 0.25 : op == "const480p" ? 0.5 : 1.0;
            return Value::real(a.v * scale);
        }
    }
    return context.trigger(op, values);
}

ExprPtr compile(const std::string& source) {
    Parser parser{tokenize(source)};
    ExprPtr result = parser.binary(1);
    if (parser.peek().kind != Token::Kind::End) throw std::runtime_error("trailing text in: " + source);
    return result;
}

}
