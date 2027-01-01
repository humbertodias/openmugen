// SPDX-License-Identifier: MIT

#pragma once

#include <deque>
#include <map>
#include <memory>
#include <set>
#include <string>
#include <vector>

#include <mugen/game/character.hpp>
#include <mugen/game/inspect.hpp>
#include <mugen/game/palfx.hpp>

namespace om {

struct HitDef {
    std::string attr;
    std::string guardFlag;
    std::string hitFlag = "MAF";
    int damage = 0;
    int guardDamage = 0;
    int pauseSelf = 0;
    int pauseOther = 0;
    int groundHitTime = 0;
    int slideTime = 0;
    int airHitTime = 20;
    double groundVelX = 0;
    double groundVelY = 0;
    double airVelX = 0;
    double airVelY = 0;
    double guardVelX = 0;
    int guardHitTime = 0;
    int guardSlideTime = 0;
    int guardCtrlTime = 0;
    int airGuardCtrlTime = 0;
    int animType = 0;
    int groundType = 1;
    bool fall = false;
    int chainId = -1;
    int fallShakePhase = 0;
    int hitSoundGroup = -1;
    int hitSoundNumber = 0;
    int guardSoundGroup = -1;
    int guardSoundNumber = 0;
    double sparkX = 0;
    double sparkY = 0;
    int p1State = -1;
    int p2State = -1;
    bool hitSoundOwn = false;
    bool guardSoundOwn = false;
    int spark = -1;
    int guardSpark = -1;
    double fallVelY = -4.5;
    double fallVelX = 0;
    bool fallKeepX = true;
    int fallDamage = 0;
    double yaccel = -1;        // negative: not given, P2 falls with its own movement.yaccel
    bool fallRecover = true;   // fall.recover: P2 may recover from the fall
    int fallRecoverTime = -1;  // fall.recovertime; negative: not given
    int juggle = 0;            // juggle points of the state the HitDef started in
    int priority = 4;          // 0 to 7; on simultaneous hits the higher one wins
    char priorityType = 'H';   // H(it), M(iss) or D(odge): breaks ties of equal priority
};

struct GetHit {
    double xvel = 0;
    double yvel = 0;
    int hitTime = 0;
    int slideTime = 0;
    int animType = 0;
    int groundType = 1;
    int damage = 0;
    bool fall = false;
    bool guarded = false;
    int chainId = -1;
    int fallShakePhase = 0;
    int ctrlTime = 0;
    int elapsed = 0;
    double fallVelX = 0;
    double fallVelY = 0;
    int fallDamage = 0;
    double yaccel = -1;
    bool fallRecover = true;
    int fallRecoverTime = -1;
};

struct Sound {
    enum class Action { Play, Stop, Pan };
    const SoundFile* owner;
    int group;
    int number;
    const void* player = nullptr;  // who plays it, for its channels
    int channel = -1;              // a new sound on a channel stops the old one; -1: none
    bool lowPriority = false;      // don't interrupt the channel's sound
    double pan = 0;                // -1 left to 1 right
    double volume = 1;
    Action action = Action::Play;  // Stop and Pan act on the player's channel (-1: all its channels)
};

class Fighter;

// An animation a fighter places in the scene, without collision (Explod, ModifyExplod, RemoveExplod,
// ExplodBindTime).
struct Explod {
    int id = -1;
    int anim = 0;
    bool common = false;              // F prefix: fightfx.air instead of the character's animations
    bool screen = false;              // postype front, back, left or right: x and y are screen pixels
    const Fighter* anchor = nullptr;  // postype p1 or p2: the fighter it is placed by, and follows while bound
    int bindTime = 0;                 // ticks left following the anchor; negative: always
    double offsetX = 0, offsetY = 0;  // from the anchor, x in the anchor's facing
    double x = 0, y = 0;              // world position of the axis, or screen position when screen
    double vx = 0, vy = 0;            // x in the explod's facing
    double ax = 0, ay = 0;
    int facing = 1;
    int vfacing = 1;
    int removeTime = -2;  // ticks; -2: when the animation ends, -1: never
    int age = 0;
    double scaleX = 1, scaleY = 1;
    int sprPriority = 0;
    bool onTop = false;
    bool removeOnGetHit = false;
    char trans = 'N';  // N(one), A(dd), S(ub)
    int alpha = 256;
    int superMoveTime = 0;  // ticks it keeps moving during a SuperPause
    int pauseMoveTime = 0;  // the same during a Pause
};

// A moving attack with its own HitDef and no state machine (Projectile).
struct Projectile {
    int id = 0;  // projid
    HitDef hit;
    int anim = 0;
    int hitAnim = -1;     // projhitanim: after its last hit
    int removeAnim = -1;  // projremanim: when removetime runs out
    int cancelAnim = -1;  // projcancelanim: when another projectile cancels it
    int animNow = 0;      // the one playing
    int animTick = 0;
    bool ending = false;  // playing hitAnim, removeAnim or cancelAnim, then gone
    double x = 0, y = 0;
    double vx = 0, vy = 0;  // x in the projectile's facing
    double ax = 0, ay = 0;
    double mulX = 1, mulY = 1;
    double removeVx = 0, removeVy = 0;  // remvelocity, once it ends
    int facing = 1;
    double scaleX = 1, scaleY = 1;
    int hits = 1;        // projhits left
    int missTime = 0;    // projmisstime: ticks between two hits
    int missTimer = 0;
    int hitPause = 0;    // frozen after a hit for the HitDef's pausetime
    int priority = 1;    // projpriority, against other projectiles
    int sprPriority = 3;
    bool removeOnHit = true;  // projremove
    int removeTime = -1;      // projremovetime; -1: never
    int age = 0;
    int edgeBound = 40, stageBound = 40;   // distance past the screen edge or the stage edge before removal
    int heightLow = -240, heightHigh = 1;  // projheightbound
    int superMoveTime = 0, pauseMoveTime = 0;
};

// ReversalDef: an attack of these attributes meeting this fighter's Clsn1 is turned back on its attacker.
struct Reversal {
    std::string attr;
    int p1State = -1, p2State = -1;
    int pauseSelf = 0, pauseOther = 0;
    int spark = -1;
    int soundGroup = -1, soundNumber = 0;
    bool soundOwn = false;
};

// HitOverride: a hit of these attributes sends this fighter to stateNo instead of the usual gethit states.
struct HitOverrideSlot {
    std::string attr;
    int stateNo = -1;
    int time = 0;  // ticks left; negative: until replaced
    bool forceAir = false;
};

// Whether a HitDef attr ("S, NA") is in a list like "SCA, NA, SA".
bool attrMatches(const std::string& attr, const std::string& list);

// A Helper controller's request; Match makes the helper once the fighters have run.
struct HelperSpawn {
    Fighter* parent;
    int id;
    int stateNo;
    double x, y;
    int facing;
    bool keyCtrl;
};

// A colour over the whole screen for a while (EnvColor).
struct EnvColor {
    int time = 0;
    int red = 255, green = 255, blue = 255;
    bool under = false;  // behind the fighters instead of over everything
};

// Earlier positions of a fighter, drawn behind it (AfterImage, AfterImageTime).
struct AfterImage {
    struct Ghost {
        double x, y;  // where the sprite's axis was
        int group, number;
        bool flipH, flipV;
    };
    int time = 0;  // ticks left capturing; negative: until AfterImageTime stops it
    int length = 20;
    int timeGap = 1;
    int frameGap = 4;
    char trans = 'N';  // N(one), A(dd) or S(ub)
    int color = 256;
    bool invert = false;
    double bright[3] = {30, 30, 30};
    double contrast[3] = {120, 120, 220};
    double postBright[3] = {0, 0, 0};
    double add[3] = {10, 10, 25};
    double mul[3] = {.65, .65, .75};
    int ticks = 0;
    std::deque<Ghost> ghosts;  // newest first
};

struct Events {
    std::vector<Sound> sounds;
    int shakeTime = 0;
    int shakeAmplitude = 0;
    int superPause = 0;
    const SoundFile* common = nullptr;
    PalFx allPalFx;  // AllPalFX: fighters and stage
    PalFx bgPalFx;   // BGPalFX: stage only
    EnvColor envColor;
    std::vector<std::pair<double, double>> dust;  // MakeDust positions this tick, in world pixels
    const std::map<int, Animation>* commonAnimations = nullptr;  // fightfx.air, for F explods
    bool turns[2] = {false, false};
    std::vector<HelperSpawn> helpers;                             // Helper controllers this tick
    const std::vector<std::unique_ptr<Fighter>>* entities = nullptr;  // everyone in the match, for redirects
};

class Fighter : public Context {
public:
    Fighter(const Character& character, Events& events);

    void reset(double startX, int startFacing);
    void readInput(uint16_t keys);
    void update(bool frozen);
    void advance();
    void changeState(int number, int ctrl = -1);
    void changeAnim(int number, int element = 1);
    const Frame* frame() const;
    double edgeDistance(bool front) const;
    double widthFront() const;
    double widthBack() const;

    Value trigger(const std::string& name, const std::vector<Value>& args) override;
    bool command(const std::string& name) override;
    // Runs a controller asked for by a Lua state; ignored once that state has been left.
    void scriptController(Fighter& on, const std::string& type, const std::map<std::string, std::string>& params,
                          const std::string& site);
    Value constant(const std::string& name) override;
    bool hitAttr(const std::string& list) override;

    const Character& character;
    Events& events;
    Fighter* opponent = nullptr;
    Inspection* inspection = nullptr;  // when set, the controllers that run are added to its ran
    int side = 0;  // 0: player 1's side, 1: player 2's
    // Helpers: made by parent for the player root, with their own state machine on root's character.
    Fighter* parent = nullptr;
    Fighter* root = nullptr;
    bool helper = false;
    int helperId = 0;
    int playerId = 0;        // unique in the match (ID, PlayerID)
    bool keyCtrl = false;    // a helper reading its player's input and running state -1
    bool destroyed = false;
    bool knockedOut = false;  // the match has announced this player's K.O.
    std::vector<Fighter*> teamPlayers(bool enemies) const;
    // The fighter lives in world pixels; its character's numbers come in its own (see Character::unit).
    double unit() const { return character.unit; }
    int powerMax() const { return static_cast<int>(character.constant("data.power")); }
    double scaleX() const { return unit() * character.constant("size.xscale"); }
    double scaleY() const { return unit() * character.constant("size.yscale"); }
    double distance(const Controller& c, const std::string& key, size_t index, double fallback) {
        return number(c, key, index, fallback) * unit();
    }  // DestroySelf: removed at the end of the tick
    Fighter* bindTo = nullptr;  // BindToParent, BindToRoot
    int bindToTime = 0;
    double bindToX = 0, bindToY = 0;
    int bindToFacing = 0;
    void applyBind();
    Fighter& player() { return root ? *root : *this; }
    const Fighter& player() const { return root ? *root : *this; }
    Context* redirect(const std::string& name, const Value* argument) override;
    InputHistory input;
    std::set<std::string> active;
    std::set<std::string> unsupported;
    std::string clipboard;

    double x = 0;
    double y = 0;
    double vx = 0;
    double vy = 0;
    int facing = 1;
    int stateNo = 0;
    int prevStateNo = 0;
    int time = 0;
    int anim = 0;
    int animTick = 0;
    bool ctrl = true;
    char stateType = 'S';
    char moveType = 'I';
    char physics = 'S';
    int life = 1000;
    double defence = 1;
    int power = 0;
    int sprPriority = 0;
    int hitPause = 0;
    int hitShake = 0;
    int airJumps = 0;
    bool moveContact = false;
    bool moveHit = false;
    bool moveGuarded = false;
    HitDef hitDef;
    bool hitDefActive = false;
    bool hitDefUsed = false;
    GetHit getHit;
    Fighter* target = nullptr;
    int notHitTime = 0;
    int aiLevel = 0;  // 1 to 8 for a CPU player, 0 for a person; kept across rounds
    bool reversalActive = false;
    Reversal reversal;
    bool moveReversed = false;  // this fighter's attack was reversed in its current state
    HitOverrideSlot hitOverrides[8];
    int hitAdd = 0;  // HitAdd this tick, for the combo counter
    PalFx palFx;
    AfterImage afterImage;
    double attackMul = 1;  // AttackMulSet
    double angle = 0;      // AngleSet, AngleAdd, AngleMul; drawn only on ticks with AngleDraw
    int victoryQuote = -1;
    // Set again by their controllers every tick they apply (AngleDraw, Trans, Offset).
    bool angleDraw = false;
    double drawScaleX = 1, drawScaleY = 1;
    char trans = 'N';  // N(one), A(dd), S(ub)
    int transAlpha = 256;
    double offsetX = 0, offsetY = 0;
    void captureAfterImage();
    std::vector<Explod> explods;
    std::vector<Projectile> projectiles;
    void updateProjectiles(bool paused, double stageLeft, double stageRight);
    const Animation* animation(int number) const;
    // Ticks since this fighter's projectiles made contact, hit or were guarded, by projid; -1 for any id.
    std::map<int, int> projSince[3];
    void projectileContact(int id, bool guarded);
    void endProjectile(Projectile& p, int anim);
    void updateExplods(bool paused);
    const Animation* explodAnimation(const Explod& e) const;
    double screenPan(double pan) const;
    int juggle = 0;        // the current state's juggle parameter
    int jugglePoints = 0;  // points left for the opponent to juggle this fighter (data.airjuggle at the start)
    int boundTime = 0;  // ticks left bound by the opponent's TargetBind (GetHitVar(isbound))
    bool posFrozen = false;
    bool noAutoTurn = false;
    bool noScreenBound = false;
    bool noPush = false;
    double extraFront = 0;
    double extraBack = 0;
    double boundLeft = -1000;
    double boundRight = 1000;
    std::map<int, Value> vars;
    std::map<int, Value> fvars;
    std::map<int, Value> sysvars;

private:
    void builtinTransitions();
    bool inGuardDistance() const;
    void runState(int number, bool frozen);
    int triggered(const Controller& controller);  // the triggerN group that holds, 0 for none
    void execute(const Controller& controller);
    // The controllers too long for a line or two in execute's switch, one per type or per related types.
    void playSound(const Controller& c);
    void stopOrPanSound(const Controller& c);
    void setStateType(const Controller& c);
    void setVars(const Controller& c);
    std::string clipboardText(const Controller& c);
    void setVarRandom(const Controller& c);
    void setVarRange(const Controller& c);
    void bindTarget(const Controller& c);
    void setTargetVelocity(const Controller& c);
    void bindToTarget(const Controller& c);
    void bindToParentOrRoot(const Controller& c);
    void setPalFx(const Controller& c);
    void startAfterImage(const Controller& c);
    void explod(const Controller& c);
    void addProjectile(const Controller& c);
    void addHelper(const Controller& c);
    void setReversal(const Controller& c);
    void setHitOverride(const Controller& c);
    void makeDust(const Controller& c);
    bool has(const Controller& c, const char* key) const;
    int integer(const Controller& c, const char* key, int fallback);
    void startHitDef(const Controller& controller);
    HitDef readHitDef(const Controller& controller);
    double number(const Controller& controller, const std::string& key, size_t index, double fallback);
    std::string text(const Controller& controller, const std::string& key) const;
    double defNumber(const StateDef& def, const std::string& key, size_t index, double fallback);

    std::set<const Controller*> fired_;
    bool stateChanged_ = false;
    std::set<std::string> scriptFired_;
    bool scriptFrozen_ = false;
    int scriptState_ = 0;  // the state whose Lua function is running
    int changes_ = 0;
};

}
