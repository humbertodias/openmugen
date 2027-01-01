// SPDX-License-Identifier: MIT

#include <mugen/game/match.hpp>

#include <algorithm>
#include <cmath>

namespace om {

namespace {

// A frame's box in the world, for something at (x, y) facing that way and drawn at that scale.
Box place(const Box& b, double x, double y, int facing, const Frame& frame, double scaleX = 1, double scaleY = 1) {
    double flip = frame.flipH ? -1 : 1;
    double a = x + b.x1 * flip * facing * scaleX;
    double c = x + b.x2 * flip * facing * scaleX;
    return {std::min(a, c), y + b.y1 * scaleY, std::max(a, c), y + b.y2 * scaleY};
}

Box place(const Box& b, const Fighter& f, const Frame& frame) {
    return place(b, f.x, f.y, f.facing, frame, f.scaleX(), f.scaleY());
}

bool meet(const std::vector<Box>& first, const std::vector<Box>& second, auto placeFirst, auto placeSecond) {
    for (const Box& one : first) {
        Box a = placeFirst(one);
        for (const Box& other : second) {
            Box b = placeSecond(other);
            if (a.x1 < b.x2 && a.x2 > b.x1 && a.y1 < b.y2 && a.y2 > b.y1) return true;
        }
    }
    return false;
}

const Frame* projectileFrame(const Fighter& owner, const Projectile& p, Frame& out) {
    const Animation* a = owner.animation(p.animNow);
    if (!a || a->frames.empty()) return nullptr;
    out = a->sample(p.animTick);
    return &out;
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
    zoom = std::clamp(bounds.startZoom, bounds.zoomOut, bounds.zoomIn);
    timer = timeLimit;
    superPause = koTime = 0;
    winner = -1;
    sparks.clear();
    landed[0] = landed[1] = 0;
    events = {};
    events.common = common_;
    events.commonAnimations = commonAnimations_;
    events.entities = &entities_;
    entities_.resize(players_);
    entities_[0]->reset(bounds.startLeft, 1);
    entities_[1]->reset(bounds.startRight, -1);
    entities_[0]->playerId = 1;
    entities_[1]->playerId = 2;
    for (int side = 0; side < 2; ++side) {
        Fighter* p = partner(side);
        if (!p) continue;
        double start = side == 0 ? bounds.partnerLeft : bounds.partnerRight;
        if (std::isnan(start)) start = side == 0 ? bounds.startLeft - 30 : bounds.startRight + 30;
        p->reset(start, side == 0 ? 1 : -1);
        p->playerId = 3 + side;
    }
    nextPlayerId_ = 5;
    chooseOpponents();
    constrain();
}

void Match::addPartner(const Character& character, int side) {
    if (partner_[side] >= 0) return;
    entities_.resize(players_);
    auto f = std::make_unique<Fighter>(character, events);
    f->side = side;
    partner_[side] = players_++;
    entities_.push_back(std::move(f));
    reset();
}

bool Match::teamDown(int side) const {
    for (int i = 0; i < players_; ++i)
        if (entities_[i]->side == side && entities_[i]->life > 0) return false;
    return true;
}

int Match::teamLife(int side) const {
    int total = 0;
    for (int i = 0; i < players_; ++i)
        if (entities_[i]->side == side) total += std::max(0, entities_[i]->life);
    return total;
}

// Each player faces the nearest standing player of the other team (any one when all are down);
// helpers follow their player.
void Match::chooseOpponents() {
    for (int i = 0; i < players_; ++i) {
        Fighter& me = *entities_[i];
        Fighter* best = nullptr;
        for (int j = 0; j < players_; ++j) {
            Fighter& other = *entities_[j];
            if (other.side == me.side) continue;
            auto rank = [&](const Fighter& f) { return std::pair(f.life <= 0, std::fabs(f.x - me.x)); };
            if (!best || rank(other) < rank(*best)) best = &other;
        }
        me.opponent = best;
    }
    for (size_t i = players_; i < entities_.size(); ++i) entities_[i]->opponent = entities_[i]->player().opponent;
}

void Match::step(uint16_t firstKeys, uint16_t secondKeys) {
    if (!inspector) return tick(firstKeys, secondKeys);
    std::vector<Inspection> inspections(static_cast<size_t>(players_));
    std::vector<Variables> before(inspections.size());
    for (size_t i = 0; i < inspections.size(); ++i) {
        entities_[i]->inspection = &inspections[i];
        before[i] = {entities_[i]->vars, entities_[i]->fvars, entities_[i]->sysvars};
    }
    tick(firstKeys, secondKeys);
    for (size_t i = 0; i < inspections.size(); ++i) {
        Fighter& f = *entities_[i];
        f.inspection = nullptr;
        Inspection& inspection = inspections[i];
        inspection.state = f.stateNo;
        inspection.previousState = f.prevStateNo;
        inspection.time = f.time;
        inspection.changes = changedVariables(before[i], {f.vars, f.fvars, f.sysvars});
        inspector(f, inspection);
    }
}

void Match::tick(uint16_t firstKeys, uint16_t secondKeys) {
    events.sounds.clear();
    hits.clear();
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
    for (int side = 0; side < 2; ++side)
        if (Fighter* p = partner(side)) p->readInput(over ? 0 : partnerKeys[side]);
    chooseOpponents();
    for (size_t i = players_; i < entities_.size(); ++i) {
        Fighter& h = *entities_[i];
        h.readInput(over || !h.keyCtrl ? 0 : h.side == 0 ? firstKeys : secondKeys);
    }
    if (superPause > 0) {
        --superPause;
        for (auto& f : entities_) f->updateExplods(true);
        for (auto& f : entities_) f->updateProjectiles(true, stageLeft(), stageRight());
        return;
    }
    for (auto& f : entities_) f->update(false);
    for (auto& f : entities_) {
        landed[f->side] += f->hitAdd;
        f->hitAdd = 0;
    }
    resolveHits();
    resolveProjectiles();
    for (auto& f : entities_) f->advance();
    for (auto& f : entities_) f->applyBind();
    spawnHelpers();  // after advance, so a new helper's first update still sees Time = 0
    for (auto& f : entities_) f->captureAfterImage();
    for (auto& f : entities_) f->updateExplods(false);
    for (auto& f : entities_) f->updateProjectiles(false, stageLeft(), stageRight());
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
        for (int i = 0; i < players_; ++i) {
            Fighter& f = *entities_[i];
            if (f.life <= 0 && !f.knockedOut) events.sounds.push_back({&f.character.sounds, 11, 0});
            f.knockedOut = f.life <= 0;
        }
        bool first = teamDown(0);
        bool second = teamDown(1);
        int left = teamLife(0);
        int right = teamLife(1);
        if (first || second) winner = first && second ? 2 : first ? 1 : 0;
        else if (timer == 0 && timeLimit > 0) winner = left == right ? 2 : left > right ? 0 : 1;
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
        if (entities_.size() >= static_cast<size_t>(players_) + 56) break;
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
    return a.hitDefActive && !a.hitDefUsed && canHit(a.hitDef, a.side, d) && overlaps(a, d);
}

// Whether a HitDef from that side may hit d as d is now, wherever it comes from.
bool Match::canHit(const HitDef& h, int side, const Fighter& d) const {
    if (side == d.side || d.notHitTime > 0 || d.life <= 0) return false;
    const std::string& flag = h.hitFlag;
    auto has = [&](char c) { return flag.find(c) != std::string::npos; };
    if (d.stateType == 'S' && !has('H') && !has('M')) return false;
    if (d.stateType == 'C' && !has('L') && !has('M')) return false;
    bool falling = d.stateType == 'A' && d.moveType == 'H' && d.getHit.fall;
    if (d.stateType == 'A' && !has(falling ? 'F' : 'A')) return false;
    if (falling && h.juggle > d.jugglePoints) return false;
    return d.stateType != 'L' || has('D');
}

// Projectiles meeting the other side's cancel by projpriority: equal ones both, otherwise the lower one,
// and the higher loses a point. Then each may hit one fighter of the other side.
void Match::resolveProjectiles() {
    for (auto& owner : entities_) {
        for (Projectile& p : owner->projectiles) {
            if (p.ending || p.hits <= 0 || p.missTimer > 0 || p.hitPause > 0) continue;
            Frame pf;
            const Frame* mine = projectileFrame(*owner, p, pf);
            if (!mine) continue;
            double mineUnit = owner->unit();
            auto placeMine = [&](const Box& b) {
                return place(b, p.x, p.y, p.facing, *mine, p.scaleX * mineUnit, p.scaleY * mineUnit);
            };
            for (auto& other : entities_) {
                if (other->side == owner->side || p.ending) continue;
                for (Projectile& q : other->projectiles) {
                    if (q.ending) continue;
                    Frame qf;
                    const Frame* theirs = projectileFrame(*other, q, qf);
                    if (!theirs) continue;
                    auto placeTheirs = [&](const Box& b) {
                        double theirUnit = other->unit();
                        return place(b, q.x, q.y, q.facing, *theirs, q.scaleX * theirUnit, q.scaleY * theirUnit);
                    };
                    std::vector<Box> all = theirs->attack;
                    all.insert(all.end(), theirs->body.begin(), theirs->body.end());
                    if (!meet(mine->attack, all, placeMine, placeTheirs)) continue;
                    if (p.priority == q.priority) {
                        owner->endProjectile(p, p.cancelAnim);
                        other->endProjectile(q, q.cancelAnim);
                    } else {
                        bool mineWins = p.priority > q.priority;
                        if (mineWins) other->endProjectile(q, q.cancelAnim);
                        else owner->endProjectile(p, p.cancelAnim);
                        --(mineWins ? p : q).priority;
                    }
                    if (p.ending) break;
                }
            }
            if (p.ending) continue;
            for (auto& d : entities_) {
                if (!canHit(p.hit, owner->side, *d)) continue;
                const Frame* body = d->frame();
                if (!body) continue;
                auto placeBody = [&](const Box& b) { return place(b, *d, *body); };
                if (!meet(mine->attack, body->body, placeMine, placeBody)) continue;
                bool guarded = guards(*d, p.hit);
                hurt(*owner, p.hit, p.x, p.y, p.facing, *d, guarded);
                owner->projectileContact(p.id, guarded);
                --p.hits;
                p.missTimer = p.missTime;
                p.hitPause = p.hit.pauseSelf;
                break;
            }
        }
    }
}

// An attack meeting a ReversalDef (attack box against attack box) goes back to its attacker.
void Match::resolveReversals() {
    for (auto& a : entities_) {
        if (!a->hitDefActive || a->hitDefUsed) continue;
        const Frame* attack = a->frame();
        if (!attack) continue;
        for (auto& d : entities_) {
            if (d->side == a->side || !d->reversalActive || !attrMatches(a->hitDef.attr, d->reversal.attr)) continue;
            const Frame* guard = d->frame();
            if (!guard) continue;
            auto placeAttack = [&](const Box& b) { return place(b, *a, *attack); };
            auto placeGuard = [&](const Box& b) { return place(b, *d, *guard); };
            if (!meet(attack->attack, guard->attack, placeAttack, placeGuard)) continue;
            const Reversal r = d->reversal;
            // The states first: changing state clears the flags set after it.
            if (r.p2State >= 0) a->changeState(r.p2State, 0);
            if (r.p1State >= 0) d->changeState(r.p1State);
            a->hitDefUsed = true;
            a->moveReversed = true;
            a->ctrl = false;
            a->hitShake = r.pauseOther;
            d->reversalActive = false;
            d->moveContact = d->moveHit = true;
            d->target = a.get();
            d->hitPause = r.pauseSelf;
            if (r.spark >= 0) sparks.push_back({a->x, a->y - 40, 0, false, r.spark, d->facing});
            const SoundFile* sounds = r.soundOwn || !events.common ? &d->character.sounds : events.common;
            if (r.soundGroup >= 0) events.sounds.push_back({sounds, r.soundGroup, r.soundNumber});
            break;
        }
    }
}

void Match::resolveHits() {
    resolveReversals();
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
    a.hitDefUsed = true;
    a.moveContact = true;
    a.moveHit = !guarded;
    a.moveGuarded = guarded;
    a.target = &d;
    a.hitPause = a.hitDef.pauseSelf;
    hurt(a, a.hitDef, a.x, a.y, a.facing, d, guarded);
    if (a.hitDef.p1State >= 0) a.changeState(a.hitDef.p1State);
    double wall = d.facing > 0 ? d.x - d.boundLeft : d.boundRight - d.x;
    if (wall < 30 && a.stateType != 'A') a.vx = d.getHit.xvel * 0.7;
}

// What a hit does to its victim d, from attacker a's HitDef h coming from (x, y) facing that way.
void Match::hurt(Fighter& a, const HitDef& h, double fromX, double fromY, int fromFacing, Fighter& d, bool guarded) {
    std::erase_if(d.explods, [](const Explod& e) { return e.removeOnGetHit; });
    if (!guarded) ++landed[a.side];

    const HitOverrideSlot* override = nullptr;
    for (const HitOverrideSlot& slot : d.hitOverrides)
        if (!guarded && !override && slot.time != 0 && slot.stateNo >= 0 && attrMatches(h.attr, slot.attr))
            override = &slot;
    bool air = d.stateType == 'A' || d.stateType == 'L' || (override && override->forceAir);
    // A fighter hit while falling pays the move's juggle points; any other hit starts a new juggle.
    bool juggled = d.stateType == 'A' && d.moveType == 'H' && d.getHit.fall;
    if (juggled && !guarded) d.jugglePoints -= h.juggle;
    else d.jugglePoints = static_cast<int>(d.character.constant("data.airjuggle"));
    int damage =
        static_cast<int>((guarded ? h.guardDamage : h.damage) * a.attackMul * d.defence *
                         a.character.constant("data.attack") / std::max(1.0, d.character.constant("data.defence")));
    d.life = std::max(noKnockout ? 1 : 0, d.life - damage);
    d.power = std::min(d.powerMax(), d.power + damage / 2);
    d.getHit = {};
    d.getHit.damage = damage;
    d.getHit.guarded = guarded;
    d.getHit.chainId = h.chainId;
    d.getHit.fallShakePhase = h.fallShakePhase;
    d.getHit.animType = h.animType;
    d.getHit.groundType = h.groundType;
    d.getHit.slideTime = h.slideTime;
    d.hitShake = h.pauseOther;
    d.hitPause = 0;
    d.facing = fromX >= d.x ? 1 : -1;
    d.ctrl = false;

    int sparkSide = fromFacing;
    sparks.push_back({d.x - sparkSide * d.widthFront() + h.sparkX * sparkSide, fromY + h.sparkY, 0, guarded,
                      guarded ? h.guardSpark : h.spark, sparkSide});
    hits.push_back({sparks.back().x, sparks.back().y, damage, guarded, a.side + 1});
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
        if (override) d.changeState(override->stateNo, 0);
        else if (h.p2State >= 0) d.changeState(h.p2State, 0);
        else if (h.groundType == 3 && !air) d.changeState(5070, 0);
        else d.changeState(launched ? 5020 : d.stateType == 'C' ? 5010 : 5000, 0);
    }
}

// Players of opposite teams push each other apart; knocked out ones still take room.
void Match::separate() {
    for (int i = 0; i < players_; ++i)
        for (int j = i + 1; j < players_; ++j)
            if (entities_[i]->side != entities_[j]->side) push(*entities_[i], *entities_[j]);
}

void Match::push(Fighter& a, Fighter& b) {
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

// The camera centred on middle, kept from showing past the stage's edges at that zoom.
double Match::cameraAt(double middle, double atZoom) const {
    double half = bounds.halfScreen / atZoom;
    double low = stageLeft() + half;
    double high = stageRight() - half;
    return low > high ? (low + high) / 2 : std::clamp(middle, low, high);
}

void Match::constrain() {
    double low = entities_[0]->x, high = low;
    for (int i = 0; i < players_; ++i) {
        low = std::min(low, entities_[i]->x);
        high = std::max(high, entities_[i]->x);
    }
    // The players may move apart as far as the widest view shows.
    double half = bounds.halfScreen / bounds.zoomOut;
    double widest = cameraAt((low + high) / 2, bounds.zoomOut);
    double left = widest - half;
    double right = widest + half;
    for (auto& f : entities_) {
        if (f->noScreenBound) continue;
        double margin = 10 + f->widthBack();
        f->x = std::max(left + margin, std::min(right - margin, f->x));
    }
    // Zooms out at once, so nobody leaves the screen, and back in gradually.
    constexpr double room = 60;  // kept between a player and the screen's edge while zooming
    low = high = entities_[0]->x;  // again, now that everybody is inside the widest view
    for (int i = 1; i < players_; ++i) {
        low = std::min(low, entities_[i]->x);
        high = std::max(high, entities_[i]->x);
    }
    double wanted = std::clamp(bounds.halfScreen / ((high - low) / 2 + room), bounds.zoomOut, bounds.zoomIn);
    zoom = wanted < zoom ? wanted : std::min(wanted, zoom + 0.01);
    camera = cameraAt((low + high) / 2, zoom);
    for (auto& f : entities_) {
        f->boundLeft = camera - bounds.halfScreen / zoom;
        f->boundRight = camera + bounds.halfScreen / zoom;
    }
}

}
