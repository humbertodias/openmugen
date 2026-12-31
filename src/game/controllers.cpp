// OpenMugen: created in 2004 by Sahin Vardar, revived in 2025 by Humberto Dias.
// C++20 engine, 2026, by TheVixcho.
// SPDX-License-Identifier: MIT

#include "controllers.hpp"

namespace om {

const std::map<std::string, ControllerType>& controllerTypes() {
    using enum ControllerType;
    static const std::map<std::string, ControllerType> types = {
        {"afterimage", AfterImage},
        {"afterimagetime", AfterImageTime},
        {"allpalfx", AllPalFx},
        {"angleadd", AngleAdd},
        {"angledraw", AngleDraw},
        {"anglemul", AngleMul},
        {"angleset", AngleSet},
        {"assertspecial", AssertSpecial},
        {"attackmulset", AttackMulSet},
        {"bgpalfx", BgPalFx},
        {"bindtoparent", BindToParent},
        {"bindtoroot", BindToRoot},
        {"bindtotarget", BindToTarget},
        {"changeanim", ChangeAnim},
        {"changeanim2", ChangeAnim2},
        {"changestate", ChangeState},
        {"ctrlset", CtrlSet},
        {"defencemulset", DefenceMulSet},
        {"destroyself", DestroySelf},
        {"envcolor", EnvColor},
        {"envshake", EnvShake},
        {"explod", Explod},
        {"explodbindtime", ExplodBindTime},
        {"fallenvshake", FallEnvShake},
        {"forcefeedback", ForceFeedback},
        {"helper", Helper},
        {"hitadd", HitAdd},
        {"hitby", HitBy},
        {"hitdef", HitDef},
        {"hitfalldamage", HitFallDamage},
        {"hitfallset", HitFallSet},
        {"hitfallvel", HitFallVel},
        {"hitoverride", HitOverride},
        {"hitvelset", HitVelSet},
        {"lifeadd", LifeAdd},
        {"lifeset", LifeSet},
        {"makedust", MakeDust},
        {"modifyexplod", ModifyExplod},
        {"nothitby", NotHitBy},
        {"null", Null},
        {"offset", Offset},
        {"palfx", PalFx},
        {"parentvaradd", ParentVarAdd},
        {"parentvarset", ParentVarSet},
        {"pause", Pause},
        {"playerpush", PlayerPush},
        {"playsnd", PlaySnd},
        {"posadd", PosAdd},
        {"posfreeze", PosFreeze},
        {"posset", PosSet},
        {"poweradd", PowerAdd},
        {"powerset", PowerSet},
        {"projectile", Projectile},
        {"removeexplod", RemoveExplod},
        {"reversaldef", ReversalDef},
        {"screenbound", ScreenBound},
        {"selfstate", SelfState},
        {"sndpan", SndPan},
        {"sprpriority", SprPriority},
        {"statetypeset", StateTypeSet},
        {"stopsnd", StopSnd},
        {"superpause", SuperPause},
        {"targetbind", TargetBind},
        {"targetdrop", TargetDrop},
        {"targetfacing", TargetFacing},
        {"targetlifeadd", TargetLifeAdd},
        {"targetpoweradd", TargetPowerAdd},
        {"targetstate", TargetState},
        {"targetveladd", TargetVelAdd},
        {"targetvelset", TargetVelSet},
        {"trans", Trans},
        {"turn", Turn},
        {"varadd", VarAdd},
        {"varrandom", VarRandom},
        {"varrangeset", VarRangeSet},
        {"varset", VarSet},
        {"veladd", VelAdd},
        {"velmul", VelMul},
        {"velset", VelSet},
        {"victoryquote", VictoryQuote},
        {"width", Width},
    };
    return types;
}

ControllerType controllerType(const std::string& name) {
    auto it = controllerTypes().find(name);
    return it == controllerTypes().end() ? ControllerType::Unknown : it->second;
}

}
