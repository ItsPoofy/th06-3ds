#pragma once

#include "animation/AnmVm.hpp"
#include "core/ActiveRange.hpp"
#include "core/ZunResult.hpp"
#include "core/inttypes.hpp"
#include <bit>
#include <cstddef>
#ifdef __3DS__
#include "platform/3ds/gameplay/BulletDrawOrder.hpp"
#endif

struct EnemyBulletShooter;
struct EnemyLaserShooter;

enum BulletAimMode
{
    FAN_AIMED,
    FAN,
    CIRCLE_AIMED,
    CIRCLE,
    OFFSET_CIRCLE_AIMED,
    OFFSET_CIRCLE,
    RANDOM_ANGLE,
    RANDOM_SPEED,
    RANDOM,
};

struct BulletTypeSprites
{
    AnmVm spriteBullet;
    AnmVm spriteSpawnEffectFast;
    AnmVm spriteSpawnEffectNormal;
    AnmVm spriteSpawnEffectSlow;
    AnmVm spriteSpawnEffectDonut;

    ZunVec3 grazeSize;
    u8 unk_55c;
    u8 bulletHeight;
};

struct BulletAnimation
{
    ZunVec3 grazeSize;
    u8 bulletHeight;
    i8 drawGroup;
    AnmVm spriteBullet;
    AnmVm effect;
    AnmVm cancel;
};

struct Bullet
{
    ZunVec3 pos;
    ZunVec3 velocity;
    f32 speed;
    f32 angle;
    ZunTimer timer;
    u16 exFlags;
    u16 state;
    u16 unk_5c0;
    u8 unk_5c2;
    u8 isGrazed;
    ZunVec3 ex4Acceleration;
    f32 ex5Float0;
    f32 dirChangeSpeed;
    f32 ex5Float1;
    f32 dirChangeRotation;
    i32 ex5Int0;
    i32 dirChangeInterval;
    i32 dirChangeNumTimes;
    i32 dirChangeMaxTimes;
    i16 spriteOffset;
    u16 unk_5bc;

    BulletAnimation *sprites;

    AnmVm &DrawSprite()
    {
        if (state == 5)
            return sprites->cancel;
        if (state >= 2 && state <= 4)
            return sprites->effect;
        return sprites->spriteBullet;
    }
};

struct Laser
{
    AnmVm vm0;
    AnmVm vm1;
    ZunVec3 pos;
    f32 angle;
    f32 startOffset;
    f32 endOffset;
    f32 startLength;
    f32 width;
    f32 speed;
    i32 startTime;
    i32 grazeDelay;
    i32 duration;
    i32 endTime;
    i32 grazeInterval;
    i32 inUse;
    ZunTimer timer;
    u16 flags;
    i16 color;
    u8 state;
};

struct BulletManager
{
    BulletManager();
    static ZunResult RegisterChain(const char *bulletAnmPath);
    static void CutChain();
    static ZunResult AddedCallback(BulletManager *mgr);
    static ZunResult DeletedCallback(BulletManager *mgr);
    static ChainCallbackResult OnUpdate(BulletManager *mgr);
    static ChainCallbackResult OnDraw(BulletManager *mgr);

#ifdef __3DS__
    void DrawBulletRuns();
#else
    static void DrawBulletNoHwVertex(Bullet *bullet, unsigned index);
#endif
    static void DrawBullet(Bullet *bullet);

    void RemoveAllBullets(bool turnIntoItem);
    void InitializeToZero();

    void TurnAllBulletsIntoPoints();

    i32 DespawnBullets(i32 maxBonusScore, bool awardPoints);
    ZunResult SpawnBulletPattern(const EnemyBulletShooter *bulletProps);
    Laser *SpawnLaserPattern(const EnemyLaserShooter *bulletProps);
    u32 SpawnSingleBullet(const EnemyBulletShooter *bulletProps, i32 bulletIdx1, i32 bulletIdx2, f32 angle, f32 bulletSpeed);
    BulletTypeSprites bulletTypeTemplates[16];
    static constexpr unsigned Capacity = 640;
    Bullet bullets[Capacity];
    BulletAnimation animations[Capacity];
    SlotMask<Capacity> occupied;
#ifdef __3DS__
    CtrBullets::DrawOrder<Capacity> drawOrder;
#endif

    using ActiveSlots = SlotMask<Capacity>::Cursor;

    Bullet *AllocateBullet();
    void ReleaseBullet(unsigned index);

    Laser lasers[64];
    SlotMask<64> laserSlots;
    unsigned nextBulletIndex;
    i32 bulletCount;
    ZunTimer time;
    const char *bulletAnmPath;
};

extern const u32 *g_EffectsColor;
extern BulletManager g_BulletManager;
