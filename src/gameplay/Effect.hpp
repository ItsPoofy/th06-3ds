#pragma once

#include "animation/AnmVm.hpp"
#include "core/ZunMath.hpp"
#include "core/ZunTimer.hpp"
#include "core/inttypes.hpp"

enum EffectCallbackResult
{
    EFFECT_CALLBACK_RESULT_STOP = 0,
    EFFECT_CALLBACK_RESULT_DONE = 1
};

struct Effect;

typedef i32 (*EffectUpdateCallback)(Effect *);
struct Effect
{
    // Update and draw passes read these fields first, next to the VM's hot fields.
    i8 inUseFlag;
    i8 effectId;
    i8 unk_17a;
    i8 unk_17b;
    EffectUpdateCallback updateCallback;
    ZunTimer timer;
    ZunVec3 pos1;
    AnmVm vm;
#ifdef __3DS__
    u32 spawnGeneration;
#endif
    ZunVec3 unk_11c;
    ZunVec3 unk_128;
    ZunVec3 position;
    ZunVec3 pos2;
    ZunVec3 orbitAxis;
    ZunVec3 orbitDirection;
    f32 unk_15c;
    f32 angleRelated;
    i32 unk_170;
};

struct EffectInfo
{
    i32 anmIdx;
    EffectUpdateCallback updateCallback;
};
