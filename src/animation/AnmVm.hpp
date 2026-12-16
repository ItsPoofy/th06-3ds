#pragma once

#include "core/ZunColor.hpp"
#include "core/ZunMath.hpp"
#include "core/ZunResult.hpp"
#include "core/ZunTimer.hpp"
#include "core/inttypes.hpp"
#include <cstring>

struct AnmLoadedSprite
{
    i32 sourceFileIndex{};
    ZunVec2 startPixelInclusive{0, 0};
    ZunVec2 endPixelInclusive{0, 0};
    f32 textureHeight{};
    f32 textureWidth{};
    ZunVec2 uvStart{0, 0};
    ZunVec2 uvEnd{0, 0};
    f32 heightPx{};
    f32 widthPx{};
    i32 spriteId{};
};

#define AnmOpcode_Exit 0
#define AnmOpcode_SetActiveSprite 1
#define AnmOpcode_SetScale 2
#define AnmOpcode_SetAlpha 3
#define AnmOpcode_SetColor 4
#define AnmOpcode_Jump 5
#define AnmOpcode_Nop 6
#define AnmOpcode_FlipX 7
#define AnmOpcode_FlipY 8
#define AnmOpcode_SetRotation 9
#define AnmOpcode_SetAngleVel 10
#define AnmOpcode_SetScaleSpeed 11
#define AnmOpcode_Fade 12
#define AnmOpcode_SetBlendAdditive 13
#define AnmOpcode_SetBlendDefault 14
#define AnmOpcode_ExitHide 15
#define AnmOpcode_SetRandomSprite 16
#define AnmOpcode_SetPosition 17
#define AnmOpcode_PosTimeLinear 18
#define AnmOpcode_PosTimeDecel 19
#define AnmOpcode_PosTimeAccel 20
#define AnmOpcode_Stop 21
#define AnmOpcode_InterruptLabel 22
#define AnmOpcode_AnchorTopLeft 23
#define AnmOpcode_StopHide 24
#define AnmOpcode_UsePosOffset 25
#define AnmOpcode_SetAutoRotate 26
#define AnmOpcode_UVScrollX 27
#define AnmOpcode_UVScrollY 28
#define AnmOpcode_SetVisibility 29
#define AnmOpcode_ScaleTime 30
#define AnmOpcode_SetZWriteDisable 31

struct AnmRawInstr
{
    LE<i16> time;
    u8 opcode;
    u8 argsCount;
    u32 args[10];
};

enum AnmVmBlendMode
{
    AnmVmBlendMode_InvSrcAlpha,
    AnmVmBlendMode_One,
};

enum AnmVmColorOp
{
    AnmVmColorOp_Modulate,
    AnmVmColorOp_Add,
};

enum AnmVmAnchor
{
    AnmVmAnchor_Center,
    AnmVmAnchor_Left,
    AnmVmAnchor_Top,
    AnmVmAnchor_TopLeft,
};

struct AnmVmFlags
{
    u32 isVisible : 1;
    u32 flag1 : 1;
    u32 blendMode : 1;
    u32 colorOp : 1;
    u32 flag4 : 1;
    u32 usePosOffset : 1;
    u32 flip : 2;
    u32 anchor : 2;
    u32 posTime : 2;
    u32 zWriteDisable : 1;
    u32 isStopped : 1;

#ifdef __3DS__
    bool SameDrawState(const AnmVmFlags &other) const
    {
        // The ARM bitfield layout puts blendMode, colorOp and zWriteDisable
        // in bits 2, 3 and 12. Compare them together in the sprite loops.
        constexpr u16 drawMask = (1u << 2) | (1u << 3) | (1u << 12);
        u16 left, right;
        std::memcpy(&left, this, sizeof(left));
        std::memcpy(&right, &other, sizeof(right));
        return ((left ^ right) & drawMask) == 0;
    }
#endif
};

struct AnmVm
{
    void Initialize()
    {
#ifdef __3DS__
        ctrTextStart = ctrTextWidth = ctrTextHeight = 0;
#endif
        this->uvScrollPos.y = 0.0;
        this->uvScrollPos.x = 0.0;
        this->scaleInterpFinalX = 0.0;
        this->scaleInterpFinalY = 0.0;
        this->angleVel.z = 0.0;
        this->angleVel.y = 0.0;
        this->angleVel.x = 0.0;
        this->rotation.z = 0.0;
        this->rotation.y = 0.0;
        this->rotation.x = 0.0;
        this->scaleX = 1.0;
        this->scaleY = 1.0;
        this->scaleInterpEndTime = 0;
        this->alphaInterpEndTime = 0;
        this->color = COLOR_WHITE;
        this->matrix.Identity();
        std::memset(&this->flags, 0, sizeof(this->flags));
        this->flags.isVisible = 1;
        this->flags.flag1 = 1;
        this->autoRotate = 0;
        this->pendingInterrupt = 0;
        this->posInterpEndTime = 0;
        this->currentTimeInScript.Initialize();
    }

    AnmVm() { this->activeSpriteIndex = -1; }

    void SetInvisible() { this->flags.isVisible = 0; }

    // Script ticks and sprite draws read these fields for every live VM each
    // frame. Keeping them in the first 112 bytes cuts cache misses in pool passes.
    const AnmRawInstr *currentInstruction = nullptr;
    const AnmLoadedSprite *sprite = nullptr;
    ZunVec3 pos{0, 0, 0};
    ZunColor color{};
    AnmVmFlags flags{};
    f32 scaleY{};
    f32 scaleX{};
    ZunVec3 rotation{0, 0, 0};
    i16 autoRotate{};
    i16 alphaInterpEndTime{};
    i16 scaleInterpEndTime{};
    i16 pendingInterrupt{};
    i16 posInterpEndTime{};
    i16 activeSpriteIndex{};
    ZunTimer currentTimeInScript{};
    ZunVec3 angleVel{0, 0, 0};
    f32 scaleInterpFinalY{};
    f32 scaleInterpFinalX{};
    ZunColor alphaInterpInitial{};
    ZunColor alphaInterpFinal{};
    ZunTimer alphaInterpTime{};
    ZunVec2 uvScrollPos{0, 0};
    ZunVec3 posOffset{0, 0, 0};
    ZunMatrix matrix{};
    f32 scaleInterpInitialY{};
    f32 scaleInterpInitialX{};
    ZunTimer scaleInterpTime{};
    i16 baseSpriteIndex{};
    i16 anmFileIndex{};
    const AnmRawInstr *beginingOfScript = nullptr;
    ZunVec3 posInterpInitial{0, 0, 0};
    ZunVec3 posInterpFinal{0, 0, 0};
    ZunTimer posInterpTime{};
    i32 timeOfLastSpriteSet{};
    u8 fontWidth{};
    u8 fontHeight{};
#ifdef __3DS__
    float ctrTextStart = 0, ctrTextWidth = 0, ctrTextHeight = 0;
#endif
    // Two final padding bytes
};
