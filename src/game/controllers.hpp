// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#pragma once

#include <cstdint>
#include <map>
#include <string>

namespace om {

// The state controller types Fighter::execute runs, resolved once when the CNS is loaded. Unknown is any
// other type: loading reports it with the character's unsupported features.
enum class ControllerType : uint8_t {
    Unknown,
    AfterImage,
    AfterImageTime,
    AllPalFx,
    AngleAdd,
    AngleDraw,
    AngleMul,
    AngleSet,
    AssertSpecial,
    AttackMulSet,
    BgPalFx,
    BindToParent,
    BindToRoot,
    BindToTarget,
    ChangeAnim,
    ChangeAnim2,
    ChangeState,
    CtrlSet,
    DefenceMulSet,
    DestroySelf,
    EnvColor,
    EnvShake,
    Explod,
    ExplodBindTime,
    FallEnvShake,
    ForceFeedback,
    Helper,
    HitAdd,
    HitBy,
    HitDef,
    HitFallDamage,
    HitFallSet,
    HitFallVel,
    HitOverride,
    HitVelSet,
    LifeAdd,
    LifeSet,
    MakeDust,
    ModifyExplod,
    NotHitBy,
    Null,
    Offset,
    PalFx,
    ParentVarAdd,
    ParentVarSet,
    Pause,
    PlayerPush,
    PlaySnd,
    PosAdd,
    PosFreeze,
    PosSet,
    PowerAdd,
    PowerSet,
    Projectile,
    RemoveExplod,
    ReversalDef,
    ScreenBound,
    SelfState,
    SndPan,
    SprPriority,
    StateTypeSet,
    StopSnd,
    SuperPause,
    TargetBind,
    TargetDrop,
    TargetFacing,
    TargetLifeAdd,
    TargetPowerAdd,
    TargetState,
    TargetVelAdd,
    TargetVelSet,
    Trans,
    Turn,
    VarAdd,
    VarRandom,
    VarRangeSet,
    VarSet,
    VelAdd,
    VelMul,
    VelSet,
    VictoryQuote,
    Width,
};

// The type of a controller by its name in lower case, Unknown if Fighter::execute doesn't run it. A new
// controller gets a type here, a name in controllers.cpp and a case in Fighter::execute: the compiler warns
// about a type without a case, and the controllers_known test checks every name.
ControllerType controllerType(const std::string& name);
const std::map<std::string, ControllerType>& controllerTypes();

}
