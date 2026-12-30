// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "match.hpp"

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
    fighters_[0] = std::make_unique<Fighter>(first, events);
    fighters_[1] = std::make_unique<Fighter>(second, events);
    fighters_[0]->opponent = fighters_[1].get();
    fighters_[1]->opponent = fighters_[0].get();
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
    fighters_[0]->reset(bounds.startLeft, 1);
    fighters_[1]->reset(bounds.startRight, -1);
    constrain();
}

void Match::step(uint16_t firstKeys, uint16_t secondKeys) {
    events.sounds.clear();
    if (events.shakeTime > 0) --events.shakeTime;
    events.allPalFx.tick();
    events.bgPalFx.tick();
    if (events.envColor.time > 0) --events.envColor.time;
    for (auto& f : fighters_) f->palFx.tick();
    for (Spark& s : sparks) ++s.age;
    std::erase_if(sparks, [](const Spark& s) { return s.age > 60; });

    bool over = winner >= 0;
    fighters_[0]->readInput(over ? 0 : firstKeys);
    fighters_[1]->readInput(over ? 0 : secondKeys);
    if (superPause > 0) {
        --superPause;
        for (auto& f : fighters_) f->updateExplods(true);
        return;
    }
    for (auto& f : fighters_) f->update(false);
    resolveHits();
    for (auto& f : fighters_) f->advance();
    for (auto& f : fighters_) f->captureAfterImage();
    for (auto& f : fighters_) f->updateExplods(false);
    separate();
    constrain();

    for (const auto& [dustX, dustY] : events.dust) sparks.push_back({dustX, dustY, 0, false, 120, 1, true});
    events.dust.clear();
    if (events.superPause > 0) {
        superPause = events.superPause;
        events.superPause = 0;
    }
    if (winner < 0) {
        if (timer > 0 && timeLimit > 0) --timer;
        bool first = fighters_[0]->life <= 0;
        bool second = fighters_[1]->life <= 0;
        for (auto& f : fighters_)
            if (f->life <= 0) events.sounds.push_back({&f->character.sounds, 11, 0});
        if (first || second) winner = first && second ? 2 : first ? 1 : 0;
        else if (timer == 0 && timeLimit > 0)
            winner = fighters_[0]->life == fighters_[1]->life ? 2 : fighters_[0]->life > fighters_[1]->life ? 0 : 1;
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

void Match::resolveHits() {
    bool hits[2] = {false, false};
    for (int i = 0; i < 2; ++i) {
        Fighter& a = *fighters_[i];
        Fighter& d = *fighters_[1 - i];
        if (!a.hitDefActive || a.hitDefUsed || d.notHitTime > 0 || d.life <= 0) continue;
        const std::string& flag = a.hitDef.hitFlag;
        auto has = [&](char c) { return flag.find(c) != std::string::npos; };
        if (d.stateType == 'S' && !has('H') && !has('M')) continue;
        if (d.stateType == 'C' && !has('L') && !has('M')) continue;
        bool falling = d.stateType == 'A' && d.moveType == 'H' && d.getHit.fall;
        if (d.stateType == 'A' && !has(falling ? 'F' : 'A')) continue;
        if (falling && a.hitDef.juggle > d.jugglePoints) continue;
        if (d.stateType == 'L' && !has('D')) continue;
        hits[i] = overlaps(a, d);
    }
    if (hits[0] && hits[1]) {
        // Both hit on the same tick: the higher priority wins. On equal priorities two Hit types trade
        // hits, Hit beats Miss, and any other pair misses. A HitDef that misses stays active.
        const HitDef& first = fighters_[0]->hitDef;
        const HitDef& second = fighters_[1]->hitDef;
        if (first.priority != second.priority) {
            hits[first.priority > second.priority ? 1 : 0] = false;
        } else {
            hits[0] = first.priorityType == 'H' && (second.priorityType == 'H' || second.priorityType == 'M');
            hits[1] = second.priorityType == 'H' && (first.priorityType == 'H' || first.priorityType == 'M');
        }
    }
    for (int i = 0; i < 2; ++i)
        if (hits[i]) applyHit(*fighters_[i], *fighters_[1 - i], guards(*fighters_[1 - i], fighters_[i]->hitDef));
}

void Match::applyHit(Fighter& a, Fighter& d, bool guarded) {
    HitDef h = a.hitDef;
    a.hitDefUsed = true;
    std::erase_if(d.explods, [](const Explod& e) { return e.removeOnGetHit; });
    a.moveContact = true;
    a.moveHit = !guarded;
    a.moveGuarded = guarded;
    if (!guarded) ++landed[&a == fighters_[0].get() ? 0 : 1];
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
    Fighter& a = *fighters_[0];
    Fighter& b = *fighters_[1];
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
    Fighter& a = *fighters_[0];
    Fighter& b = *fighters_[1];
    double half = bounds.halfScreen;
    double middle = (a.x + b.x) / 2;
    camera = std::max(bounds.left, std::min(bounds.right, middle));
    double left = camera - half;
    double right = camera + half;
    for (auto& f : fighters_) {
        f->boundLeft = left;
        f->boundRight = right;
        if (f->noScreenBound) continue;
        double margin = 10 + f->widthBack();
        f->x = std::max(left + margin, std::min(right - margin, f->x));
    }
}

}
