// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <limits>
#include <memory>
#include <vector>

#include "fighter.hpp"

namespace om {

struct Spark {
    double x;
    double y;
    int age;
    bool guarded;
    int anim;
    int facing;
    bool dust = false;  // from MakeDust: drawn as a puff when fightfx.air has no animation for it
};

struct Bounds {
    double left = -200;
    double right = 200;
    double halfScreen = 160;
    double startLeft = -70;
    double startRight = 70;
    // Where the partners (P3 on the left team, P4 on the right) start; NaN: 30 pixels behind their leader.
    double partnerLeft = std::numeric_limits<double>::quiet_NaN();
    double partnerRight = std::numeric_limits<double>::quiet_NaN();
    double zoomIn = 1;   // the closest the camera gets, 1 or more
    double zoomOut = 1;  // the furthest, 1 or less
    double startZoom = 1;
};

class Match {
public:
    Match(const Character& first, const Character& second, Bounds bounds = {});

    void step(uint16_t firstKeys, uint16_t secondKeys);
    void reset();
    // A second player for that team (Simul), fighting beside its leader; call before the round starts.
    void addPartner(const Character& character, int side);

    Fighter& fighter(int i) { return *entities_[i]; }  // the team leaders: 0 and 1
    const Fighter& fighter(int i) const { return *entities_[i]; }
    Fighter* partner(int side) { return partner_[side] < 0 ? nullptr : entities_[partner_[side]].get(); }
    int players() const { return players_; }  // leaders and partners, before the helpers
    bool teamDown(int side) const;            // every player of that team is knocked out
    int teamLife(int side) const;
    uint16_t partnerKeys[2] = {0, 0};          // the partners' keys for the next step
    // The players first (leaders, then partners), then everything else that fights (helpers).
    const std::vector<std::unique_ptr<Fighter>>& entities() const { return entities_; }
    Events events;
    void useCommonSounds(const SoundFile* sounds) {
        events.common = sounds;
        common_ = sounds;
    }
    void useCommonAnimations(const std::map<int, Animation>* animations) {
        events.commonAnimations = animations;
        commonAnimations_ = animations;
    }
    std::vector<Spark> sparks;
    Bounds bounds;
    double camera = 0;
    double zoom = 1;
    int landed[2] = {0, 0};
    int timeLimit = 99 * 60;
    int timer = 99 * 60;
    int superPause = 0;
    int koTime = 0;
    int winner = -1;
    bool noKnockout = false;

private:
    void resolveHits();
    bool reaches(const Fighter& attacker, const Fighter& defender) const;
    bool canHit(const HitDef& hit, int side, const Fighter& defender) const;
    double cameraAt(double middle, double atZoom) const;
    double stageLeft() const { return bounds.left - bounds.halfScreen; }
    double stageRight() const { return bounds.right + bounds.halfScreen; }
    void spawnHelpers();
    void removeDestroyed();
    void separate();
    void push(Fighter& a, Fighter& b);
    void constrain();
    void chooseOpponents();
    bool guards(const Fighter& defender, const HitDef& hit) const;
    void applyHit(Fighter& attacker, Fighter& defender, bool guarded);
    void hurt(Fighter& attacker, const HitDef& hit, double fromX, double fromY, int fromFacing, Fighter& defender,
              bool guarded);
    void resolveProjectiles();
    void resolveReversals();

    std::vector<std::unique_ptr<Fighter>> entities_;
    int players_ = 2;
    int partner_[2] = {-1, -1};
    int nextPlayerId_ = 3;
    const SoundFile* common_ = nullptr;
    const std::map<int, Animation>* commonAnimations_ = nullptr;
};

bool overlaps(const Fighter& attacker, const Fighter& defender);

}
