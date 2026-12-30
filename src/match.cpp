// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "match.hpp"

#include <algorithm>
#include <cmath>

namespace om {

namespace {

Box place(const Box& b, const Fighter& f, const Frame& frame) {
    double flip = frame.flipH ? -1 : 1;
    double a = f.x + b.x1 * flip * f.facing;
    double c = f.x + b.x2 * flip * f.facing;
    return {std::min(a, c), f.y + b.y1, std::max(a, c), f.y + b.y2};
}

}

bool overlaps(const Fighter& attacker, const Fighter& defender) {
    const Frame* a = attacker.frame();
    const Frame* d = defender.frame();
    if (!a || !d) return false;
    for (const Box& hit : a->attack) {
        Box h = place(hit, attacker, *a);
        for (const Box& body : d->body) {
            Box b = place(body, defender, *d);
            if (h.x1 < b.x2 && h.x2 > b.x1 && h.y1 < b.y2 && h.y2 > b.y1) return true;
        }
    }
    return false;
}

Match::Match(const Character& first, const Character& second, Bounds b) : bounds(b) {
    entities_.push_back(std::make_unique<Fighter>(first, events));
    entities_.push_back(std::make_unique<Fighter>(second, events));
    entities_[0]->opponent = entities_[1].get();
    entities_[1]->opponent = entities_[0].get();
    entities_[1]->side = 1;
    reset();
}

void Match::reset() {
    camera = 0;
    timer = timeLimit;
    superPause = koTime = 0;
    winner = -1;
    sparks.clear();
    landed[0] = landed[1] = 0;
    events = {};
    events.common = common_;
    events.commonAnimations = commonAnimations_;
    events.entities = &entities_;
    entities_.resize(2);
    entities_[0]->reset(bounds.startLeft, 1);
    entities_[1]->reset(bounds.startRight, -1);
    entities_[0]->playerId = 1;
    entities_[1]->playerId = 2;
    nextPlayerId_ = 3;
    constrain();
}

void Match::step(uint16_t firstKeys, uint16_t secondKeys) {
    events.sounds.clear();
    if (events.shakeTime > 0) --events.shakeTime;
    events.allPalFx.tick();
    events.bgPalFx.tick();
    if (events.envColor.time > 0) --events.envColor.time;
    for (auto& f : entities_) f->palFx.tick();
    for (Spark& s : sparks) ++s.age;
    std::erase_if(sparks, [](const Spark& s) { return s.age > 60; });

    bool over = winner >= 0;
    entities_[0]->readInput(over ? 0 : firstKeys);
    entities_[1]->readInput(over ? 0 : secondKeys);
    for (size_t i = 2; i < entities_.size(); ++i) {
        Fighter& h = *entities_[i];
        h.readInput(over || !h.keyCtrl ? 0 : h.side == 0 ? firstKeys : secondKeys);
    }
    if (superPause > 0) {
        --superPause;
        for (auto& f : entities_) f->updateExplods(true);
        return;
    }
    for (auto& f : entities_) f->update(false);
    resolveHits();
    for (auto& f : entities_) f->advance();
    for (auto& f : entities_) f->applyBind();
    spawnHelpers();  // after advance, so a new helper's first update still sees Time = 0
    for (auto& f : entities_) f->captureAfterImage();
    for (auto& f : entities_) f->updateExplods(false);
    separate();
    constrain();

    removeDestroyed();
    for (const auto& [dustX, dustY] : events.dust) sparks.push_back({dustX, dustY, 0, false, 120, 1, true});
    events.dust.clear();
    if (events.superPause > 0) {
        superPause = events.superPause;
        events.superPause = 0;
    }
    if (winner < 0) {
        if (timer > 0 && timeLimit > 0) --timer;
        bool first = entities_[0]->life <= 0;
        bool second = entities_[1]->life <= 0;
        for (int i = 0; i < 2; ++i)
            if (entities_[i]->life <= 0) events.sounds.push_back({&entities_[i]->character.sounds, 11, 0});
        if (first || second) winner = first && second ? 2 : first ? 1 : 0;
        else if (timer == 0 && timeLimit > 0)
            winner = entities_[0]->life == entities_[1]->life ? 2 : entities_[0]->life > entities_[1]->life ? 0 : 1;
    } else {
        ++koTime;
    }
}

bool Match::guards(const Fighter& d, const HitDef& hit) const {
    if (!(d.input.current() & KeyBack)) return false;
    bool guardState = d.stateNo >= 120 && d.stateNo <= 155;
    if (!d.ctrl && !guardState) return false;
    const std::string& flag = hit.guardFlag;
    auto has = [&](char c) { return flag.find(c) != std::string::npos; };
    if (d.stateType == 'A') return has('A');
    if (d.input.current() & KeyDown) return has('L') || has('M');
    return has('H') || has('M');
}

// Up to 56 helpers at once, as their requests came; each runs its player's character from stateno.
void Match::spawnHelpers() {
    std::vector<HelperSpawn> requests;
    requests.swap(events.helpers);
    for (const HelperSpawn& h : requests) {
        if (entities_.size() >= 2 + 56) break;
        Fighter& player = h.parent->player();
        auto f = std::make_unique<Fighter>(player.character, events);
        f->reset(h.x, h.facing);
        f->y = h.y;
        f->helper = true;
        f->parent = h.parent;
        f->root = &player;
        f->helperId = h.id;
        f->playerId = nextPlayerId_++;
        f->side = player.side;
        f->opponent = player.opponent;
        f->keyCtrl = h.keyCtrl;
        f->boundLeft = player.boundLeft;
        f->boundRight = player.boundRight;
        f->changeState(h.stateNo);
        entities_.push_back(std::move(f));
    }
}

// Takes out the helpers that ran DestroySelf, and every reference to them.
void Match::removeDestroyed() {
    auto gone = [](const Fighter* f) { return f && f->destroyed; };
    if (std::none_of(entities_.begin(), entities_.end(), [&](const auto& f) { return gone(f.get()); })) return;
    for (auto& f : entities_) {
        if (gone(f->target)) f->target = nullptr;
        if (gone(f->parent)) f->parent = nullptr;
        if (gone(f->bindTo)) f->bindTo = nullptr;
        for (Explod& e : f->explods)
            if (gone(e.anchor)) e.anchor = nullptr;
    }
    std::erase_if(entities_, [&](const auto& f) { return gone(f.get()); });
}

// Whether a's HitDef reaches d this tick, before priorities and guarding.
bool Match::reaches(const Fighter& a, const Fighter& d) const {
    if (a.side == d.side) return false;
    if (!a.hitDefActive || a.hitDefUsed || d.notHitTime > 0 || d.life <= 0) return false;
    const std::string& flag = a.hitDef.hitFlag;
    auto has = [&](char c) { return flag.find(c) != std::string::npos; };
    if (d.stateType == 'S' && !has('H') && !has('M')) return false;
    if (d.stateType == 'C' && !has('L') && !has('M')) return false;
    bool falling = d.stateType == 'A' && d.moveType == 'H' && d.getHit.fall;
    if (d.stateType == 'A' && !has(falling ? 'F' : 'A')) return false;
    if (falling && a.hitDef.juggle > d.jugglePoints) return false;
    if (d.stateType == 'L' && !has('D')) return false;
    return overlaps(a, d);
}

void Match::resolveHits() {
    struct Hit {
        Fighter* attacker;
        Fighter* defender;
        bool lands;
    };
    std::vector<Hit> hits;
    for (auto& a : entities_)
        for (auto& d : entities_)
            if (reaches(*a, *d)) hits.push_back({a.get(), d.get(), true});
    // Two fighters hitting each other on the same tick: the higher priority wins. On equal priorities two
    // Hit types trade hits, Hit beats Miss, and any other pair misses. A HitDef that misses stays active.
    for (Hit& h : hits) {
        auto back = std::find_if(hits.begin(), hits.end(),
                                 [&](const Hit& o) { return o.attacker == h.defender && o.defender == h.attacker; });
        if (back == hits.end()) continue;
        const HitDef& mine = h.attacker->hitDef;
        const HitDef& theirs = h.defender->hitDef;
        if (mine.priority != theirs.priority) h.lands = mine.priority > theirs.priority;
        else h.lands = mine.priorityType == 'H' && (theirs.priorityType == 'H' || theirs.priorityType == 'M');
    }
    for (const Hit& h : hits)
        if (h.lands && !h.attacker->hitDefUsed)
            applyHit(*h.attacker, *h.defender, guards(*h.defender, h.attacker->hitDef));
}

void Match::applyHit(Fighter& a, Fighter& d, bool guarded) {
    HitDef h = a.hitDef;
    a.hitDefUsed = true;
    std::erase_if(d.explods, [](const Explod& e) { return e.removeOnGetHit; });
    a.moveContact = true;
    a.moveHit = !guarded;
    a.moveGuarded = guarded;
    if (!guarded) ++landed[a.side];
    a.target = &d;
    a.hitPause = h.pauseSelf;

    bool air = d.stateType == 'A' || d.stateType == 'L';
    // A fighter hit while falling pays the move's juggle points; any other hit starts a new juggle.
    bool juggled = d.stateType == 'A' && d.moveType == 'H' && d.getHit.fall;
    if (juggled && !guarded) d.jugglePoints -= h.juggle;
    else d.jugglePoints = static_cast<int>(d.character.constant("data.airjuggle", 15));
    int damage = static_cast<int>((guarded ? h.guardDamage : h.damage) * a.attackMul * d.defence);
    d.life = std::max(noKnockout ? 1 : 0, d.life - damage);
    d.power = std::min(3000, d.power + damage / 2);
    d.getHit = {};
    d.getHit.damage = damage;
    d.getHit.guarded = guarded;
    d.getHit.animType = h.animType;
    d.getHit.groundType = h.groundType;
    d.getHit.slideTime = h.slideTime;
    d.hitShake = h.pauseOther;
    d.hitPause = 0;
    d.facing = a.x >= d.x ? 1 : -1;
    d.ctrl = false;

    int sparkSide = a.facing;
    sparks.push_back({d.x - sparkSide * d.widthFront() + h.sparkX * sparkSide, a.y + h.sparkY, 0, guarded,
                      guarded ? h.guardSpark : h.spark, sparkSide});
    int group = guarded ? h.guardSoundGroup : h.hitSoundGroup;
    int number = guarded ? h.guardSoundNumber : h.hitSoundNumber;
    bool own = guarded ? h.guardSoundOwn : h.hitSoundOwn;
    const SoundFile* source = own || !events.common ? &a.character.sounds : events.common;
    if (group >= 0) events.sounds.push_back({source, group, number});

    bool airborne = d.stateType == 'A';
    bool knockedOut = d.life <= 0;
    if (guarded && !knockedOut) {
        d.getHit.hitTime = h.guardHitTime;
        d.getHit.slideTime = h.guardSlideTime;
        d.getHit.ctrlTime = airborne ? h.airGuardCtrlTime : h.guardCtrlTime;
        d.getHit.xvel = airborne ? h.airVelX * 0.6 : h.guardVelX;
        d.getHit.yvel = airborne ? h.airVelY * 0.4 : 0;
        d.changeState(airborne ? 154 : d.input.current() & KeyDown ? 152 : 150, 0);
    } else {
        bool launched = air || h.groundVelY != 0 || knockedOut || h.fall;
        d.getHit.fall = h.fall || knockedOut || (launched && h.groundVelY != 0);
        d.getHit.hitTime = launched ? h.airHitTime : h.groundHitTime;
        d.getHit.fallVelY = h.fallVelY;
        d.getHit.fallVelX = h.fallKeepX ? (air ? h.airVelX : h.groundVelX) : h.fallVelX;
        d.getHit.fallDamage = h.fallDamage;
        d.getHit.yaccel = h.yaccel;
        d.getHit.fallRecover = h.fallRecover;
        d.getHit.fallRecoverTime = h.fallRecoverTime;
        d.getHit.xvel = air ? h.airVelX : h.groundVelX;
        d.getHit.yvel = air ? h.airVelY : h.groundVelY;
        if (launched && d.getHit.yvel == 0) d.getHit.yvel = h.airVelY != 0 ? h.airVelY : -4;
        if (h.p2State >= 0) d.changeState(h.p2State, 0);
        else if (h.groundType == 3 && !air) d.changeState(5070, 0);
        else d.changeState(launched ? 5020 : d.stateType == 'C' ? 5010 : 5000, 0);
    }
    if (h.p1State >= 0) a.changeState(h.p1State);

    double wall = d.facing > 0 ? d.x - d.boundLeft : d.boundRight - d.x;
    if (wall < 30 && a.stateType != 'A') a.vx = d.getHit.xvel * 0.7;
}

void Match::separate() {
    Fighter& a = *entities_[0];
    Fighter& b = *entities_[1];
    if (a.noPush || b.noPush) return;
    if (a.y > b.y + 60 || b.y > a.y + 60) return;
    double direction = a.x <= b.x ? 1 : -1;
    double gapA = direction * a.facing > 0 ? a.widthFront() : a.widthBack();
    double gapB = -direction * b.facing > 0 ? b.widthFront() : b.widthBack();
    double overlap = gapA + gapB - std::fabs(b.x - a.x);
    if (overlap <= 0) return;
    a.x -= direction * overlap / 2;
    b.x += direction * overlap / 2;
}

void Match::constrain() {
    Fighter& a = *entities_[0];
    Fighter& b = *entities_[1];
    double half = bounds.halfScreen;
    double middle = (a.x + b.x) / 2;
    camera = std::max(bounds.left, std::min(bounds.right, middle));
    double left = camera - half;
    double right = camera + half;
    for (auto& f : entities_) {
        f->boundLeft = left;
        f->boundRight = right;
        if (f->noScreenBound) continue;
        double margin = 10 + f->widthBack();
        f->x = std::max(left + margin, std::min(right - margin, f->x));
    }
}

}
