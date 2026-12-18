#include <touhou_ctr/LaserGeometry.hpp>
#include "gameplay/BulletManager.hpp"
#include "platform/3ds/diagnostics/ProfileSection.hpp"
#include "animation/AnmManager.hpp"
#include "graphics/AsciiManager.hpp"
#include "core/Chain.hpp"
#include "core/ChainPriorities.hpp"
#include "gameplay/Enemy.hpp"
#include "gameplay/GameManager.hpp"
#include "gameplay/Gui.hpp"
#include "gameplay/ItemManager.hpp"
#include "gameplay/Player.hpp"
#include "core/Rng.hpp"
#include "core/ZunColor.hpp"
#include "core/ZunMath.hpp"
#include "core/utils.hpp"
#include "animation/CopyAnimation.hpp"
#ifdef __3DS__
#include "platform/3ds/rendering/SpriteTransform.hpp"
#endif

BulletManager g_BulletManager;
#ifdef __3DS__
// Keep construction outside the draw loop. A function-local array of
// ZunVec2 objects requires an ARM memory barrier on every lookup.
static CtrSpriteTransform::BulletShape g_BulletShapes[BulletManager::Capacity]{};
#endif
static ChainElem g_BulletManagerCalcChain;
static ChainElem g_BulletManagerDrawChain;
static const u32 g_EffectsColorWithTextureBlending[28] = {
    0xff000000, 0xff303030, 0xff606060, 0xff500000, 0xff900000, 0xffff2020, 0xff400040,
    0xff800080, 0xffff30ff, 0xff000050, 0xff000090, 0xff2020ff, 0xff203060, 0xff304090,
    0xff3080ff, 0xff005000, 0xff009000, 0xff20ff20, 0xff206000, 0xff409010, 0xff80ff20,
    0xff505000, 0xff909000, 0xffffff20, 0xff603000, 0xff904010, 0xfff08020, 0xffffffff};

static const u32 g_EffectsColorWithoutTextureBlending[28] = {
    0xfff0f0f0, 0xfff0f0f0, 0xffffffff, 0xffffe0e0, 0xffffe0e0, 0xffffe0e0, 0xffffe0ff,
    0xffffe0ff, 0xffffe0ff, 0xffe0e0ff, 0xffe0e0ff, 0xffe0e0ff, 0xffe0ffff, 0xffe0ffff,
    0xffe0ffff, 0xffe0ffe0, 0xffe0ffe0, 0xffe0ffe0, 0xffe0ffe0, 0xffe0ffe0, 0xffe0ffe0,
    0xffffffe0, 0xffffffe0, 0xffffffe0, 0xffffe0e0, 0xffffe0e0, 0xffffe0e0, 0xffffffff};
static const u32 g_BulletSpriteOffset16Px[16] = {0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 0};
static const u32 g_BulletSpriteOffset32Px[8] = {0, 1, 1, 2, 2, 3, 4, 0};

const u32 *g_EffectsColor = g_EffectsColorWithTextureBlending;

struct BulletTypeInfo
{
    u32 bulletAnmScriptIdx;
    u32 bulletSpawnEffectFastAnmScriptIdx;
    u32 bulletSpawnEffectNormalAnmScriptIdx;
    u32 bulletSpawnEffectSlowAnmScriptIdx;
    u32 bulletSpawnEffectDonutAnmScriptIdx;
};

#define ASB3(x) ANM_SCRIPT_BULLET3_##x
#define ASB4(x) ANM_SCRIPT_BULLET4_##x
static const BulletTypeInfo g_BulletTypeInfos[10] = {
    {ASB3(PELLET), ASB3(SPAWN_PELLET_FAST), ASB3(SPAWN_PELLET_NORMAL), ASB3(SPAWN_PELLET_SLOW),
     ASB3(SPAWN_DONUT_SMALL)},
    {ASB3(RING_BALL), ASB3(SPAWN_BIG_BALL_FAST), ASB3(SPAWN_BIG_BALL_NORMAL), ASB3(SPAWN_BIG_BALL_SLOW),
     ASB3(SPAWN_DONUT_MEDIUM)},
    {ASB3(RICE), ASB3(SPAWN_BIG_BALL_FAST), ASB3(SPAWN_BIG_BALL_NORMAL), ASB3(SPAWN_BIG_BALL_SLOW),
     ASB3(SPAWN_DONUT_MEDIUM)},
    {ASB3(BALL), ASB3(SPAWN_BIG_BALL_FAST), ASB3(SPAWN_BIG_BALL_NORMAL), ASB3(SPAWN_BIG_BALL_SLOW),
     ASB3(SPAWN_DONUT_MEDIUM)},
    {ASB3(KUNAI), ASB3(SPAWN_BIG_BALL_FAST), ASB3(SPAWN_BIG_BALL_NORMAL), ASB3(SPAWN_BIG_BALL_SLOW),
     ASB3(SPAWN_DONUT_MEDIUM)},
    {ASB3(SHARD), ASB3(SPAWN_BIG_BALL_FAST), ASB3(SPAWN_BIG_BALL_NORMAL), ASB3(SPAWN_BIG_BALL_SLOW),
     ASB3(SPAWN_DONUT_MEDIUM)},
    {ASB3(BIG_BALL), ASB3(SPAWN_BIG_BALL_HUGE), ASB3(SPAWN_BIG_BALL_HUGE), ASB3(SPAWN_BIG_BALL_HUGE),
     ASB3(SPAWN_DONUT_BIG)},
    {ASB3(FIREBALL), ASB3(SPAWN_BIG_BALL_HUGE), ASB3(SPAWN_BIG_BALL_HUGE), ASB3(SPAWN_BIG_BALL_HUGE),
     ASB3(SPAWN_DONUT_BIG)},
    {ASB3(DAGGER), ASB3(SPAWN_BIG_BALL_HUGE), ASB3(SPAWN_BIG_BALL_HUGE), ASB3(SPAWN_BIG_BALL_HUGE),
     ASB3(SPAWN_DONUT_BIG)},
    {ASB4(BUBBLE), ASB4(SPAWN_BUBBLE_SLOW), ASB4(SPAWN_BUBBLE_SLOW), ASB4(SPAWN_BUBBLE_SLOW),
     ASB4(SPAWN_BUBBLE_NORMAL)},
};

void BulletManager::InitializeToZero()
{
    memset(this, 0, sizeof(BulletManager));
    for (unsigned i = 0; i < Capacity; ++i)
        bullets[i].sprites = &animations[i];
}

BulletManager::BulletManager()
{
    this->InitializeToZero();
}

static u32 EffectOffset(const AnmVm &bullet, i16 color)
{
    if (bullet.sprite->heightPx <= 16.0f)
        return g_BulletSpriteOffset16Px[color];
    if (bullet.sprite->heightPx <= 32.0f)
        return bullet.anmFileIndex == 0x207 ? 1 : g_BulletSpriteOffset32Px[color];
    return color;
}

#ifdef __3DS__
static int DrawGroup(const BulletTypeSprites &type)
{
    if (type.bulletHeight > 16)
        return 0;
    if (type.bulletHeight == 16)
    {
        const auto script = type.spriteBullet.anmFileIndex;
        return script == ANM_SCRIPT_BULLET3_RING_BALL || script == ANM_SCRIPT_BULLET3_BALL ? 1 : 2;
    }
    return type.bulletHeight == 8 ? 3 : -1;
}
#endif

Bullet *BulletManager::AllocateBullet()
{
    const unsigned index = occupied.Acquire(nextBulletIndex);
    return index == Capacity ? nullptr : &bullets[index];
}

void BulletManager::ReleaseBullet(unsigned index)
{
#ifdef __3DS__
    drawOrder.Remove(animations[index].drawGroup, index);
#endif
    occupied.Exclude(index);
    // The slot owns its animation storage across reuse. Spawn initializes
    // the VMs it needs, so only clear the simulation fields.
    memset(&bullets[index], 0, offsetof(Bullet, sprites));
}

static void CopyBulletAnimation(AnmVm &destination, const AnmVm &source)
{
#ifdef __3DS__
    if (!g_Supervisor.hasD3dHardwareVertexProcessing)
    {
        constexpr size_t start = offsetof(AnmVm, matrix);
        TouhouCtr::CopySpriteAnimation<start, start + sizeof(ZunMatrix)>(destination, source);
        return;
    }
#endif
    CopyAnimation(destination, source);
}

static void SelectBulletFrame(AnmVm &vm, int offset)
{
    const auto index = vm.activeSpriteIndex + offset;
#ifdef __3DS__
    if (!g_Supervisor.hasD3dHardwareVertexProcessing)
    {
        const auto &frame = g_AnmManager->sprites[index];
        if (frame.sourceFileIndex >= 0)
        {
            vm.activeSpriteIndex = index;
            vm.sprite = &frame;
        }
        return;
    }
#endif
    g_AnmManager->SetActiveSprite(&vm, index);
}

u32 BulletManager::SpawnSingleBullet(const EnemyBulletShooter *bulletProps, i32 bulletIdx1, i32 bulletIdx2, f32 angle, f32 bulletSpeed)
{
    Bullet *bullet = AllocateBullet();
    if (!bullet)
        return 1;

    f32 bulletAngle = 0.0f;
    switch (bulletProps->aimMode)
    {
    case FAN_AIMED:
    case FAN:
        if ((bulletProps->count1 & 1) != 0)
        {
            bulletAngle = ((bulletIdx1 + 1) / 2) * bulletProps->angle2 + bulletAngle;
        }
        else
        {
            bulletAngle = (bulletIdx1 / 2) * bulletProps->angle2 + bulletProps->angle2 * 0.5f + bulletAngle;
        }

        if ((bulletIdx1 & 1) != 0)
        {
            bulletAngle *= -1.0f;
        }

        if (bulletProps->aimMode == FAN_AIMED)
        {
            bulletAngle += angle;
        }

        bulletAngle += bulletProps->angle1;
        break;
    case CIRCLE_AIMED:
        bulletAngle += angle;
    case CIRCLE:
        bulletAngle += bulletIdx1 * ZUN_2PI / bulletProps->count1;
        bulletAngle += bulletIdx2 * bulletProps->angle2 + bulletProps->angle1;
        break;
    case OFFSET_CIRCLE_AIMED:
        bulletAngle += angle;
    case OFFSET_CIRCLE:
        bulletAngle += ZUN_PI / bulletProps->count1;
        bulletAngle += bulletIdx1 * ZUN_2PI / bulletProps->count1;
        bulletAngle += bulletProps->angle1;
        break;
    case RANDOM_ANGLE:
        bulletAngle = g_Rng.GetRandomF32InRange(bulletProps->angle1 - bulletProps->angle2) + bulletProps->angle2;
        break;
    case RANDOM_SPEED:
        bulletSpeed = g_Rng.GetRandomF32InRange(bulletProps->speed1 - bulletProps->speed2) + bulletProps->speed2;
        bulletAngle += bulletIdx1 * ZUN_2PI / bulletProps->count1;
        bulletAngle += bulletIdx2 * bulletProps->angle2 + bulletProps->angle1;
        break;
    case RANDOM:
        bulletAngle = g_Rng.GetRandomF32InRange(bulletProps->angle1 - bulletProps->angle2) + bulletProps->angle2;
        bulletSpeed = g_Rng.GetRandomF32InRange(bulletProps->speed1 - bulletProps->speed2) + bulletProps->speed2;
    }

    bullet->state = 1;
    bullet->unk_5c2 = 1;
    bullet->speed = bulletSpeed;
    bullet->angle = utils::AddNormalizeAngle(bulletAngle, 0.0f);
    bullet->pos = bulletProps->position;
    bullet->pos.z = 0.1f;
    sincosmul(&bullet->velocity, bullet->angle, bulletSpeed);
    bullet->exFlags = bulletProps->flags;
    bullet->spriteOffset = bulletProps->spriteOffset;
    const auto &type = bulletTypeTemplates[bulletProps->sprite];
    auto &sprites = *bullet->sprites;
    CopyBulletAnimation(sprites.spriteBullet, type.spriteBullet);
    sprites.grazeSize = type.grazeSize;
    sprites.bulletHeight = type.bulletHeight;
#ifdef __3DS__
    sprites.drawGroup = DrawGroup(type);
    drawOrder.Add(sprites.drawGroup, bullet - bullets);
#endif

    if (bullet->exFlags & 2)
    {
        CopyBulletAnimation(sprites.effect, type.spriteSpawnEffectFast);
        bullet->state = 2;
    }
    else if (bullet->exFlags & 4)
    {
        CopyBulletAnimation(sprites.effect, type.spriteSpawnEffectNormal);
        bullet->state = 3;
    }
    else if (bullet->exFlags & 8)
    {
        CopyBulletAnimation(sprites.effect, type.spriteSpawnEffectSlow);
        bullet->state = 4;
    }
    if (bullet->state != 1)
    {
        const auto offset = EffectOffset(sprites.spriteBullet, bulletProps->spriteOffset);
        SelectBulletFrame(sprites.effect, offset);
    }

    SelectBulletFrame(sprites.spriteBullet, bulletProps->spriteOffset);
    CopyBulletAnimation(sprites.cancel, type.spriteSpawnEffectDonut);
    const auto cancelOffset = EffectOffset(sprites.spriteBullet, bulletProps->spriteOffset);
    SelectBulletFrame(sprites.cancel, cancelOffset);

    if (bullet->exFlags & 0x10)
    {
        if (bulletProps->exFloats[1] <= -999.0f)
        {
            sincosmul(&bullet->ex4Acceleration, bulletAngle, bulletProps->exFloats[0]);
        }
        else
        {
            sincosmul(&bullet->ex4Acceleration, bulletProps->exFloats[1], bulletProps->exFloats[0]);
        }

        if (bulletProps->exInts[0] > 0)
        {
            bullet->ex5Int0 = bulletProps->exInts[0];
        }
        else
        {
            bullet->ex5Int0 = 99999;
        }

        bullet->ex4Acceleration.z = 0.0f;
    }
    else if (bullet->exFlags & 0x20)
    {
        bullet->ex5Float0 = bulletProps->exFloats[0];
        bullet->ex5Float1 = bulletProps->exFloats[1];
        bullet->ex5Int0 = bulletProps->exInts[0];
    }

    if (bullet->exFlags & 0x1c0)
    {
        bullet->dirChangeRotation = bulletProps->exFloats[0];

        if (bulletProps->exFloats[1] >= 0.0f)
        {
            bullet->dirChangeSpeed = bulletProps->exFloats[1];
        }
        else
        {
            bullet->dirChangeSpeed = bulletSpeed;
        }

        bullet->dirChangeInterval = bulletProps->exInts[0];
        bullet->dirChangeMaxTimes = bulletProps->exInts[1];
        bullet->dirChangeNumTimes = 0;
    }

    if (bullet->exFlags & 0xc00)
    {
        if (bulletProps->exFloats[0] >= 0.0f)
        {
            bullet->dirChangeSpeed = bulletProps->exFloats[0];
        }
        else
        {
            bullet->dirChangeSpeed = bulletSpeed;
        }

        bullet->dirChangeMaxTimes = bulletProps->exInts[0];
        bullet->dirChangeNumTimes = 0;
    }
    return 0;
}

void BulletManager::RemoveAllBullets(bool turnIntoItem)
{
    f32 cosine;
    f32 sine;
    f32 offset;
    Laser *laser;
    Bullet *bullet;
    i32 i;
    ZunVec3 itemPos;

    ActiveSlots slots(occupied);
    for (i = slots.Next(); i < Capacity; i = slots.Next())
    {
        bullet = &this->bullets[i];
        if (bullet->state == 5)
        {
            continue;
        }

        if (turnIntoItem)
        {
            g_ItemManager.SpawnItem(&bullet->pos, ITEM_POINT_BULLET, 1);
            ReleaseBullet(i);
        }
        else
        {
            bullet->state = 5;
        }
    }

    for (i = laserSlots.Next(0), laser = lasers + i; i < ARRAY_SIZE_SIGNED(lasers);
         i = laserSlots.Next(i + 1), laser = lasers + i)
    {
        if (!laser->inUse)
        {
            continue;
        }

        if (laser->state < 2)
        {
            laser->state = 2;
            laser->timer.InitializeForPopup();

            if (turnIntoItem)
            {
                offset = laser->startOffset;
                fsincos_wrapper(&sine, &cosine, laser->angle);

                while (laser->endOffset > offset)
                {
                    itemPos.x = cosine * offset + laser->pos.x;
                    itemPos.y = sine * offset + laser->pos.y;
                    itemPos.z = 0.0f;
                    g_ItemManager.SpawnItem(&itemPos, ITEM_POINT_BULLET, 1);
                    offset += 32.0f;
                }
            }
        }

        laser->grazeInterval = 0;
    }
}

void BulletManager::TurnAllBulletsIntoPoints()
{
    this->RemoveAllBullets(true);
}

i32 BulletManager::DespawnBullets(i32 maxBonusScore, bool awardPoints)
{
    i32 bulletScore;
    i32 totalBonusScore;
    i32 awardedBullets;
    i32 i;
    f32 sine;
    f32 cosine;
    f32 offset;
    Laser *laser;
    ZunVec3 itemPos;

    totalBonusScore = 0;
    bulletScore = 2000;
    awardedBullets = 0;
    ActiveSlots slots(occupied);
    for (i = slots.Next(); i < Capacity; i = slots.Next())
    {
        auto &bullet = bullets[i];

        if (awardPoints)
        {
            g_ItemManager.SpawnItem(&bullet.pos, ITEM_POINT_BULLET, 1);
        }

        g_AsciiManager.CreatePopup1(&bullet.pos, bulletScore,
                                    bulletScore >= maxBonusScore ? COLOR_YELLOW : COLOR_WHITE);

        totalBonusScore += bulletScore;
        awardedBullets++;
        bulletScore += 10;

        if (bulletScore > maxBonusScore)
        {
            bulletScore = maxBonusScore;
        }

        bullet.state = 5;
    }

    for (i = laserSlots.Next(0), laser = lasers + i; i < ARRAY_SIZE_SIGNED(lasers);
         i = laserSlots.Next(i + 1), laser = lasers + i)
    {
        if (!laser->inUse)
        {
            continue;
        }

        if (laser->state < 2)
        {
            laser->state = 2;
            laser->timer.InitializeForPopup();

            if (awardPoints)
            {
                g_ItemManager.SpawnItem(&laser->pos, ITEM_POINT_BULLET, 1);
                offset = laser->startOffset;
                fsincos_wrapper(&sine, &cosine, laser->angle);

                while (laser->endOffset > offset)
                {
                    itemPos.x = cosine * offset + laser->pos.x;
                    itemPos.y = sine * offset + laser->pos.y;
                    itemPos.z = 0.0f;
                    g_ItemManager.SpawnItem(&itemPos, ITEM_POINT_BULLET, 1);
                    offset += 32.0f;
                }
            }
        }

        laser->grazeInterval = 0;
    }

    g_GameManager.score += totalBonusScore;

    if (totalBonusScore != 0)
    {
        g_Gui.ShowBonusScore(totalBonusScore);
    }

    return totalBonusScore;
}

ZunResult BulletManager::SpawnBulletPattern(const EnemyBulletShooter *bulletProps)
{
    i32 idx1, idx2;
    f32 angle;

    angle = g_Player.AngleToPlayer(&bulletProps->position);
    for (idx1 = 0; idx1 < bulletProps->count2; idx1++)
    {
        const float speed = TouhouCtr::BulletRowSpeed(bulletProps->speed1, bulletProps->speed2,
                                                      idx1, bulletProps->count2);
        for (idx2 = 0; idx2 < bulletProps->count1; idx2++)
        {
            if (this->SpawnSingleBullet(bulletProps, idx2, idx1, angle, speed) != 0)
            {
                goto out;
            }
        }
    }

out:
    if ((bulletProps->flags & 0x200) != 0)
    {
        g_SoundPlayer.PlaySoundByIdx(bulletProps->sfx);
    }
    return ZUN_SUCCESS;
}

Laser *BulletManager::SpawnLaserPattern(const EnemyLaserShooter *bulletProps)
{
    Laser *laser;
    i32 idx;

    for (laser = this->lasers, idx = 0; idx < ARRAY_SIZE_SIGNED(this->lasers); idx++, laser++)
    {

        if (laser->inUse)
        {
            continue;
        }

        g_AnmManager->SetAndExecuteScriptIdx(&laser->vm0, bulletProps->sprite + ANM_SCRIPT_BULLET3_LASER);
        g_AnmManager->SetActiveSprite(&laser->vm0, laser->vm0.activeSpriteIndex + bulletProps->spriteOffset);

        g_AnmManager->InitializeAndSetSprite(&laser->vm1, g_BulletSpriteOffset16Px[bulletProps->spriteOffset] +
                                                              ANM_SPRITE_BULLET3_SPAWN_BIG_BALL);

        laser->vm1.flags.blendMode = AnmVmBlendMode_One;
        laser->pos = bulletProps->position;
        laser->color = bulletProps->spriteOffset;
        laser->inUse = true;
        laserSlots.Include(idx);
        laser->angle = bulletProps->angle;

        if (bulletProps->type == 0)
        {
            laser->angle += g_Player.AngleToPlayer(&bulletProps->position);
        }

        laser->flags = bulletProps->flags;
        laser->timer.InitializeForPopup();
        laser->startOffset = bulletProps->startOffset;
        laser->endOffset = bulletProps->endOffset;
        laser->startLength = bulletProps->startLength;
        laser->width = bulletProps->width;
        laser->speed = bulletProps->speed;
        laser->startTime = bulletProps->startTime;
        laser->duration = bulletProps->duration;
        laser->endTime = bulletProps->stopTime;
        laser->grazeDelay = bulletProps->grazeDelay;
        laser->grazeInterval = bulletProps->grazeDistance;

        if (laser->startTime == 0)
        {
            laser->state = 1;
        }
        else
        {
            laser->state = 0;
        }
        break;
    }
    return laser;
}

ZunResult BulletManager::RegisterChain(const char *bulletAnmPath)
{
    BulletManager *mgr = &g_BulletManager;

    if (((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1) == 0)
    {
        g_EffectsColor = g_EffectsColorWithTextureBlending;
    }
    else
    {
        g_EffectsColor = g_EffectsColorWithoutTextureBlending;
    }

    mgr->InitializeToZero();
    mgr->bulletAnmPath = bulletAnmPath;
    g_BulletManagerCalcChain.callback = (ChainCallback)BulletManager::OnUpdate;
    g_BulletManagerCalcChain.addedCallback = NULL;
    g_BulletManagerCalcChain.deletedCallback = NULL;
    g_BulletManagerCalcChain.addedCallback = (ChainAddedCallback)BulletManager::AddedCallback;
    g_BulletManagerCalcChain.deletedCallback = (ChainDeletedCallback)BulletManager::DeletedCallback;
    g_BulletManagerCalcChain.arg = mgr;

    if (g_Chain.AddToCalcChain(&g_BulletManagerCalcChain, TH_CHAIN_PRIO_CALC_BULLETMANAGER) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }

    g_BulletManagerDrawChain.callback = (ChainCallback)BulletManager::OnDraw;
    g_BulletManagerDrawChain.addedCallback = NULL;
    g_BulletManagerDrawChain.deletedCallback = NULL;
    g_BulletManagerDrawChain.arg = mgr;
    g_Chain.AddToDrawChain(&g_BulletManagerDrawChain, TH_CHAIN_PRIO_DRAW_BULLETMANAGER);
    return ZUN_SUCCESS;
}

ChainCallbackResult BulletManager::OnUpdate(BulletManager *mgr)
{
    i32 res;
    ZunVec3 laserSize;
    i32 laserColor;
    ZunVec3 laserCenter;
    f32 local_14;

    Bullet *curBullet;
    Laser *curLaser;
    f32 bulletSpeed;
    i32 idx;
    i32 grazeState;

    if (g_GameManager.isTimeStopped)
    {
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }

    TH06_PROFILE_SECTION(itemsTiming, ItemsUpdate);
    g_ItemManager.OnUpdate();
    TH06_PROFILE_STOP(itemsTiming);
    TH06_PROFILE_SECTION(bulletsTiming, BulletsUpdate);
    i32 activeBulletCount = 0;
    ActiveSlots slots(mgr->occupied);
    for (idx = slots.Next(); idx < Capacity; idx = slots.Next())
    {
        curBullet = &mgr->bullets[idx];
        activeBulletCount++;
        switch (curBullet->state)
        {
        case 2:
        case 3:
        case 4:
        {
            constexpr float spawnDivisors[] = {2.0f, 2.5f, 3.0f};
            const float divisor = spawnDivisors[curBullet->state - 2];
            curBullet->pos += curBullet->velocity / divisor * g_Supervisor.effectiveFramerateMultiplier;
            if (g_AnmManager->TickParticle(&curBullet->sprites->effect) == 0)
                break;

            curBullet->state = 1;
            curBullet->timer.InitializeForPopup();
            [[fallthrough]];
        }
        case 1:
            if (curBullet->exFlags != 0)
            {
                if (curBullet->exFlags & 1)
                {
                    if (curBullet->timer.current <= 16)
                    {
                        bulletSpeed = 5.0f - curBullet->timer.AsFramesFloat() * 5.0f / 16.0f;
                        sincosmul(&curBullet->velocity, curBullet->angle, bulletSpeed + curBullet->speed);
                    }
                    else
                    {
                        curBullet->exFlags ^= 1;
                    }
                }
                else if (curBullet->exFlags & 0x10)
                {
                    if (curBullet->timer.current >= curBullet->ex5Int0)
                    {
                        curBullet->exFlags &= ~0x10;
                    }
                    else
                    {
                        curBullet->velocity += curBullet->ex4Acceleration * g_Supervisor.effectiveFramerateMultiplier;
                        curBullet->angle = ZUN_ATAN2F(curBullet->velocity.y, curBullet->velocity.x);
                    }
                }
                else if (curBullet->exFlags & 0x20)
                {
                    if (curBullet->timer.current >= curBullet->ex5Int0)
                    {
                        curBullet->exFlags &= ~0x20;
                    }
                    else
                    {
                        curBullet->angle = utils::AddNormalizeAngle(
                            curBullet->angle, g_Supervisor.effectiveFramerateMultiplier * curBullet->ex5Float1);
                        curBullet->speed += g_Supervisor.effectiveFramerateMultiplier * curBullet->ex5Float0;
                        // Has to be done in asm. Just, great.
                        sincosmul(&curBullet->velocity, curBullet->angle, curBullet->speed);
                    }
                }
                if (curBullet->exFlags & 0x40)
                {
                    if (curBullet->timer.current >= curBullet->dirChangeInterval * (curBullet->dirChangeNumTimes + 1))
                    {
                        curBullet->dirChangeNumTimes++;

                        if (curBullet->dirChangeNumTimes >= curBullet->dirChangeMaxTimes)
                        {
                            curBullet->exFlags &= ~0x40;
                        }

                        curBullet->angle = curBullet->angle + curBullet->dirChangeRotation;
                        curBullet->speed = curBullet->dirChangeSpeed;
                        bulletSpeed = curBullet->speed;
                    }
                    else
                    {
                        bulletSpeed =
                            curBullet->speed - ((curBullet->timer.AsFramesFloat() -
                                                 (curBullet->dirChangeInterval * curBullet->dirChangeNumTimes)) *
                                                curBullet->speed) /
                                                   curBullet->dirChangeInterval;
                    }

                    sincosmul(&curBullet->velocity, curBullet->angle, bulletSpeed);
                }
                else if (curBullet->exFlags & 0x100)
                {
                    if (curBullet->timer.current >= curBullet->dirChangeInterval * (curBullet->dirChangeNumTimes + 1))
                    {
                        curBullet->dirChangeNumTimes++;

                        if (curBullet->dirChangeNumTimes >= curBullet->dirChangeMaxTimes)
                        {
                            curBullet->exFlags &= ~0x100;
                        }

                        curBullet->angle = curBullet->dirChangeRotation;
                        curBullet->speed = curBullet->dirChangeSpeed;
                        bulletSpeed = curBullet->speed;
                    }
                    else
                    {
                        bulletSpeed =
                            curBullet->speed - ((curBullet->timer.AsFramesFloat() -
                                                 (curBullet->dirChangeInterval * curBullet->dirChangeNumTimes)) *
                                                curBullet->speed) /
                                                   curBullet->dirChangeInterval;
                    }

                    sincosmul(&curBullet->velocity, curBullet->angle, bulletSpeed);
                }
                else if (curBullet->exFlags & 0x80)
                {
                    if (curBullet->timer.current >= curBullet->dirChangeInterval * (curBullet->dirChangeNumTimes + 1))
                    {
                        curBullet->dirChangeNumTimes++;

                        if (curBullet->dirChangeNumTimes >= curBullet->dirChangeMaxTimes)
                        {
                            curBullet->exFlags &= ~0x80;
                        }

                        curBullet->angle = g_Player.AngleToPlayer(&curBullet->pos) + curBullet->dirChangeRotation;
                        curBullet->speed = curBullet->dirChangeSpeed;
                        bulletSpeed = curBullet->speed;
                    }
                    else
                    {
                        bulletSpeed =
                            curBullet->speed - ((curBullet->timer.AsFramesFloat() -
                                                 (curBullet->dirChangeInterval * curBullet->dirChangeNumTimes)) *
                                                curBullet->speed) /
                                                   curBullet->dirChangeInterval;
                    }
                    sincosmul(&curBullet->velocity, curBullet->angle, bulletSpeed);
                }
                else if (curBullet->exFlags & 0x400)
                {
                    if (g_GameManager.IsInBounds(curBullet->pos.x, curBullet->pos.y,
                                                 curBullet->sprites->spriteBullet.sprite->widthPx,
                                                 curBullet->sprites->spriteBullet.sprite->heightPx) == 0)
                    {
                        if (curBullet->pos.x < 0.0f || curBullet->pos.x >= 384.0f)
                        {
                            curBullet->angle = -curBullet->angle - ZUN_PI;
                            curBullet->angle = utils::AddNormalizeAngle(curBullet->angle, 0.0);
                        }

                        if (curBullet->pos.y < 0.0f || curBullet->pos.y >= 448.0f)
                        {
                            curBullet->angle = -curBullet->angle;
                        }

                        curBullet->speed = curBullet->dirChangeSpeed;
                        bulletSpeed = curBullet->speed;
                        sincosmul(&curBullet->velocity, curBullet->angle, bulletSpeed);
                        curBullet->dirChangeNumTimes++;

                        if (curBullet->dirChangeNumTimes >= curBullet->dirChangeMaxTimes)
                        {
                            curBullet->exFlags &= ~0x400;
                        }
                    }
                }
                else if (curBullet->exFlags & 0x800)
                {
                    if (g_GameManager.IsInBounds(curBullet->pos.x, curBullet->pos.y,
                                                 curBullet->sprites->spriteBullet.sprite->widthPx,
                                                 curBullet->sprites->spriteBullet.sprite->heightPx) == 0)
                    {
                        if (curBullet->pos.x < 0.0f || curBullet->pos.x >= 384.0f)
                        {
                            curBullet->angle = -curBullet->angle - ZUN_PI;
                            curBullet->angle = utils::AddNormalizeAngle(curBullet->angle, 0.0f);
                        }

                        if (curBullet->pos.y < 0.0f)
                        {
                            curBullet->angle = -curBullet->angle;
                        }

                        curBullet->speed = curBullet->dirChangeSpeed;
                        bulletSpeed = curBullet->speed;
                        sincosmul(&curBullet->velocity, curBullet->angle, bulletSpeed);
                        curBullet->dirChangeNumTimes++;

                        if (curBullet->dirChangeNumTimes >= curBullet->dirChangeMaxTimes)
                        {
                            curBullet->exFlags &= ~0x800;
                        }
                    }
                }
            }

            curBullet->pos += curBullet->velocity * g_Supervisor.effectiveFramerateMultiplier;
            if (g_GameManager.IsInBounds(curBullet->pos.x, curBullet->pos.y,
                                         curBullet->sprites->spriteBullet.sprite->widthPx,
                                         curBullet->sprites->spriteBullet.sprite->heightPx) == 0)
            {
                if ((curBullet->exFlags & 0x40) == 0 && (curBullet->exFlags & 0x100) == 0 &&
                    (curBullet->exFlags & 0x80) == 0 && (curBullet->exFlags & 0x400) == 0 &&
                    (curBullet->exFlags & 0x800) == 0 && curBullet->unk_5c0 == 0)
                {
                    mgr->ReleaseBullet(idx);
                    continue;
                }
                else
                {
                    curBullet->unk_5c0++;

                    if (curBullet->unk_5c0 >= 0x100)
                    {
                        mgr->ReleaseBullet(idx);
                        continue;
                    }
                }
            }
            else
            {
                curBullet->unk_5c0 = 0;
            }

            if (curBullet->isGrazed == 0)
            {
                grazeState = g_Player.CheckGraze(&curBullet->pos, &curBullet->sprites->grazeSize);

                if (grazeState == 1)
                {
                    curBullet->isGrazed = 1;
                    goto bulletGrazed;
                }
                else if (grazeState == 2)
                {
                    curBullet->state = 5;
                    g_ItemManager.SpawnItem(&curBullet->pos, ITEM_POINT_BULLET, 1);
                }
            }
            else if (curBullet->isGrazed == 1)
            {
            bulletGrazed:
                grazeState = g_Player.CalcKillBoxCollision(&curBullet->pos, &curBullet->sprites->grazeSize);
                if (grazeState != 0)
                {
                    curBullet->state = 5;
                    if (grazeState == 2)
                    {
                        g_ItemManager.SpawnItem(&curBullet->pos, ITEM_POINT_BULLET, 1);
                    }
                }
            }
            if (curBullet->sprites->spriteBullet.currentInstruction)
                g_AnmManager->TickParticle(&curBullet->sprites->spriteBullet);
            break;
        case 5:
            curBullet->pos += curBullet->velocity / 2.0f * g_Supervisor.effectiveFramerateMultiplier;
            if (g_AnmManager->TickParticle(&curBullet->sprites->cancel) != 0)
            {
                mgr->ReleaseBullet(idx);
                continue;
            }
            break;
        }
        curBullet->timer.Tick();
    }
    mgr->bulletCount = activeBulletCount;
    TH06_PROFILE_STOP(bulletsTiming);

    TH06_PROFILE_SECTION(lasersTiming, LasersUpdate);
    for (idx = mgr->laserSlots.Next(0), curLaser = mgr->lasers + idx; idx < ARRAY_SIZE_SIGNED(mgr->lasers);
         idx = mgr->laserSlots.Next(idx + 1), curLaser = mgr->lasers + idx)
    {
        if (!curLaser->inUse)
        {
            mgr->laserSlots.Exclude(idx);
            continue;
        }

        curLaser->endOffset += g_Supervisor.effectiveFramerateMultiplier * curLaser->speed;

        if (curLaser->startLength < curLaser->endOffset - curLaser->startOffset)
        {
            curLaser->startOffset = curLaser->endOffset - curLaser->startLength;
        }

        if (curLaser->startOffset < 0.0f)
        {
            curLaser->startOffset = 0.0f;
        }

        laserSize.y = curLaser->width / 2.0f;
        laserSize.x = curLaser->endOffset - curLaser->startOffset;
        laserCenter.x = (curLaser->endOffset - curLaser->startOffset) / 2.0f + curLaser->startOffset + curLaser->pos.x;
        laserCenter.y = curLaser->pos.y;
        curLaser->vm0.scaleX = curLaser->width / curLaser->vm0.sprite->widthPx;
        local_14 = curLaser->endOffset - curLaser->startOffset;
        curLaser->vm0.scaleY = local_14 / curLaser->vm0.sprite->heightPx;
        curLaser->vm0.rotation.z = ZUN_PI / 2.0f - curLaser->angle;

        switch (curLaser->state)
        {
        case 0:
            if (curLaser->flags & 1)
            {
                laserColor = curLaser->timer.AsFramesFloat() * 255.0f / curLaser->startTime;

                if (255 < laserColor)
                {
                    laserColor = 255;
                }

                // BUG: Overwrites RGB with black instead of only setting alpha
                curLaser->vm0.color = laserColor << 24;
            }
            else
            {
                res = ZUN_MIN(curLaser->startTime, 30);
                if (curLaser->startTime - res < curLaser->timer.AsFrames())
                {
                    local_14 = curLaser->timer.AsFramesFloat() * curLaser->width / curLaser->startTime;
                }
                else
                {
                    local_14 = 1.2f;
                }

                curLaser->vm0.scaleX = local_14 / 16.0f;
                laserSize.x = local_14 / 2.0f;
            }

            if (curLaser->timer.current >= curLaser->grazeDelay)
            {
                g_Player.CalcLaserHitbox(&laserCenter, &laserSize, &curLaser->pos, curLaser->angle,
                                         curLaser->timer.AsFrames() % 12 == 0);
            }

            if (curLaser->timer.current < curLaser->startTime)
            {
                break;
            }

            curLaser->timer.InitializeForPopup();
            curLaser->state++;
        case 1:
            g_Player.CalcLaserHitbox(&laserCenter, &laserSize, &curLaser->pos, curLaser->angle,
                                     curLaser->timer.AsFrames() % 12 == 0);

            if (curLaser->timer.current < curLaser->duration)
            {
                break;
            }

            curLaser->timer.InitializeForPopup();
            curLaser->state++;

            if (curLaser->endTime == 0)
            {
                curLaser->inUse = 0;
                continue;
            }
        case 2:
            if (curLaser->flags & 1)
            {
                laserColor = curLaser->timer.AsFramesFloat() * 255.0f / curLaser->startTime;

                if (255 < laserColor)
                {
                    laserColor = 255;
                }

                // BUG: Overwrites RGB with black instead of only setting alpha
                curLaser->vm0.color = laserColor << 24;
            }
            else
            {
                if (0 < curLaser->endTime)
                {
                    local_14 =
                        curLaser->width - (curLaser->timer.AsFramesFloat() * curLaser->width) / curLaser->endTime;
                    curLaser->vm0.scaleX = local_14 / 16.0f;
                    laserSize.x = local_14 / 2.0f;
                }
            }

            if (curLaser->timer.current < curLaser->grazeInterval)
            {
                g_Player.CalcLaserHitbox(&laserCenter, &laserSize, &curLaser->pos, curLaser->angle,
                                         curLaser->timer.AsFrames() % 12 == 0);
            }

            if (curLaser->timer.current < curLaser->endTime)
            {
                break;
            }

            curLaser->inUse = 0;
            continue;
        }

        if (curLaser->startOffset >= 640.0f)
        {
            curLaser->inUse = 0;
        }

        curLaser->timer.Tick();
        g_AnmManager->ExecuteScript(&curLaser->vm0);
    }
    TH06_PROFILE_STOP(lasersTiming);

    mgr->time.Tick();
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}

ChainCallbackResult BulletManager::OnDraw(BulletManager *mgr)
{
    i32 idx;
    f32 sine;
    Laser *curLaser;
    f32 cosine;
    Bullet *curBullet1;
    Bullet *curBullet2;

    g_AnmManager->SetDepthFunc(DEPTH_FUNC_ALWAYS);

    TH06_PROFILE_SECTION(lasersTiming, LasersDraw);
    for (idx = mgr->laserSlots.Next(0), curLaser = mgr->lasers + idx; idx < ARRAY_SIZE_SIGNED(mgr->lasers);
         idx = mgr->laserSlots.Next(idx + 1), curLaser = mgr->lasers + idx)
    {
        if (!curLaser->inUse)
        {
            continue;
        }
        fsincos_wrapper(&sine, &cosine, curLaser->angle);
        const TouhouCtr::LaserGeometry beam{curLaser->pos.x, curLaser->pos.y, cosine, sine,
                                            curLaser->startOffset, curLaser->endOffset};
        beam.Draw<TouhouCtr::FlareFallback::Negative>(
            curLaser->width, curLaser->speed, true,
            [&](float x, float y, float) {
                curLaser->vm0.pos.x = x;
                curLaser->vm0.pos.y = y;
                curLaser->vm0.pos.z = 0.0f;
                curLaser->color = COLOR_COMBINE_ALPHA(COLOR_WHITE, curLaser->color);
                g_AnmManager->Draw3(&curLaser->vm0);
            },
            [&](float x, float y, float scale) {
                curLaser->vm1.pos.x = x;
                curLaser->vm1.pos.y = y;
                curLaser->vm1.pos.z = 0.0f;
                curLaser->vm1.color = curLaser->vm0.color;
                curLaser->vm1.flags.colorOp = AnmVmColorOp_Add;
                curLaser->vm1.color = COLOR_SET_ALPHA2(curLaser->vm1.color, 0xff);
                curLaser->vm1.scaleX = curLaser->vm1.scaleY = scale;
                g_AnmManager->Draw3(&curLaser->vm1);
            });
    }
    TH06_PROFILE_STOP(lasersTiming);

    TH06_PROFILE_SECTION(itemsTiming, ItemsDraw);
    g_ItemManager.OnDraw();
    TH06_PROFILE_STOP(itemsTiming);

#ifdef __3DS__
    TH06_PROFILE_SECTION(bulletsTiming, BulletsDraw);
    if (g_Supervisor.hasD3dHardwareVertexProcessing)
        mgr->drawOrder.Each([&](unsigned index) { BulletManager::DrawBullet(&mgr->bullets[index]); });
    else
        mgr->DrawBulletRuns();
#else
    if (g_Supervisor.hasD3dHardwareVertexProcessing)
    {
        for (curBullet1 = &mgr->bullets[0], idx = 0; idx < ARRAY_SIZE_SIGNED(mgr->bullets); idx++, curBullet1++)
        {
            if (curBullet1->state == 0)
            {
                continue;
            }

            if (curBullet1->sprites->bulletHeight > 16)
            {
                BulletManager::DrawBullet(curBullet1);
            }
        }

        for (curBullet1 = &mgr->bullets[0], idx = 0; idx < ARRAY_SIZE_SIGNED(mgr->bullets); idx++, curBullet1++)
        {
            if (curBullet1->state == 0)
            {
                continue;
            }

            if (curBullet1->sprites->bulletHeight == 16 &&
                (curBullet1->sprites->spriteBullet.anmFileIndex == ANM_SCRIPT_BULLET3_RING_BALL ||
                 curBullet1->sprites->spriteBullet.anmFileIndex == ANM_SCRIPT_BULLET3_BALL))
            {
                BulletManager::DrawBullet(curBullet1);
            }
        }

        for (curBullet1 = &mgr->bullets[0], idx = 0; idx < ARRAY_SIZE_SIGNED(mgr->bullets); idx++, curBullet1++)
        {
            if (curBullet1->state == 0)
            {
                continue;
            }

            if (curBullet1->sprites->bulletHeight == 16 &&
                curBullet1->sprites->spriteBullet.anmFileIndex != ANM_SCRIPT_BULLET3_RING_BALL &&
                curBullet1->sprites->spriteBullet.anmFileIndex != ANM_SCRIPT_BULLET3_BALL)
            {
                BulletManager::DrawBullet(curBullet1);
            }
        }

        for (curBullet1 = &mgr->bullets[0], idx = 0; idx < ARRAY_SIZE_SIGNED(mgr->bullets); idx++, curBullet1++)
        {
            if (curBullet1->state == 0)
            {
                continue;
            }

            if (curBullet1->sprites->bulletHeight == 8)
            {
                BulletManager::DrawBullet(curBullet1);
            }
        }
    }
    else
    {
        for (curBullet2 = &mgr->bullets[0], idx = 0; idx < ARRAY_SIZE_SIGNED(mgr->bullets); idx++, curBullet2++)
        {
            if (curBullet2->state == 0)
            {
                continue;
            }

            if (curBullet2->sprites->bulletHeight > 16)
            {
                BulletManager::DrawBulletNoHwVertex(curBullet2, idx);
            }
        }

        for (curBullet2 = &mgr->bullets[0], idx = 0; idx < ARRAY_SIZE_SIGNED(mgr->bullets); idx++, curBullet2++)
        {
            if (curBullet2->state == 0)
            {
                continue;
            }

            if (curBullet2->sprites->bulletHeight == 16 &&
                (curBullet2->sprites->spriteBullet.anmFileIndex == ANM_SCRIPT_BULLET3_RING_BALL ||
                 curBullet2->sprites->spriteBullet.anmFileIndex == ANM_SCRIPT_BULLET3_BALL))
            {
                BulletManager::DrawBulletNoHwVertex(curBullet2, idx);
            }
        }

        for (curBullet2 = &mgr->bullets[0], idx = 0; idx < ARRAY_SIZE_SIGNED(mgr->bullets); idx++, curBullet2++)
        {
            if (curBullet2->state == 0)
            {
                continue;
            }

            if (curBullet2->sprites->bulletHeight == 16 &&
                curBullet2->sprites->spriteBullet.anmFileIndex != ANM_SCRIPT_BULLET3_RING_BALL &&
                curBullet2->sprites->spriteBullet.anmFileIndex != ANM_SCRIPT_BULLET3_BALL)
            {
                BulletManager::DrawBulletNoHwVertex(curBullet2, idx);
            }
        }

        for (curBullet2 = &mgr->bullets[0], idx = 0; idx < ARRAY_SIZE_SIGNED(mgr->bullets); idx++, curBullet2++)
        {
            if (curBullet2->state == 0)
            {
                continue;
            }

            if (curBullet2->sprites->bulletHeight == 8)
            {
                BulletManager::DrawBulletNoHwVertex(curBullet2, idx);
            }
        }
    }

#endif

    g_AnmManager->SetDepthFunc(DEPTH_FUNC_LEQUAL);

    return CHAIN_CALLBACK_RESULT_CONTINUE;
}

void BulletManager::DrawBullet(Bullet *bullet)
{
    AnmVm *anmVm = &bullet->DrawSprite();

    anmVm->pos.x = bullet->pos.x;
    anmVm->pos.y = bullet->pos.y;
    anmVm->pos.z = 0.0;
    anmVm->color = COLOR_COMBINE_ALPHA(COLOR_WHITE, anmVm->color);

    if (anmVm->autoRotate != 0)
    {
        anmVm->rotation.z = (ZUN_PI / 2.0f) - bullet->angle;
    }

    g_AnmManager->Draw2(anmVm);
}

static AnmVm *PrepareBulletSprite(Bullet *bullet)
{
    AnmVm *anmVm = &bullet->DrawSprite();

    anmVm->pos.x = g_GameManager.arcadeRegionTopLeftPos.x + bullet->pos.x;
    anmVm->pos.y = g_GameManager.arcadeRegionTopLeftPos.y + bullet->pos.y;
    anmVm->pos.z = 0.0;
    anmVm->color = COLOR_COMBINE_ALPHA(COLOR_WHITE, anmVm->color);

    if (anmVm->autoRotate != 0)
    {
        anmVm->rotation.z = (ZUN_PI / 2.0f) - bullet->angle;
    }

    return anmVm;
}

#ifdef __3DS__
void BulletManager::DrawBulletRuns()
{
    // Leave a margin for the rotated half-pixel offset and center rounding.
    // Boundary sprites still take the exact four-corner clipping path.
    const auto &view = g_Supervisor.viewport;
    const float left = view.x + 2.f;
    const float right = view.x + view.width - 2.f;
    const float top = view.y + 2.f;
    const float bottom = view.y + view.height - 2.f;
    const bool buffered = !(g_Supervisor.cfg.opts & (1u << GCOS_DONT_USE_VERTEX_BUF));
    using Rotated = AnmManager::RotatedBullet;
    TouhouCtr::OrderedSpriteRun<const AnmVm *, ZunVec3, 64> straight;
    TouhouCtr::OrderedSpriteRun<const AnmVm *, Rotated, 64> angled;
    const auto drawStraight = [](const AnmVm *first, const ZunVec3 *positions, unsigned count) {
        g_AnmManager->DrawRepeatedSprite(first, positions, count);
    };
    const auto drawAngled = [](const AnmVm *, const Rotated *sprites, unsigned count) {
        g_AnmManager->DrawRotatedRun(sprites, count);
    };
    const auto compatible = [](const AnmVm *first, const AnmVm *vm) {
        return vm->color == first->color && vm->flags.SameDrawState(first->flags);
    };
    const auto sameSprite = [&](const AnmVm *first, const AnmVm *vm) {
        return vm->sprite == first->sprite && vm->scaleX == first->scaleX &&
               vm->scaleY == first->scaleY && compatible(first, vm);
    };
    const auto sameAtlas = [&](const AnmVm *first, const AnmVm *vm) {
        return vm->sprite->sourceFileIndex == first->sprite->sourceFileIndex && compatible(first, vm);
    };
    const auto flush = [&] {
        straight.Flush(drawStraight);
        angled.Flush(drawAngled);
    };

    drawOrder.Each([&](unsigned index) {
        auto *vm = PrepareBulletSprite(&bullets[index]);
        const bool rotated = vm->rotation.z != 0;
        if (buffered && vm->flags.isVisible && vm->flags.flag1 && !vm->flags.anchor && (vm->color >> 24) &&
            vm->pos.x >= left && vm->pos.x <= right && vm->pos.y >= top && vm->pos.y <= bottom)
        {
            if (rotated)
            {
                straight.Flush(drawStraight);
                angled.Append(vm, {vm, &g_BulletShapes[index]}, sameAtlas, drawAngled);
            }
            else
            {
                angled.Flush(drawAngled);
                straight.Append(vm, vm->pos, sameSprite, drawStraight);
            }
            return;
        }
        flush();
        if (rotated)
            g_AnmManager->DrawRotatedBullet(vm, g_BulletShapes[index]);
        else
            g_AnmManager->DrawNoRotation(vm);
    });
    flush();
}
#else
void BulletManager::DrawBulletNoHwVertex(Bullet *bullet, unsigned index)
{
    g_AnmManager->Draw(PrepareBulletSprite(bullet));
}
#endif

ZunResult BulletManager::AddedCallback(BulletManager *mgr)
{
    u32 idx;

    if (g_Supervisor.curState != SUPERVISOR_STATE_GAMEMANAGER_REINIT)
    {
        if (g_AnmManager->LoadAnm(ANM_FILE_BULLET3, "data/etama3.anm", ANM_OFFSET_BULLET3) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }

        if (g_AnmManager->LoadAnm(ANM_FILE_BULLET4, "data/etama4.anm", ANM_OFFSET_BULLET4) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
    }

#ifdef __3DS__
    g_ItemManager.PrepareSprites();
#endif
    for (idx = 0; idx < 10; idx++)
    {
        g_AnmManager->SetAndExecuteScriptIdx(&mgr->bulletTypeTemplates[idx].spriteBullet,
                                             g_BulletTypeInfos[idx].bulletAnmScriptIdx);
        g_AnmManager->SetAndExecuteScriptIdx(&mgr->bulletTypeTemplates[idx].spriteSpawnEffectFast,
                                             g_BulletTypeInfos[idx].bulletSpawnEffectFastAnmScriptIdx);
        g_AnmManager->SetAndExecuteScriptIdx(&mgr->bulletTypeTemplates[idx].spriteSpawnEffectNormal,
                                             g_BulletTypeInfos[idx].bulletSpawnEffectNormalAnmScriptIdx);
        g_AnmManager->SetAndExecuteScriptIdx(&mgr->bulletTypeTemplates[idx].spriteSpawnEffectSlow,
                                             g_BulletTypeInfos[idx].bulletSpawnEffectSlowAnmScriptIdx);
        g_AnmManager->SetAndExecuteScriptIdx(&mgr->bulletTypeTemplates[idx].spriteSpawnEffectDonut,
                                             g_BulletTypeInfos[idx].bulletSpawnEffectDonutAnmScriptIdx);
        mgr->bulletTypeTemplates[idx].spriteBullet.baseSpriteIndex =
            mgr->bulletTypeTemplates[idx].spriteBullet.activeSpriteIndex;
        mgr->bulletTypeTemplates[idx].bulletHeight = mgr->bulletTypeTemplates[idx].spriteBullet.sprite->heightPx;

        if (mgr->bulletTypeTemplates[idx].spriteBullet.sprite->heightPx <= 8.0f)
        {
            mgr->bulletTypeTemplates[idx].grazeSize.x = 4.0f;
            mgr->bulletTypeTemplates[idx].grazeSize.y = 4.0f;
        }
        else if (mgr->bulletTypeTemplates[idx].spriteBullet.sprite->heightPx <= 16.0f)
        {
            switch (g_BulletTypeInfos[idx].bulletAnmScriptIdx)
            {
            case ANM_SCRIPT_BULLET3_RICE:
                mgr->bulletTypeTemplates[idx].grazeSize.x = 4.0f;
                mgr->bulletTypeTemplates[idx].grazeSize.y = 4.0f;
                break;
            case ANM_SCRIPT_BULLET3_KUNAI:
                mgr->bulletTypeTemplates[idx].grazeSize.x = 5.0f;
                mgr->bulletTypeTemplates[idx].grazeSize.y = 5.0f;
                break;
            case ANM_SCRIPT_BULLET3_SHARD:
                mgr->bulletTypeTemplates[idx].grazeSize.x = 4.0f;
                mgr->bulletTypeTemplates[idx].grazeSize.y = 4.0f;
                break;
            default:
                mgr->bulletTypeTemplates[idx].grazeSize.x = 6.0f;
                mgr->bulletTypeTemplates[idx].grazeSize.y = 6.0f;
                break;
            }
        }
        else if (mgr->bulletTypeTemplates[idx].spriteBullet.sprite->heightPx <= 32.0f)
        {
            switch (g_BulletTypeInfos[idx].bulletAnmScriptIdx)
            {
            case ANM_SCRIPT_BULLET3_FIREBALL:
                mgr->bulletTypeTemplates[idx].grazeSize.x = 11.0f;
                mgr->bulletTypeTemplates[idx].grazeSize.y = 11.0f;
                break;
            case ANM_SCRIPT_BULLET3_DAGGER:
                mgr->bulletTypeTemplates[idx].grazeSize.x = 9.0f;
                mgr->bulletTypeTemplates[idx].grazeSize.y = 9.0f;
                break;
            default:
                mgr->bulletTypeTemplates[idx].grazeSize.x = 16.0f;
                mgr->bulletTypeTemplates[idx].grazeSize.y = 16.0f;
            }
        }
        else
        {
            mgr->bulletTypeTemplates[idx].grazeSize.x = 32.0f;
            mgr->bulletTypeTemplates[idx].grazeSize.y = 32.0f;
        }
    }

    memset(&g_ItemManager, 0, sizeof(ItemManager));
    return ZUN_SUCCESS;
}

ZunResult BulletManager::DeletedCallback(BulletManager *arg)
{
    if ((i32)(g_Supervisor.curState != SUPERVISOR_STATE_GAMEMANAGER_REINIT))
    {
        g_AnmManager->ReleaseAnm(ANM_FILE_BULLET3);
        g_AnmManager->ReleaseAnm(ANM_FILE_BULLET4);
    }

    return ZUN_SUCCESS;
}

void BulletManager::CutChain()
{
    g_Chain.Cut(&g_BulletManagerCalcChain);
    g_Chain.Cut(&g_BulletManagerDrawChain);
}
