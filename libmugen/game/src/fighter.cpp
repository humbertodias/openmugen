// SPDX-License-Identifier: MIT

#include <mugen/game/fighter.hpp>

#ifdef OM_LUA
#include <mugen/game/lua_script.hpp>
#endif

#include <cmath>

#include <mugen/formats/text.hpp>
#include <mugen/game/random.hpp>

namespace om {

Fighter::Fighter(const Character& c, Events& e) : character(c), events(e) {
    // Controllers the engine doesn't run are known from the CNS: list them before their states run.
    for (const std::string& problem : character.problems)
        if (problem.rfind("controller ", 0) == 0) unsupported.insert(problem);
    reset(0, 1);
}

void Fighter::reset(double startX, int startFacing) {
#ifdef OM_LUA
    if (character.script) character.script->forget(*this);
#endif
    x = startX;
    y = vx = vy = 0;
    facing = startFacing;
    life = static_cast<int>(character.constant("data.life", 1000));
    power = 0;
    hitPause = hitShake = notHitTime = 0;
    defence = 1;
    target = nullptr;
    getHit = {};
    palFx = {};
    afterImage = {};
    explods.clear();
    knockedOut = false;
    projectiles.clear();
    reversalActive = false;
    for (HitOverrideSlot& slot : hitOverrides) slot = {};
    hitAdd = 0;
    for (auto& since : projSince) since.clear();
    attackMul = 1;
    angle = 0;
    victoryQuote = -1;
    vars.clear();
    fvars.clear();
    sysvars.clear();
    input.clear();
    active.clear();
    stateNo = 0;
    anim = -1;
    changeState(0, 1);
    changeAnim(0);
}

void Fighter::readInput(uint16_t keys) {
    input.push(keys, facing);
    active.clear();
    for (const Command& c : character.commands)
        if (input.matches(c)) active.insert(c.name);
}

bool Fighter::command(const std::string& name) { return active.count(name) != 0; }

Value Fighter::constant(const std::string& name) { return Value::real(character.constant(name)); }

bool Fighter::hitAttr(const std::string& list) { return hitDefActive && attrMatches(hitDef.attr, list); }

bool attrMatches(const std::string& attr, const std::string& list) {
    auto mine = splitList(lower(attr));
    auto wanted = splitList(lower(list));
    if (mine.size() < 2 || wanted.size() < 2 || wanted[0].find(mine[0]) == std::string::npos) return false;
    return std::find(wanted.begin() + 1, wanted.end(), mine[1]) != wanted.end();
}

double Fighter::widthFront() const {
    return (character.constant(stateType == 'A' ? "size.air.front" : "size.ground.front", 16) + extraFront) * unit();
}

double Fighter::widthBack() const {
    return (character.constant(stateType == 'A' ? "size.air.back" : "size.ground.back", 15) + extraBack) * unit();
}

double Fighter::edgeDistance(bool front) const {
    bool right = (facing > 0) == front;
    return right ? boundRight - x : x - boundLeft;
}

const Frame* Fighter::frame() const {
    auto it = character.animations.find(anim);
    if (it == character.animations.end()) return nullptr;
    return &it->second.frames[it->second.elementAt(animTick)];
}

void Fighter::changeAnim(int number, int element) {
    auto it = character.animations.find(number);
    if (it == character.animations.end()) return;
    anim = number;
    animTick = it->second.startOf(element - 1);
}

double Fighter::defNumber(const StateDef& def, const std::string& key, size_t index, double fallback) {
    auto it = def.params.find(key);
    if (it == def.params.end() || index >= it->second.values.size() || !it->second.values[index]) return fallback;
    return it->second.values[index]->eval(*this).v;
}

void Fighter::changeState(int number, int newCtrl) {
    if (++changes_ > 32) return;
    auto it = character.states.find(number);
    if (it == character.states.end()) {
        unsupported.insert("missing state " + std::to_string(number));
        if (number == 0) return;
        number = 0;
        newCtrl = 1;
        it = character.states.find(0);
        if (it == character.states.end()) return;
    }
    const StateDef& def = it->second;
    prevStateNo = stateNo;
    stateNo = number;
    time = 0;
    stateChanged_ = true;
    fired_.clear();
    scriptFired_.clear();
    moveContact = moveHit = moveGuarded = moveReversed = false;
    hitDefActive = hitDefUsed = reversalActive = false;

    auto letter = [&](const char* key, char current) {
        auto p = def.params.find(key);
        if (p == def.params.end() || p->second.raw.empty()) return current;
        char c = static_cast<char>(std::toupper(static_cast<unsigned char>(p->second.raw[0])));
        return c == 'U' ? current : c;
    };
    stateType = letter("type", stateType);
    moveType = def.params.count("movetype") ? letter("movetype", moveType) : 'I';
    physics = def.params.count("physics") ? letter("physics", physics) : 'N';
    // Characters give juggle in a move's first state only; the move's later states keep it.
    if (def.params.count("juggle")) juggle = static_cast<int>(defNumber(def, "juggle", 0, 0));
    else if (moveType != 'A') juggle = 0;
    if (def.params.count("velset")) {
        vx = defNumber(def, "velset", 0, vx / unit()) * unit();
        vy = defNumber(def, "velset", 1, vy / unit()) * unit();
    }
    if (def.params.count("ctrl")) ctrl = defNumber(def, "ctrl", 0, ctrl) != 0;
    if (def.params.count("anim")) changeAnim(static_cast<int>(defNumber(def, "anim", 0, anim)));
    if (def.params.count("poweradd")) {
        power += static_cast<int>(defNumber(def, "poweradd", 0, 0));
        power = std::max(0, std::min(power, powerMax()));
    }
    sprPriority = static_cast<int>(defNumber(def, "sprpriority", 0, sprPriority));
    if (def.params.count("facep2") && defNumber(def, "facep2", 0, 0) != 0 && opponent)
        facing = opponent->x >= x ? 1 : -1;
    if (newCtrl >= 0) ctrl = newCtrl != 0;
}

bool Fighter::inGuardDistance() const {
    return opponent && opponent->moveType == 'A' &&
           std::fabs(opponent->x - x) <= character.constant("size.attack.dist", 160) * unit();
}

void Fighter::builtinTransitions() {
    uint16_t keys = input.current();
    bool up = keys & KeyUp;
    bool down = keys & KeyDown;
    bool forward = keys & KeyForward;
    bool back = keys & KeyBack;

    if (y >= 0 && stateType != 'A') airJumps = 0;
    if (stateNo == 5110 && life > 0 && time >= character.constant("data.liedown.time", 60)) {
        changeState(5120);
        return;
    }
    if (!ctrl) return;

    if (back && inGuardDistance() && (stateNo < 120 || stateNo > 155)) {
        changeState(120);
        return;
    }

    if (stateType == 'A') {
        bool fresh = up && !(input.current() == 0) && command("holdup");
        int allowed = static_cast<int>(character.constant("movement.airjump.num", 0));
        double height = character.constant("movement.airjump.height", 35) * unit();
        if (stateNo == 50 && fresh && sysvars[9].truth() && airJumps < allowed && -y >= height) {
            ++airJumps;
            changeState(45);
        }
        sysvars[9] = Value::of(!up);
        return;
    }
    sysvars[9] = Value::of(false);

    if (stateNo == 100 && up) {  // a running jump
        changeState(40);
        return;
    }
    bool grounded = stateNo == 0 || stateNo == 20 || (stateNo >= 10 && stateNo <= 12);
    if (!grounded) return;
    if (opponent && !noAutoTurn && std::fabs(opponent->x - x) > 1) {
        int wanted = opponent->x > x ? 1 : -1;
        if (wanted != facing) {
            facing = wanted;
            changeAnim(stateType == 'C' ? 6 : 5);
        }
    }
    auto has = [&](int state) { return character.states.count(state) != 0; };
    if (up) {
        changeState(40);
    } else if (down) {
        if (stateType == 'S') changeState(10);
    } else if (stateType == 'S' && command("FF") && has(100)) {
        changeState(100);  // run forward, as MUGEN does on its own for the required FF command
    } else if (stateType == 'S' && command("BB") && has(105)) {
        changeState(105);  // hop back, for BB
    } else if (stateType == 'C') {
        if (stateNo != 12) changeState(12);
    } else if (forward != back) {
        if (stateNo != 20) changeState(20);
    } else if (stateNo == 20) {
        changeState(0);
    }
}

bool Fighter::triggered(const Controller& c) {
    for (const ExprPtr& e : c.all)
        if (!e || !e->eval(*this).truth()) return false;
    for (int i = 1;; ++i) {
        auto it = c.groups.find(i);
        if (it == c.groups.end()) return false;
        bool all = true;
        for (const ExprPtr& e : it->second)
            if (!e || !e->eval(*this).truth()) {
                all = false;
                break;
            }
        if (all) return true;
    }
}

void Fighter::runState(int number, bool frozen) {
    auto it = character.states.find(number);
    if (it == character.states.end()) return;
    stateChanged_ = false;
    for (const Controller& c : it->second.controllers) {
        if (frozen && !c.ignoreHitPause) continue;
        if (c.persistent == 0 && fired_.count(&c)) continue;
        if (c.persistent > 1 && time % c.persistent != 0) continue;
        if (!triggered(c)) continue;
        if (c.persistent == 0) fired_.insert(&c);
        execute(c);
        if (stateChanged_ && number >= 0) return;
    }
#ifdef OM_LUA
    // The Lua function runs after the CNS controllers. In a hit pause only for scripts that use ignorehitpause.
    if (character.script && (!frozen || character.script->runsInHitPause())) {
        scriptFrozen_ = frozen;
        scriptState_ = number;
        stateChanged_ = false;
        std::string error = character.script->run(number, *this);
        if (!error.empty() && unsupported.insert("lua: " + error).second)
            std::fprintf(stderr, "lua: %s: %s\n", character.name.c_str(), error.c_str());
    }
#endif
}

void Fighter::scriptController(Fighter& on, const std::string& type, const std::map<std::string, std::string>& params,
                               const std::string& site) {
    if (stateChanged_ && scriptState_ >= 0) return;  // as in CNS, leaving a state ends it
    Controller c;
    c.name = type;
    c.type = controllerType(type);
    for (const auto& [key, raw] : params) c.params.emplace(key, makeParam(raw));
    if (scriptFrozen_ && !(has(c, "ignorehitpause") && integer(c, "ignorehitpause", 0))) return;
    int persistent = has(c, "persistent") ? integer(c, "persistent", 1) : 1;
    if (persistent > 1 && time % persistent != 0) return;
    if (persistent == 0 && !scriptFired_.insert(site).second) return;
    on.execute(c);
}

void Fighter::update(bool frozen) {
    changes_ = 0;
    posFrozen = noAutoTurn = noScreenBound = noPush = false;
    extraFront = extraBack = 0;
    angleDraw = false;
    drawScaleX = drawScaleY = 1;
    trans = 'N';
    transAlpha = 256;
    offsetX = offsetY = 0;
    frozen = frozen || hitPause > 0;
    if (!helper) {
        if (!frozen) builtinTransitions();
        runState(-3, frozen);
        runState(-2, frozen);
    }
    if (!helper || keyCtrl) runState(-1, frozen);
    for (int i = 0; i < 4; ++i) {
        int before = stateNo;
        stateChanged_ = false;
        runState(stateNo, frozen);
        if (!stateChanged_ || stateNo == before) break;
    }
}

const Animation* Fighter::animation(int number) const {
    auto it = character.animations.find(number);
    return it == character.animations.end() ? nullptr : &it->second;
}

void Fighter::projectileContact(int id, bool guarded) {
    for (int key : {id, -1}) {
        projSince[0][key] = 0;
        projSince[guarded ? 2 : 1][key] = 0;
    }
}

// Plays anim (none: gone next tick) moving at remvelocity, then the projectile is removed.
void Fighter::endProjectile(Projectile& p, int anim) {
    p.ending = true;
    p.animNow = anim;
    p.animTick = 0;
    p.vx = p.removeVx;
    p.vy = p.removeVy;
    p.ax = p.ay = 0;
    p.mulX = p.mulY = 1;
}

// One tick of every projectile: it moves, then ends by removetime, its bounds or its last animation.
void Fighter::updateProjectiles(bool paused, double stageLeft, double stageRight) {
    if (!paused)
        for (auto& since : projSince)
            for (auto& entry : since) ++entry.second;
    for (Projectile& p : projectiles) {
        if (paused) {
            if (p.superMoveTime == 0 && p.pauseMoveTime == 0) continue;
            if (p.superMoveTime > 0) --p.superMoveTime;
            if (p.pauseMoveTime > 0) --p.pauseMoveTime;
        }
        if (p.hitPause > 0) {
            --p.hitPause;
            continue;
        }
        ++p.age;
        ++p.animTick;
        if (p.missTimer > 0) --p.missTimer;
        p.x += p.vx * p.facing;
        p.y += p.vy;
        p.vx = p.vx * p.mulX + p.ax;
        p.vy = p.vy * p.mulY + p.ay;
        if (!p.ending && p.removeTime >= 0 && p.age >= p.removeTime) endProjectile(p, p.removeAnim);
        if (!p.ending && p.hits <= 0 && p.removeOnHit) endProjectile(p, p.hitAnim);
    }
    std::erase_if(projectiles, [&](const Projectile& p) {
        if (p.x < boundLeft - p.edgeBound || p.x > boundRight + p.edgeBound) return true;
        if (p.x < stageLeft - p.stageBound || p.x > stageRight + p.stageBound) return true;
        if (p.y < p.heightLow || p.y > p.heightHigh) return true;
        const Animation* a = animation(p.animNow);
        if (!a || a->frames.empty()) return true;
        return p.ending && p.animTick >= a->totalTime();
    });
}

// Keeps a bound helper on its parent or root while the binding lasts.
void Fighter::applyBind() {
    if (!bindTo || bindToTime == 0) return;
    x = bindTo->x + bindToX * bindTo->facing;
    y = bindTo->y + bindToY;
    if (bindToFacing != 0) facing = bindToFacing > 0 ? bindTo->facing : -bindTo->facing;
    if (bindToTime > 0) --bindToTime;
}

// The players (no helpers) of the other team, or this player's teammates, in player order.
std::vector<Fighter*> Fighter::teamPlayers(bool enemies) const {
    std::vector<Fighter*> out;
    const Fighter& me = player();
    if (!events.entities) {
        if (enemies && me.opponent) out.push_back(me.opponent);
        return out;
    }
    for (const auto& e : *events.entities)
        if (!e->helper && &*e != &me && (e->side != me.side) == enemies) out.push_back(e.get());
    return out;
}

Context* Fighter::redirect(const std::string& name, const Value* argument) {
    int wanted = argument ? argument->toInt() : -1;
    if (name == "parent") return parent;
    if (name == "root") return root;
    if (name == "target") return target;
    if (name == "enemynear" && wanted <= 0) return player().opponent;
    if (name == "enemy" || name == "enemynear" || name == "partner") {
        // enemy(n) counts the other team's players in order, enemynear(n) from the nearest one.
        std::vector<Fighter*> list = teamPlayers(name != "partner");
        if (name == "enemynear")
            std::stable_sort(list.begin(), list.end(), [&](const Fighter* a, const Fighter* b) {
                return std::fabs(a->x - x) < std::fabs(b->x - x);
            });
        size_t index = std::max(0, wanted);
        return index < list.size() ? list[index] : nullptr;
    }
    if (!events.entities) return nullptr;
    for (const auto& e : *events.entities) {
        if (e->destroyed) continue;
        if (name == "playerid" && e->playerId == wanted) return e.get();
        if (name == "helper" && e->helper && &e->player() == &player() && (wanted < 0 || e->helperId == wanted))
            return e.get();
    }
    return nullptr;
}

const Animation* Fighter::explodAnimation(const Explod& e) const {
    const std::map<int, Animation>* source = e.common ? events.commonAnimations : &character.animations;
    if (!source) return nullptr;
    auto it = source->find(e.anim);
    return it == source->end() ? nullptr : &it->second;
}

// One tick of every explod; during a pause only those with supermovetime or pausemovetime left move.
void Fighter::updateExplods(bool paused) {
    for (Explod& e : explods) {
        if (paused) {
            if (e.superMoveTime == 0 && e.pauseMoveTime == 0) continue;
            if (e.superMoveTime > 0) --e.superMoveTime;
            if (e.pauseMoveTime > 0) --e.pauseMoveTime;
        }
        ++e.age;
        if (e.anchor && e.bindTime != 0) {
            e.x = e.anchor->x + e.offsetX * e.anchor->facing;
            e.y = e.anchor->y + e.offsetY;
            if (e.bindTime > 0) --e.bindTime;
        } else {
            e.x += e.vx * e.facing;
            e.y += e.vy;
            e.vx += e.ax;
            e.vy += e.ay;
        }
    }
    std::erase_if(explods, [&](const Explod& e) {
        if (e.removeTime >= 0) return e.age >= e.removeTime;
        if (e.removeTime != -2) return false;
        const Animation* a = explodAnimation(e);
        return !a || a->frames.empty() || (a->frames.back().time >= 0 && e.age >= a->totalTime());
    });
}

// Where a sound pan pixels in front of the fighter is on screen: -1 at the left edge, 1 at the right.
double Fighter::screenPan(double pan) const {
    double offset = x + pan * facing - (boundLeft + boundRight) / 2;
    return std::clamp(offset / 160, -1.0, 1.0);
}

void Fighter::captureAfterImage() {
    AfterImage& a = afterImage;
    if (a.time == 0) {
        if (!a.ghosts.empty()) a.ghosts.pop_back();  // the trail shrinks away once capturing stops
        return;
    }
    if (a.time > 0) --a.time;
    const Frame* f = frame();
    if (a.ticks++ % a.timeGap != 0 || !f || f->group < 0) return;
    a.ghosts.push_front(
        {x + f->x * facing * unit(), y + f->y * unit(), f->group, f->number, (facing < 0) != f->flipH, f->flipV});
    while (static_cast<int>(a.ghosts.size()) > a.length) a.ghosts.pop_back();
}

void Fighter::advance() {
    if (hitPause > 0) {
        --hitPause;
        return;
    }
    if (hitShake > 0) {
        --hitShake;
        return;
    }
    if (notHitTime > 0) --notHitTime;
    for (HitOverrideSlot& slot : hitOverrides)
        if (slot.time > 0) --slot.time;
    if (boundTime > 0) --boundTime;
    if (!posFrozen) {
        x += vx * facing;
        y += vy;
    }
    if (physics == 'S') vx *= character.constant("movement.stand.friction", 0.85);
    if (physics == 'C') vx *= character.constant("movement.crouch.friction", 0.82);
    if (physics == 'A') vy += character.constant("movement.yaccel", 0.44) * unit();
    if ((physics == 'S' || physics == 'C') && std::fabs(vx) < 0.05) vx = 0;
    if (physics == 'A' && y >= 0 && vy > 0) {
        y = vy = vx = 0;
        int landing = stateNo == 132 || stateNo == 154 || stateNo == 155 ? 130 : 52;
        if (stateNo == 105 && character.states.count(106)) landing = 106;  // the hop back has its own landing
        changeState(landing);
    }
    auto it = character.animations.find(anim);
    if (it != character.animations.end()) animTick = it->second.wrap(animTick + 1);
    ++time;
    if (moveType == 'H') ++getHit.elapsed;
}

Value Fighter::trigger(const std::string& name, const std::vector<Value>& args) {
    int first = args.empty() ? 0 : args[0].toInt();
    if (name == "time" || name == "statetime") return Value::of(time);
    if (name == "projtime" || name == "projcontacttime" || name == "projhittime" || name == "projguardedtime") {
        int kind = name == "projtime" ? first : name == "projcontacttime" ? 0 : name == "projhittime" ? 1 : 2;
        int id = name == "projtime" ? (args.size() > 1 ? args[1].toInt() : -1) : (args.empty() ? -1 : first);
        if (kind < 0 || kind > 2) return Value::of(-1);
        auto it = projSince[kind].find(id);
        return Value::of(it == projSince[kind].end() ? -1 : it->second);
    }
    if (name == "ishelper") return Value::of(helper && (args.empty() || helperId == first));
    if (name == "id") return Value::of(playerId);
    if (name == "numhelper") {
        int count = 0;
        if (events.entities)
            for (const auto& e : *events.entities)
                if (e->helper && !e->destroyed && &e->player() == &player() && (args.empty() || e->helperId == first))
                    ++count;
        return Value::of(count);
    }
    if (name == "parentdist.x" || name == "parentdist.y" || name == "rootdist.x" || name == "rootdist.y") {
        const Fighter* to = name[0] == 'p' ? parent : root;
        if (!to) return Value::of(0);
        return Value::real((name.back() == 'x' ? (to->x - x) * facing : to->y - y) / unit());
    }
    if (name == "numexplod") {
        if (args.empty()) return Value::of(static_cast<int>(explods.size()));
        return Value::of(static_cast<int>(
            std::count_if(explods.begin(), explods.end(), [&](const Explod& e) { return e.id == first; })));
    }
    if (name == "stateno") return Value::of(stateNo);
    if (name == "prevstateno") return Value::of(prevStateNo);
    if (name == "anim") return Value::of(anim);
    if (name == "ctrl") return Value::of(ctrl);
    if (name == "statetype") return Value::of(static_cast<int>(stateType));
    if (name == "movetype") return Value::of(static_cast<int>(moveType));
    // Positions, distances and velocities go back to the character's own units.
    if (name == "vel.x") return Value::real(vx / unit());
    if (name == "vel.y") return Value::real(vy / unit());
    if (name == "pos.x") return Value::real(x / unit());
    if (name == "pos.y") return Value::real(y / unit());
    if (name == "life") return Value::of(life);
    if (name == "ailevel") return Value::of(helper && root ? root->aiLevel : aiLevel);
    if (name == "power") return Value::of(power);
    if (name == "alive") return Value::of(life > 0);
    if (name == "facing") return Value::of(facing);
    if (name == "movecontact") return Value::of(moveContact);
    if (name == "movehit") return Value::of(moveHit);
    if (name == "movereversed") return Value::of(moveReversed);
    if (name == "moveguarded") return Value::of(moveGuarded);
    if (name == "inguarddist") return Value::of(inGuardDistance());
    if (name == "roundstate") return Value::of(2);
    if (name == "random") return Value::of(randomBelow(1000));
    if (name == "hitshakeover") return Value::of(hitShake <= 0);
    if (name == "hitover") return Value::of(getHit.elapsed >= getHit.hitTime);
    if (name == "hitfall") return Value::of(getHit.fall);
    if (name == "canrecover") {
        bool waited = getHit.fallRecoverTime >= 0 ? getHit.elapsed >= getHit.fallRecoverTime : getHit.elapsed > 20;
        return Value::of(getHit.fall && getHit.fallRecover && waited);
    }
    if (name == "var") return vars[first];
    if (name == "fvar") return fvars[first];
    if (name == "sysvar") return sysvars[first];
    if (name == "selfanimexist" || name == "animexist") return Value::of(character.animations.count(first) != 0);
    if (name == "animtime" || name == "animelemtime" || name == "animelemno") {
        auto it = character.animations.find(anim);
        if (it == character.animations.end()) return Value::of(0);
        const Animation& a = it->second;
        if (name == "animtime") return Value::of(animTick - (a.totalTime() - 1));
        if (name == "animelemno") return Value::of(a.elementAt(animTick + first) + 1);
        if (first < 1 || first > static_cast<int>(a.frames.size())) return Value::of(-1000000);
        return Value::of(animTick - a.startOf(first - 1));
    }
    if (name == "backedgedist") return Value::real(edgeDistance(false) / unit());
    if (name == "frontedgedist") return Value::real(edgeDistance(true) / unit());
    if (name == "backedgebodydist") return Value::real((edgeDistance(false) - widthBack()) / unit());
    if (name == "frontedgebodydist") return Value::real((edgeDistance(true) - widthFront()) / unit());
    if (opponent) {
        double forward = (opponent->x - x) * facing;
        if (name == "p2dist.x") return Value::real(forward / unit());
        if (name == "p2dist.y" || name == "p2bodydist.y") return Value::real((opponent->y - y) / unit());
        if (name == "p2bodydist.x") return Value::real((forward - widthFront() - opponent->widthFront()) / unit());
        if (name == "p2statetype") return Value::of(static_cast<int>(opponent->stateType));
        if (name == "p2movetype") return Value::of(static_cast<int>(opponent->moveType));
        if (name == "p2stateno") return Value::of(opponent->stateNo);
        if (name == "p2life") return Value::of(opponent->life);
    }
    if (name == "lifemax") return Value::of(static_cast<int>(character.constant("data.life", 1000)));
    if (name == "numtarget") return Value::of(target != nullptr);
    if (name == "teamside") return Value::of(side + 1);
    if (name == "teammode") return Value::of(!teamPlayers(false).empty() ? 1 : events.turns[side] ? 2 : 0);
    if (name == "numenemy") return Value::of(static_cast<int>(teamPlayers(true).size()));
    if (name == "numpartner") return Value::of(static_cast<int>(teamPlayers(false).size()));
    if (name.rfind("gethitvar.", 0) == 0) {
        std::string key = name.substr(10);
        if (key == "xvel") return Value::real(getHit.xvel / unit());
        if (key == "yvel") return Value::real(getHit.yvel / unit());
        if (key == "hittime") return Value::of(getHit.hitTime);
        if (key == "ctrltime") return Value::of(getHit.ctrlTime);
        if (key == "slidetime") return Value::of(getHit.slideTime);
        if (key == "animtype") return Value::of(getHit.animType);
        if (key == "groundtype" || key == "airtype") return Value::of(getHit.groundType);
        if (key == "guarded") return Value::of(getHit.guarded);
        if (key == "hitshaketime") return Value::of(hitShake);
        if (key == "chainid") return Value::of(getHit.chainId);
        if (key == "fall.envshake.phase") return Value::of(getHit.fallShakePhase);
        if (key == "damage") return Value::of(getHit.damage);
        if (key == "isbound") return Value::of(boundTime > 0);
        if (key == "fall.recover") return Value::of(getHit.fallRecover);
        if (key == "fall.recovertime") return Value::of(std::max(getHit.fallRecoverTime, 0));
        if (key == "fall.xvel") return Value::real(getHit.fallVelX / unit());
        if (key == "fall.yvel") return Value::real(getHit.fallVelY / unit());
        if (key == "fall.damage") return Value::of(getHit.fallDamage);
        if (key == "fall") return Value::of(getHit.fall);
        if (key == "yaccel")
            return Value::real(getHit.yaccel >= 0 ? getHit.yaccel / unit()
                                                  : character.constant("movement.yaccel", 0.44));
    }
    unsupported.insert("trigger " + name);
    return Value::of(0);
}

double Fighter::number(const Controller& c, const std::string& key, size_t index, double fallback) {
    auto it = c.params.find(key);
    if (it == c.params.end() || index >= it->second.values.size() || !it->second.values[index]) return fallback;
    return it->second.values[index]->eval(*this).v;
}

std::string Fighter::text(const Controller& c, const std::string& key) const {
    auto it = c.params.find(key);
    return it == c.params.end() ? "" : it->second.raw;
}

void Fighter::startHitDef(const Controller& c) {
    hitDef = readHitDef(c);
    hitDefActive = true;
    hitDefUsed = false;
}

HitDef Fighter::readHitDef(const Controller& c) {
    HitDef d;
    d.attr = text(c, "attr");
    d.chainId = toInt(number(c, "id", 0, -1));
    d.fallShakePhase = toInt(number(c, "fall.envshake.phase", 0, 0));
    d.guardFlag = text(c, "guardflag");
    if (c.params.count("hitflag")) d.hitFlag = text(c, "hitflag");
    d.damage = toInt(number(c, "damage", 0, 0));
    d.guardDamage = toInt(number(c, "damage", 1, 0));
    d.pauseSelf = toInt(number(c, "pausetime", 0, 0));
    d.pauseOther = toInt(number(c, "pausetime", 1, 0));
    d.groundHitTime = toInt(number(c, "ground.hittime", 0, 0));
    d.slideTime = toInt(number(c, "ground.slidetime", 0, 0));
    d.airHitTime = toInt(number(c, "air.hittime", 0, 20));
    // Velocities and offsets in world pixels, so the victim gets them whatever its own units.
    d.groundVelX = distance(c, "ground.velocity", 0, 0);
    d.groundVelY = distance(c, "ground.velocity", 1, 0);
    d.airVelX = distance(c, "air.velocity", 0, 0);
    d.airVelY = distance(c, "air.velocity", 1, 0);
    d.guardVelX = c.params.count("guard.velocity") ? distance(c, "guard.velocity", 0, 0) : d.groundVelX;
    d.guardHitTime = toInt(number(c, "guard.hittime", 0, d.groundHitTime));
    d.guardSlideTime = toInt(number(c, "guard.slidetime", 0, d.guardHitTime));
    d.guardCtrlTime = toInt(number(c, "guard.ctrltime", 0, d.guardSlideTime));
    d.airGuardCtrlTime = toInt(number(c, "airguard.ctrltime", 0, d.guardCtrlTime));
    std::string anim = lower(text(c, "animtype"));
    d.animType = anim.empty() ? 0 : anim[0] == 'm' ? 1 : anim[0] == 'l' ? 0 : 2;
    std::string ground = lower(text(c, "ground.type"));
    d.groundType = ground.empty() ? 1 : ground[0] == 'l' ? 2 : ground[0] == 't' ? 3 : 1;
    d.fall = number(c, "fall", 0, 0) != 0;
    d.hitSoundGroup = toInt(number(c, "hitsound", 0, -1));
    d.hitSoundNumber = toInt(number(c, "hitsound", 1, 0));
    d.guardSoundGroup = toInt(number(c, "guardsound", 0, -1));
    d.guardSoundNumber = toInt(number(c, "guardsound", 1, 0));
    d.sparkX = distance(c, "sparkxy", 0, 0);
    d.sparkY = distance(c, "sparkxy", 1, 0);
    d.p1State = toInt(number(c, "p1stateno", 0, -1));
    d.p2State = toInt(number(c, "p2stateno", 0, -1));
    d.fallVelY = distance(c, "fall.yvelocity", 0, -4.5);
    d.fallKeepX = !c.params.count("fall.xvelocity");
    d.fallVelX = distance(c, "fall.xvelocity", 0, 0);
    d.fallDamage = toInt(number(c, "fall.damage", 0, 0));
    d.yaccel = c.params.count("yaccel") ? distance(c, "yaccel", 0, 0) : -1;
    d.fallRecover = number(c, "fall.recover", 0, 1) != 0;
    d.fallRecoverTime = toInt(number(c, "fall.recovertime", 0, -1));
    auto resource = [&](const char* key, int& group, int& sample, bool& own) {
        std::string raw = trim(text(c, key));
        if (raw.empty()) return;
        own = raw[0] == 'S' || raw[0] == 's';
        if (own || raw[0] == 'F' || raw[0] == 'f') raw = raw.substr(1);
        auto list = splitList(raw);
        group = toInt(numberAt(list, 0, -1));
        sample = toInt(numberAt(list, 1, 0));
    };
    resource("hitsound", d.hitSoundGroup, d.hitSoundNumber, d.hitSoundOwn);
    resource("guardsound", d.guardSoundGroup, d.guardSoundNumber, d.guardSoundOwn);
    auto spark = [&](const char* key, const char* fallback, int standard) {
        std::string raw = trim(text(c, key));
        if (raw.empty()) return static_cast<int>(character.constant(fallback, standard));
        if (raw[0] == 'S' || raw[0] == 's') return -1;
        return std::atoi(raw.c_str());
    };
    d.spark = spark("sparkno", "data.sparkno", 2);
    d.guardSpark = spark("guard.sparkno", "data.guard.sparkno", 40);
    d.juggle = juggle;
    d.priority = toInt(number(c, "priority", 0, 4));
    std::string priorityType = lower(trim(text(c, "priority")));
    size_t comma = priorityType.find(',');
    priorityType = comma == std::string::npos ? "" : trim(priorityType.substr(comma + 1));
    d.priorityType = priorityType.empty() ? 'H' : priorityType[0] == 'm' ? 'M' : priorityType[0] == 'd' ? 'D' : 'H';
    return d;
}

bool Fighter::has(const Controller& c, const char* key) const { return c.params.count(key) != 0; }

int Fighter::integer(const Controller& c, const char* key, int fallback) { return toInt(number(c, key, 0, fallback)); }

void Fighter::execute(const Controller& c) {
    using T = ControllerType;
    switch (c.type) {
        case T::ChangeState:
        case T::SelfState: {
            int wanted = integer(c, "value", stateNo);
            changeState(wanted, has(c, "ctrl") ? integer(c, "ctrl", 0) : -1);
            if (has(c, "anim")) changeAnim(integer(c, "anim", anim));
            break;
        }
        case T::ChangeAnim:
        case T::ChangeAnim2: changeAnim(integer(c, "value", anim), integer(c, "elem", 1)); break;
        case T::VelSet:
            if (has(c, "x")) vx = distance(c, "x", 0, 0);
            if (has(c, "y")) vy = distance(c, "y", 0, 0);
            break;
        case T::VelAdd:
            vx += distance(c, "x", 0, 0);
            vy += distance(c, "y", 0, 0);
            break;
        case T::VelMul:
            vx *= number(c, "x", 0, 1);
            vy *= number(c, "y", 0, 1);
            break;
        case T::PosSet:
            if (has(c, "x")) x = distance(c, "x", 0, 0);
            if (has(c, "y")) y = distance(c, "y", 0, 0);
            break;
        case T::PosAdd:
            x += distance(c, "x", 0, 0) * facing;
            y += distance(c, "y", 0, 0);
            break;
        case T::CtrlSet: ctrl = integer(c, "value", 0) != 0; break;
        case T::Turn: facing = -facing; break;
        case T::HitDef:
            if (!hitDefActive) startHitDef(c);
            break;
        case T::PlaySnd: playSound(c); break;
        case T::StateTypeSet: setStateType(c); break;
        case T::Width: {
            const char* key = has(c, "value") ? "value" : "player";
            extraFront = number(c, key, 0, 0);
            extraBack = number(c, key, 1, 0);
            break;
        }
        case T::SprPriority: sprPriority = integer(c, "value", 0); break;
        case T::LifeAdd: life = std::max(0, life + integer(c, "value", 0)); break;
        case T::PowerAdd: power = std::max(0, std::min(powerMax(), power + integer(c, "value", 0))); break;
        case T::VarSet:
        case T::VarAdd:
        case T::ParentVarSet:
        case T::ParentVarAdd: setVars(c); break;
        case T::NotHitBy: notHitTime = integer(c, "time", 1); break;
        case T::HitBy: break;  // read, not applied
        case T::PosFreeze: posFrozen = integer(c, "value", 1) != 0; break;
        case T::ScreenBound: noScreenBound = integer(c, "value", 0) == 0; break;
        case T::PlayerPush: noPush = integer(c, "value", 1) == 0; break;
        case T::ClearClipboard: clipboard.clear(); break;
        case T::DisplayToClipboard: clipboard = clipboardText(c); break;
        case T::AppendToClipboard:
            clipboard += clipboardText(c);
            if (clipboard.size() > 1024) clipboard.erase(0, clipboard.size() - 1024);
            break;
        case T::AssertSpecial:
            for (const char* key : {"flag", "flag2", "flag3"})
                if (lower(text(c, key)) == "noautoturn") noAutoTurn = true;
            break;
        case T::HitVelSet:
            if (!has(c, "x") || integer(c, "x", 0)) vx = getHit.xvel;
            if (!has(c, "y") || integer(c, "y", 0)) vy = getHit.yvel;
            break;
        case T::EnvShake:
            events.shakeTime = integer(c, "time", 0);
            events.shakeAmplitude = std::abs(static_cast<int>(std::lround(distance(c, "ampl", 0, -4))));
            break;
        case T::SuperPause:
        case T::Pause:
            events.superPause = integer(c, "time", 30);
            if (has(c, "poweradd")) power = std::max(0, std::min(powerMax(), power + integer(c, "poweradd", 0)));
            break;
        case T::TargetState:
            if (target) target->changeState(integer(c, "value", 0), 0);
            break;
        case T::TargetLifeAdd:
            if (target) target->life = std::max(0, target->life + integer(c, "value", 0));
            break;
        case T::TargetFacing:
            if (target) target->facing = integer(c, "value", 1) > 0 ? facing : -facing;
            break;
        case T::TargetBind: bindTarget(c); break;
        case T::FallEnvShake:
            if (getHit.fall) {
                events.shakeTime = 12;
                events.shakeAmplitude = 3;
            }
            break;
        case T::HitFallVel:
            if (getHit.fall) {
                vx = getHit.fallVelX;
                vy = getHit.fallVelY;
            }
            break;
        case T::HitFallDamage:
            if (getHit.fall) {
                life = std::max(0, life - getHit.fallDamage);
                getHit.fallDamage = 0;
            }
            break;
        case T::HitFallSet:
            if (has(c, "value") && integer(c, "value", -1) >= 0) getHit.fall = integer(c, "value", 0) != 0;
            break;
        case T::PalFx:
        case T::AllPalFx:
        case T::BgPalFx: setPalFx(c); break;
        case T::AfterImage: startAfterImage(c); break;
        case T::AfterImageTime:
            afterImage.time = has(c, "time") ? integer(c, "time", 0) : integer(c, "value", 0);
            break;
        case T::Explod:
        case T::ModifyExplod: explod(c); break;
        case T::RemoveExplod: {
            int id = integer(c, "id", -1);
            std::erase_if(explods, [&](const Explod& e) { return id < 0 || e.id == id; });
            break;
        }
        case T::ExplodBindTime: {
            int id = integer(c, "id", -1);
            int time = has(c, "time") ? integer(c, "time", 0) : integer(c, "value", 0);
            for (Explod& e : explods)
                if (id < 0 || e.id == id) e.bindTime = time;
            break;
        }
        case T::Projectile: addProjectile(c); break;
        case T::Helper: addHelper(c); break;
        case T::DestroySelf:
            if (helper) destroyed = true;
            break;
        case T::BindToParent:
        case T::BindToRoot: bindToParentOrRoot(c); break;
        case T::TargetVelSet:
        case T::TargetVelAdd: setTargetVelocity(c); break;
        case T::TargetPowerAdd:
            if (target) target->power = std::clamp(target->power + integer(c, "value", 0), 0, target->powerMax());
            break;
        case T::TargetDrop:
            if (target) target->boundTime = 0;
            target = nullptr;
            break;
        case T::BindToTarget: bindToTarget(c); break;
        case T::HitAdd: hitAdd += integer(c, "value", 0); break;
        case T::ReversalDef: setReversal(c); break;
        case T::HitOverride: setHitOverride(c); break;
        case T::LifeSet:
            life = std::clamp(integer(c, "value", life), 0, static_cast<int>(character.constant("data.life", 1000)));
            break;
        case T::PowerSet: power = std::clamp(integer(c, "value", power), 0, powerMax()); break;
        case T::AttackMulSet: attackMul = number(c, "value", 0, 1); break;
        case T::VarRandom: setVarRandom(c); break;
        case T::VarRangeSet: setVarRange(c); break;
        case T::AngleSet:
        case T::AngleAdd:
        case T::AngleMul: {
            double value = number(c, "value", 0, c.type == ControllerType::AngleMul ? 1 : 0);
            angle = c.type == ControllerType::AngleSet   ? value
                    : c.type == ControllerType::AngleAdd ? angle + value
                                                         : angle * value;
            break;
        }
        case T::AngleDraw:
            angleDraw = true;
            if (has(c, "value")) angle = number(c, "value", 0, angle);
            drawScaleX = number(c, "scale", 0, 1);
            drawScaleY = number(c, "scale", 1, 1);
            break;
        case T::Trans: {
            std::string kind = lower(trim(text(c, "trans")));
            trans = kind.rfind("add", 0) == 0 ? 'A' : kind.rfind("sub", 0) == 0 ? 'S' : 'N';
            transAlpha = kind == "add1" ? 128 : toInt(number(c, "alpha", 0, 256));
            break;
        }
        case T::Offset:
            offsetX = distance(c, "x", 0, 0);
            offsetY = distance(c, "y", 0, 0);
            break;
        case T::EnvColor:
            events.envColor.time = integer(c, "time", 1);
            events.envColor.red = toInt(number(c, "value", 0, 255));
            events.envColor.green = toInt(number(c, "value", 1, 255));
            events.envColor.blue = toInt(number(c, "value", 2, 255));
            events.envColor.under = integer(c, "under", 0) != 0;
            break;
        case T::MakeDust: makeDust(c); break;
        case T::VictoryQuote: victoryQuote = integer(c, "value", -1); break;
        case T::StopSnd:
        case T::SndPan: stopOrPanSound(c); break;
        case T::DefenceMulSet: defence = number(c, "value", 0, 1); break;
        case T::Null:
        case T::ForceFeedback: break;
        case T::Unknown: unsupported.insert("controller " + c.name); break;
    }
}

void Fighter::playSound(const Controller& c) {
    auto it = c.params.find("value");
    if (it == c.params.end()) return;
    std::string raw = trim(it->second.raw);
    if (raw.empty()) return;
    Sound s{&character.sounds, 0, 0};
    if (raw[0] == 'F' || raw[0] == 'f' || raw[0] == 'S' || raw[0] == 's') {
        auto list = splitList(raw.substr(1));
        if (raw[0] == 'F' || raw[0] == 'f') s.owner = events.common;
        s.group = toInt(numberAt(list, 0, 0));
        s.number = toInt(numberAt(list, 1, 0));
    } else {
        s.group = toInt(number(c, "value", 0, 0));
        s.number = toInt(number(c, "value", 1, 0));
    }
    if (!s.owner) return;
    s.player = this;
    s.channel = integer(c, "channel", -1);
    s.lowPriority = integer(c, "lowpriority", 0) != 0;
    s.pan = has(c, "abspan") ? std::clamp(distance(c, "abspan", 0, 0) / 160, -1.0, 1.0)
                             : screenPan(distance(c, "pan", 0, 0));
    s.volume = std::max(0.0, number(c, "volumescale", 0, 100) / 100);
    events.sounds.push_back(s);
}

void Fighter::setStateType(const Controller& c) {
    auto apply = [&](const char* key, char& out) {
        std::string v = text(c, key);
        if (!v.empty()) out = static_cast<char>(std::toupper(static_cast<unsigned char>(v[0])));
    };
    apply("statetype", stateType);
    apply("movetype", moveType);
    apply("physics", physics);
}

std::string Fighter::clipboardText(const Controller& c) {
    auto text = c.params.find("text");
    if (text == c.params.end()) return "";
    std::string format = trim(text->second.raw);
    if (format.size() > 1 && format.front() == '"' && format.back() == '"')
        format = format.substr(1, format.size() - 2);
    std::string out;
    size_t argument = 0;
    for (size_t i = 0; i < format.size(); ++i) {
        char next = i + 1 < format.size() ? format[i + 1] : 0;
        if (format[i] == '\\' && next == 'n') {
            out += '\n';
            ++i;
        } else if (format[i] == '%' && (next == 'd' || next == 'i')) {
            out += std::to_string(toInt(number(c, "params", argument++, 0)));
            ++i;
        } else if (format[i] == '%' && next == 'f') {
            out += std::to_string(number(c, "params", argument++, 0));
            ++i;
        } else {
            out += format[i];
        }
    }
    return out;
}

void Fighter::setVars(const Controller& c) {
    bool add = c.type == ControllerType::VarAdd || c.type == ControllerType::ParentVarAdd;
    bool ofParent = c.type == ControllerType::ParentVarSet || c.type == ControllerType::ParentVarAdd;
    if (ofParent && !parent) return;
    Fighter& owner = ofParent ? *parent : *this;
    auto& vars = owner.vars;
    auto& fvars = owner.fvars;
    auto& sysvars = owner.sysvars;
    auto store = [&](std::map<int, Value>& map, int index, const Value& v) {
        if (add) map[index] = {map[index].v + v.v, map[index].integer && v.integer};
        else map[index] = v;
    };
    for (const auto& p : c.params) {
        if (p.second.values.empty() || !p.second.values[0]) continue;
        const std::string& key = p.first;
        size_t open = key.find('(');
        if (open != std::string::npos) {
            std::string kind = trim(key.substr(0, open));
            auto& map = kind == "fvar" ? fvars : kind == "sysvar" ? sysvars : vars;
            store(map, std::atoi(key.c_str() + open + 1), p.second.values[0]->eval(*this));
        } else if (key == "v" || key == "fv" || key == "sysvar") {
            auto& map = key == "fv" ? fvars : key == "sysvar" ? sysvars : vars;
            store(map, p.second.values[0]->eval(*this).toInt(), {number(c, "value", 0, 0), key != "fv"});
        }
    }
}

void Fighter::bindTarget(const Controller& c) {
    if (target) {
        target->x = x + distance(c, "pos", 0, 0) * facing;
        target->y = y + distance(c, "pos", 1, 0);
        target->vx = target->vy = 0;
        target->boundTime = std::max(1, integer(c, "time", 1)) + 1;  // +1: read before advance() counts it down
    }
}

void Fighter::setPalFx(const Controller& c) {
    PalFx fx;
    fx.time = integer(c, "time", 0);
    for (int i = 0; i < 3; ++i) {
        fx.add[i] = toInt(number(c, "add", i, 0));
        fx.mul[i] = toInt(number(c, "mul", i, 256));
        fx.sinAdd[i] = toInt(number(c, "sinadd", i, 0));
    }
    fx.period = toInt(number(c, "sinadd", 3, 0));
    fx.color = integer(c, "color", 256);
    fx.invert = integer(c, "invertall", 0) != 0;
    (c.type == ControllerType::PalFx      ? palFx
     : c.type == ControllerType::AllPalFx ? events.allPalFx
                                          : events.bgPalFx) = fx;
}

void Fighter::startAfterImage(const Controller& c) {
    AfterImage& a = afterImage;
    a = {};
    a.time = integer(c, "time", 1);
    a.length = std::clamp(integer(c, "length", 20), 1, 60);
    a.timeGap = std::max(1, integer(c, "timegap", 1));
    a.frameGap = std::max(1, integer(c, "framegap", 4));
    std::string trans = lower(trim(text(c, "trans")));
    a.trans = trans.rfind("add", 0) == 0 ? 'A' : trans.rfind("sub", 0) == 0 ? 'S' : 'N';
    a.color = integer(c, "palcolor", 256);
    a.invert = integer(c, "palinvertall", 0) != 0;
    for (int i = 0; i < 3; ++i) {
        a.bright[i] = number(c, "palbright", i, a.bright[i]);
        a.contrast[i] = number(c, "palcontrast", i, a.contrast[i]);
        a.postBright[i] = number(c, "palpostbright", i, a.postBright[i]);
        a.add[i] = number(c, "paladd", i, a.add[i]);
        a.mul[i] = number(c, "palmul", i, a.mul[i]);
    }
}

void Fighter::explod(const Controller& c) {
    bool fresh = c.type == ControllerType::Explod;
    auto apply = [&](Explod& e) {
        auto given = [&](const char* key) { return fresh || has(c, key); };
        if (has(c, "anim")) {
            std::string raw = trim(text(c, "anim"));
            e.common = !raw.empty() && (raw[0] == 'F' || raw[0] == 'f');
            if (e.common) e.anim = toInt(numberAt(splitList(raw.substr(1)), 0, 0));
            else e.anim = integer(c, "anim", 0);
        }
        if (fresh) e.id = integer(c, "id", -1);
        if (given("pos") || has(c, "postype") || has(c, "facing")) {
            std::string where = lower(trim(text(c, "postype")));
            if (where.empty()) where = "p1";
            int side = integer(c, "facing", 1) < 0 ? -1 : 1;
            double px = number(c, "pos", 0, 0);
            double py = number(c, "pos", 1, 0);
            int rx = toInt(number(c, "random", 0, 0));
            int ry = toInt(number(c, "random", 1, 0));
            if (rx > 0) px += randomBelow(rx + 1) - rx / 2.0;
            if (ry > 0) py += randomBelow(ry + 1) - ry / 2.0;
            px *= unit();
            py *= unit();
            e.anchor = nullptr;
            e.screen = false;
            if (where == "p2" || where == "p1") {
                const Fighter* anchor = where == "p2" && opponent ? opponent : this;
                e.anchor = anchor;
                e.offsetX = px;
                e.offsetY = py;
                e.facing = anchor->facing * side;
                e.x = anchor->x + px * anchor->facing;
                e.y = anchor->y + py;
            } else {
                // Screen pixels: x from the named edge, toward the fighter's facing for front and back.
                double width = boundRight - boundLeft;
                bool rightEdge =
                    where == "right" || (where == "front" && facing > 0) || (where == "back" && facing < 0);
                e.screen = true;
                bool relative = where == "front" || where == "back";
                e.facing = relative ? facing * side : side;
                e.x = (rightEdge ? width : 0) + px * (relative ? facing : 1);
                e.y = py;
            }
        }
        if (given("vel")) {
            e.vx = distance(c, "vel", 0, 0);
            e.vy = distance(c, "vel", 1, 0);
        }
        if (given("accel")) {
            e.ax = distance(c, "accel", 0, 0);
            e.ay = distance(c, "accel", 1, 0);
        }
        if (given("vfacing")) e.vfacing = integer(c, "vfacing", 1) < 0 ? -1 : 1;
        if (given("bindtime")) e.bindTime = integer(c, "bindtime", 0);
        if (given("removetime")) e.removeTime = integer(c, "removetime", -2);
        if (given("scale")) {
            e.scaleX = number(c, "scale", 0, 1);
            e.scaleY = number(c, "scale", 1, 1);
        }
        if (given("sprpriority")) e.sprPriority = integer(c, "sprpriority", 0);
        if (given("ontop")) e.onTop = integer(c, "ontop", 0) != 0;
        if (given("removeongethit")) e.removeOnGetHit = integer(c, "removeongethit", 0) != 0;
        if (given("supermovetime")) e.superMoveTime = integer(c, "supermovetime", 0);
        if (given("pausemovetime")) e.pauseMoveTime = integer(c, "pausemovetime", 0);
        if (given("trans")) {
            std::string kind = lower(trim(text(c, "trans")));
            e.trans = kind.rfind("add", 0) == 0 ? 'A' : kind.rfind("sub", 0) == 0 ? 'S' : 'N';
            e.alpha = kind == "add1" ? 128 : toInt(number(c, "alpha", 0, 256));
        }
    };
    if (fresh) {
        if (explods.size() >= 64) explods.erase(explods.begin());
        explods.emplace_back();
        apply(explods.back());
    } else {
        int id = integer(c, "id", -1);
        for (Explod& e : explods)
            if (id < 0 || e.id == id) apply(e);
    }
}

void Fighter::addProjectile(const Controller& c) {
    Projectile p;
    p.hit = readHitDef(c);
    p.id = integer(c, "projid", 0);
    p.anim = p.animNow = integer(c, "projanim", 0);
    p.hitAnim = integer(c, "projhitanim", -1);
    p.removeAnim = integer(c, "projremanim", -1);
    p.cancelAnim = integer(c, "projcancelanim", p.removeAnim);
    p.scaleX = number(c, "projscale", 0, 1);
    p.scaleY = number(c, "projscale", 1, 1);
    p.removeOnHit = integer(c, "projremove", 1) != 0;
    p.removeTime = integer(c, "projremovetime", -1);
    p.vx = distance(c, "velocity", 0, 0);
    p.vy = distance(c, "velocity", 1, 0);
    p.removeVx = distance(c, "remvelocity", 0, 0);
    p.removeVy = distance(c, "remvelocity", 1, 0);
    p.ax = distance(c, "accel", 0, 0);
    p.ay = distance(c, "accel", 1, 0);
    p.mulX = number(c, "velmul", 0, 1);
    p.mulY = number(c, "velmul", 1, 1);
    p.hits = std::max(1, integer(c, "projhits", 1));
    p.missTime = integer(c, "projmisstime", 0);
    p.priority = integer(c, "projpriority", 1);
    p.sprPriority = integer(c, "projsprpriority", 3);
    p.edgeBound = static_cast<int>(distance(c, "projedgebound", 0, 40));
    p.stageBound = static_cast<int>(distance(c, "projstagebound", 0, 40));
    p.heightLow = static_cast<int>(distance(c, "projheightbound", 0, -240));
    p.heightHigh = static_cast<int>(distance(c, "projheightbound", 1, 1));
    p.superMoveTime = integer(c, "supermovetime", 0);
    p.pauseMoveTime = integer(c, "pausemovetime", 0);
    double ox = distance(c, "offset", 0, 0);
    double oy = distance(c, "offset", 1, 0);
    std::string where = lower(trim(text(c, "postype")));
    const Fighter* from = where == "p2" && opponent ? opponent : this;
    p.facing = facing;
    p.x = from->x + ox * from->facing;
    p.y = from->y + oy;
    if (projectiles.size() >= 32) projectiles.erase(projectiles.begin());
    projectiles.push_back(p);
}

void Fighter::addHelper(const Controller& c) {
    std::string where = lower(trim(text(c, "postype")));
    int side = integer(c, "facing", 1) < 0 ? -1 : 1;
    double px = distance(c, "pos", 0, 0);
    double py = distance(c, "pos", 1, 0);
    HelperSpawn h{this, integer(c, "id", 0), integer(c, "stateno", 0),     0,
                  0,    facing * side,       integer(c, "keyctrl", 0) != 0};
    if (where == "p2" && opponent) {
        h.x = opponent->x + px * opponent->facing;
        h.y = opponent->y + py;
        h.facing = opponent->facing * side;
    } else if (where == "front" || where == "back" || where == "left" || where == "right") {
        // From the named edge of the screen, toward the fighter's facing for front and back; y from the ground.
        bool relative = where == "front" || where == "back";
        bool rightEdge = where == "right" || (where == "front" && facing > 0) || (where == "back" && facing < 0);
        h.x = (rightEdge ? boundRight : boundLeft) + px * (relative ? facing : 1);
        h.y = py;
        h.facing = (relative ? facing : 1) * side;
    } else {
        h.x = x + px * facing;
        h.y = y + py;
    }
    events.helpers.push_back(h);
}

void Fighter::bindToParentOrRoot(const Controller& c) {
    Fighter* to = c.type == ControllerType::BindToParent ? parent : root;
    if (to) {
        bindTo = to;
        bindToTime = integer(c, "time", 1);
        bindToX = distance(c, "pos", 0, 0);
        bindToY = distance(c, "pos", 1, 0);
        bindToFacing = integer(c, "facing", 0);
    }
}

void Fighter::setTargetVelocity(const Controller& c) {
    if (target) {
        bool add = c.type == ControllerType::TargetVelAdd;
        if (has(c, "x")) target->vx = (add ? target->vx : 0) + distance(c, "x", 0, 0);
        if (has(c, "y")) target->vy = (add ? target->vy : 0) + distance(c, "y", 0, 0);
    }
}

void Fighter::bindToTarget(const Controller& c) {
    if (target) {
        // pos from the target's feet, or from its size.mid.pos or size.head.pos with postype Mid or Head.
        std::string where = lower(trim(text(c, "pos")));
        double baseX = 0, baseY = 0;
        if (where.find("mid") != std::string::npos || where.find("head") != std::string::npos) {
            std::string key = where.find("mid") != std::string::npos ? "size.mid.pos" : "size.head.pos";
            baseX = target->character.constant(key + ".x", 0) * target->unit();
            baseY = target->character.constant(key + ".y", 0) * target->unit();
        }
        bindTo = target;
        bindToTime = integer(c, "time", 1);
        bindToX = baseX + distance(c, "pos", 0, 0);
        bindToY = baseY + distance(c, "pos", 1, 0);
        bindToFacing = 0;
    }
}

void Fighter::setReversal(const Controller& c) {
    Reversal r;
    r.attr = text(c, "reversal.attr");
    r.p1State = toInt(number(c, "p1stateno", 0, -1));
    r.p2State = toInt(number(c, "p2stateno", 0, -1));
    r.pauseSelf = toInt(number(c, "pausetime", 0, 0));
    r.pauseOther = toInt(number(c, "pausetime", 1, 0));
    r.spark = toInt(number(c, "sparkno", 0, -1));
    std::string sound = trim(text(c, "hitsound"));
    if (!sound.empty()) {
        r.soundOwn = sound[0] == 'S' || sound[0] == 's';
        if (r.soundOwn || sound[0] == 'F' || sound[0] == 'f') sound = sound.substr(1);
        auto list = splitList(sound);
        r.soundGroup = toInt(numberAt(list, 0, -1));
        r.soundNumber = toInt(numberAt(list, 1, 0));
    }
    reversal = r;
    reversalActive = true;
}

void Fighter::setHitOverride(const Controller& c) {
    HitOverrideSlot& slot = hitOverrides[std::clamp(integer(c, "slot", 0), 0, 7)];
    slot.attr = text(c, "attr");
    slot.stateNo = integer(c, "stateno", -1);
    slot.time = integer(c, "time", 1);
    slot.forceAir = integer(c, "forceair", 0) != 0;
}

void Fighter::setVarRandom(const Controller& c) {
    size_t given = has(c, "range") ? splitList(text(c, "range")).size() : 0;
    int low = given >= 2 ? toInt(number(c, "range", 0, 0)) : 0;
    int high = given >= 2 ? toInt(number(c, "range", 1, 1000)) : given == 1 ? toInt(number(c, "range", 0, 1000)) : 1000;
    if (high < low) std::swap(low, high);
    vars[integer(c, "v", 0)] = Value::of(low + randomBelow(high - low + 1));
}

void Fighter::setVarRange(const Controller& c) {
    bool real = has(c, "fvalue");
    auto& map = real ? fvars : vars;
    int first = integer(c, "first", 0);
    int last = integer(c, "last", real ? 39 : 59);
    Value value = real ? Value::real(number(c, "fvalue", 0, 0)) : Value::of(integer(c, "value", 0));
    for (int i = first; i <= last; ++i) map[i] = value;
}

void Fighter::makeDust(const Controller& c) {
    if (time % std::max(1, integer(c, "spacing", 1)) == 0) {
        events.dust.emplace_back(x + distance(c, "pos", 0, 0) * facing, y + distance(c, "pos", 1, 0));
        if (has(c, "pos2"))
            events.dust.emplace_back(x + distance(c, "pos2", 0, 0) * facing, y + distance(c, "pos2", 1, 0));
    }
}

void Fighter::stopOrPanSound(const Controller& c) {
    Sound s{nullptr, 0, 0};
    s.player = this;
    s.channel = integer(c, "channel", -1);
    s.action = c.type == ControllerType::StopSnd ? Sound::Action::Stop : Sound::Action::Pan;
    s.pan = has(c, "abspan") ? std::clamp(distance(c, "abspan", 0, 0) / 160, -1.0, 1.0)
                             : screenPan(distance(c, "pan", 0, 0));
    events.sounds.push_back(s);
}
}
