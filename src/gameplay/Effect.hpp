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
#ifdef __3DS__
    u32 spawnGeneration;
#endif
    AnmVm vm;
    ZunVec3 pos1;
    ZunVec3 unk_11c;
    ZunVec3 unk_128;
    ZunVec3 position;
    ZunVec3 pos2;
    ZunVec4 quaternion;
    f32 unk_15c;
    f32 angleRelated;
    ZunTimer timer;
    i32 unk_170;
    EffectUpdateCallback updateCallback;
    i8 inUseFlag;
    i8 effectId;
    i8 unk_17a;
    i8 unk_17b;
};

struct EffectInfo
{
    i32 anmIdx;
    EffectUpdateCallback updateCallback;
};
