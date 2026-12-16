#include "gameplay/ItemManager.hpp"
#include <iterator>
#ifdef __3DS__
#include "platform/3ds/system/Settings.hpp"
#include "animation/CopyAnimation.hpp"
#endif

#include "animation/AnmManager.hpp"
#include "graphics/AsciiManager.hpp"
#include "gameplay/Gui.hpp"
#include "gameplay/Player.hpp"
#include "core/Rng.hpp"
#include "audio/SoundPlayer.hpp"
#include "core/utils.hpp"

// #include <d3dx8math.h>

ItemManager g_ItemManager;

ItemManager::ItemManager() {

};

#ifdef __3DS__
namespace
{
AnmVm pickupSprites[ITEM_POINT_BULLET + 1];
}

void ItemManager::PrepareSprites()
{
    // Refresh after loading the bullet sheets, including practice retries.
    for (unsigned type = 0; type < std::size(pickupSprites); ++type)
        g_AnmManager->PrepareStaticSprite(pickupSprites[type], ANM_SCRIPT_BULLET3_ITEMS_START + type);
}
#endif

void ItemManager::SpawnItem(const ZunVec3 *position, ItemType itemType, i32 state)
{
    Item *item;
    i32 idx;

    // Bullet cancellation can request more items than the pool holds.
    // A full circular scan would leave nextIndex unchanged.
    if (itemCount == std::size(items) - 1)
        return;

    item = &this->items[this->nextIndex];
    for (idx = 0; idx < ARRAY_SIZE_SIGNED(this->items) - 1; idx++)
    {
        this->nextIndex++;
        if (item->isInUse)
        {
            if (this->nextIndex >= ARRAY_SIZE_SIGNED(this->items) - 1)
            {
                this->nextIndex = 0;
                item = &this->items[0];
            }
            else
            {
                item++;
            }
            continue;
        }
        if (this->nextIndex >= ARRAY_SIZE_SIGNED(this->items) - 1)
        {
            this->nextIndex = 0;
        }
        activeItems.Include(item - items);
        item->isInUse = 1;
        ++itemCount;
        item->currentPosition = *position;
        item->startPosition.x = 0.0f;
        item->startPosition.y = -2.2f;
        item->startPosition.z = 0.0f;
        item->itemType = itemType;
        item->state = state;
        item->timer.InitializeForPopup();
        if (state == 2)
        {
            // From 48.0f to 336.0f
            item->targetPosition.x = g_Rng.GetRandomF32ZeroToOne() * 288.0f + 48.0f;
            // From -64.0 to 128.0f
            item->targetPosition.y = g_Rng.GetRandomF32ZeroToOne() * 192.0f - 64.0f;
            item->targetPosition.z = 0.0;
            item->startPosition = item->currentPosition;
        }
#ifdef __3DS__
        if (unsigned(itemType) < std::size(pickupSprites) && pickupSprites[itemType].sprite)
            CopyAnimation(item->sprite, pickupSprites[itemType]);
        else
#endif
            g_AnmManager->SetAndExecuteScriptIdx(&item->sprite, ANM_SCRIPT_BULLET3_ITEMS_START + itemType);
        item->sprite.color = COLOR_WHITE;
        item->unk_142 = 1;
        return;
    }
    return;
}

static const i32 g_PowerUpThresholds[11] = {8, 16, 32, 48, 64, 80, 96, 128, 999, 1, 0};
static const i32 g_PowerItemScore[31] = {10,   20,   30,   40,   50,   60,    70,    80,    90,   100,  200,
                                         300,  400,  500,  600,  700,  800,   900,   1000,  2000, 3000, 4000,
                                         5000, 6000, 7000, 8000, 9000, 10000, 11000, 12000, 51200};

static inline i32 calculatePointScore(const Item *curItem, i32 scoreAcquiredItemTop, i32 scoreAcquiredItemBottom,
                                      i32 posMultiplier)
{
    return ((i32)curItem->currentPosition.y < 128)
               ? scoreAcquiredItemTop
               : (scoreAcquiredItemBottom - (((i32)curItem->currentPosition.y - 128) * posMultiplier));
}

static const ZunVec3 g_ItemSize(16.0f, 16.0f, 16.0f);

void ItemManager::OnUpdate()
{
    if (!itemCount)
        return;

    i32 iVar9;
    i32 iVar8;
    i32 itemScore;
    i32 idx3;
    i32 idx2;
    Item *curItem;
    f32 fVar5;
    f32 playerAngle;
    i32 itemAcquired;

    itemAcquired = false;
    for (unsigned slot = activeItems.Next(0); slot < std::size(items); slot = activeItems.Next(slot + 1))
    {
        curItem = &items[slot];
        if (!curItem->isInUse)
        {
            continue;
        }
#ifdef __3DS__
        // Death drops must join collection even during their scatter animation.
        if (curItem->state == 2 && CtrSettings::CollectAtTop(g_GameManager.currentPower, g_Player.positionCenter.y))
        {
            curItem->state = 1;
            curItem->startPosition = ZunVec3(0, 0, 0);
        }
        else if (curItem->state == 2 && curItem->timer.current >= 60)
        {
            curItem->state = 0;
            curItem->startPosition = ZunVec3(0, 0, 0);
        }
#endif
        if (curItem->state == 2)
        {
            if ((i32)(60 > curItem->timer.current))
            {
                fVar5 = curItem->timer.AsFramesFloat() / 60.0f;
                curItem->currentPosition = curItem->targetPosition * fVar5 + curItem->startPosition * (1.0f - fVar5);
                goto yolo;
            }
            else if ((i32)(curItem->timer.current == 60))
            {
                curItem->startPosition = ZunVec3(0.0f, 0.0f, 0.0f);
            }
        }
        else
        {
            if (curItem->state == 1 ||
#ifdef __3DS__
                CtrSettings::CollectAtTop(g_GameManager.currentPower, g_Player.positionCenter.y)
#else
                (128 <= g_GameManager.currentPower && g_Player.positionCenter.y < 128.0f)
#endif
            )
            {
                playerAngle = g_Player.AngleToPlayer(&curItem->currentPosition);
                sincosmul(&curItem->startPosition, playerAngle, 8.0f);
                curItem->state = 1;
            }
            else
            {
                curItem->startPosition.x = 0.0;
                curItem->startPosition.z = 0.0;
                if (curItem->startPosition.y < -2.2f)
                {
                    curItem->startPosition.y = -2.2f;
                }
            }
        }
        curItem->currentPosition += curItem->startPosition * g_Supervisor.effectiveFramerateMultiplier;
        if (g_GameManager.arcadeRegionSize.y + (f32)GAME_REGION_TOP <= curItem->currentPosition.y)
        {
            curItem->isInUse = 0;
            activeItems.Exclude(slot);
            --itemCount;
            g_GameManager.DecreaseSubrank(3);
            continue;
        }
        if (curItem->startPosition.y < 3.0f)
        {
            curItem->startPosition.y += g_Supervisor.effectiveFramerateMultiplier * 0.03f;
        }
        else
        {
            curItem->startPosition.y = 3.0f;
        }
    yolo:
        if (g_Player.CalcItemBoxCollision(&curItem->currentPosition, &g_ItemSize))
        {
            switch (curItem->itemType)
            {
            case ITEM_POWER_SMALL:
                if (g_GameManager.currentPower >= 128)
                {
                    g_GameManager.powerItemCountForScore++;
                    if ((u32)g_GameManager.powerItemCountForScore >= 31)
                    {
                        g_GameManager.powerItemCountForScore = 30;
                    }
                    itemScore = g_PowerItemScore[g_GameManager.powerItemCountForScore];
                    g_GameManager.AddScore(itemScore);
                    g_AsciiManager.CreatePopup1(&curItem->currentPosition, itemScore, itemScore >= 12800 ? -256 : -1);
                }
                else
                {
                    idx2 = 0;
                    while (g_GameManager.currentPower >= g_PowerUpThresholds[idx2])
                    {
                        idx2++;
                    }
                    iVar8 = idx2;
                    g_GameManager.powerItemCountForScore = 0;
                    g_GameManager.currentPower++;
                    if (g_GameManager.currentPower >= 128)
                    {
                        g_GameManager.currentPower = 128;
                        g_BulletManager.TurnAllBulletsIntoPoints();
                        g_Gui.ShowFullPowerMode(0);
                    }
                    g_GameManager.AddScore(10);
                    g_Gui.flags.flag2 = 2;
                    while (g_GameManager.currentPower >= g_PowerUpThresholds[idx2])
                    {
                        idx2++;
                    }
                    if (idx2 != iVar8)
                    {
                        g_AsciiManager.CreatePopup1(&curItem->currentPosition, -1, 0xff80c0ff);
                        g_SoundPlayer.PlaySoundByIdx(SOUND_POWERUP);
                    }
                    else
                    {
                        g_AsciiManager.CreatePopup1(&curItem->currentPosition, 10, COLOR_WHITE);
                    }
                }
                g_GameManager.IncreaseSubrank(1);
                break;
            case ITEM_POINT:
                switch (g_GameManager.difficulty)
                {
                case EASY:
                case NORMAL:
                    itemScore = calculatePointScore(curItem, 100000, 60000, 100);
                    g_AsciiManager.CreatePopup1(&curItem->currentPosition, itemScore, itemScore >= 100000 ? -256 : -1);
                    break;
                case HARD:
                    itemScore = calculatePointScore(curItem, 150000, 100000, 180);
                    g_AsciiManager.CreatePopup1(&curItem->currentPosition, itemScore, itemScore >= 150000 ? -256 : -1);
                    break;
                case LUNATIC:
                    itemScore = calculatePointScore(curItem, 200000, 150000, 270);
                    g_AsciiManager.CreatePopup1(&curItem->currentPosition, itemScore, itemScore >= 200000 ? -256 : -1);
                    break;
                case EXTRA:
                    itemScore = calculatePointScore(curItem, 300000, 200000, 400);
                    g_AsciiManager.CreatePopup1(&curItem->currentPosition, itemScore, itemScore >= 300000 ? -256 : -1);
                    break;
                }
                g_GameManager.score += itemScore;
                g_GameManager.pointItemsCollectedInStage++;
                g_GameManager.pointItemsCollected++;
                g_Gui.flags.flag4 = 2;
                if (curItem->currentPosition.y < 128.0f)
                {
                    g_GameManager.IncreaseSubrank(30);
                }
                else
                {
                    g_GameManager.IncreaseSubrank(3);
                }
                break;
            case ITEM_POWER_BIG:
                if (g_GameManager.currentPower >= 128)
                {
                    g_GameManager.powerItemCountForScore += 8;
                    if (31 <= (u32)g_GameManager.powerItemCountForScore)
                    {
                        g_GameManager.powerItemCountForScore = 30;
                    }
                    itemScore = g_PowerItemScore[g_GameManager.powerItemCountForScore];
                    g_GameManager.score += itemScore;
                    g_AsciiManager.CreatePopup1(&curItem->currentPosition, itemScore, itemScore >= 12800 ? -256 : -1);
                }
                else
                {
                    idx3 = 0;
                    while (g_GameManager.currentPower >= g_PowerUpThresholds[idx3])
                    {
                        idx3++;
                    }
                    iVar9 = idx3;
                    g_GameManager.currentPower += 8;
                    if (128 <= g_GameManager.currentPower)
                    {
                        g_GameManager.currentPower = 128;
                        g_BulletManager.TurnAllBulletsIntoPoints();
                        g_Gui.ShowFullPowerMode(0);
                    }
                    g_Gui.flags.flag2 = 2;
                    g_GameManager.AddScore(10);
                    while (g_GameManager.currentPower >= g_PowerUpThresholds[idx3])
                    {
                        idx3++;
                    }
                    if (idx3 != iVar9)
                    {
                        g_AsciiManager.CreatePopup1(&curItem->currentPosition, -1, 0xff80c0ff);
                        g_SoundPlayer.PlaySoundByIdx(SOUND_POWERUP);
                    }
                    else
                    {
                        g_AsciiManager.CreatePopup1(&curItem->currentPosition, 10, COLOR_WHITE);
                    }
                }
                break;
            case ITEM_BOMB:
                if (g_GameManager.bombsRemaining < 8)
                {
                    g_GameManager.bombsRemaining++;
                    g_Gui.flags.flag1 = 2;
                }
                g_GameManager.IncreaseSubrank(5);
                break;
            case ITEM_LIFE:
                if (g_GameManager.livesRemaining < 8)
                {
                    g_GameManager.livesRemaining++;
                    g_Gui.flags.flag0 = 2;
                }
                g_GameManager.IncreaseSubrank(200);
                g_SoundPlayer.PlaySoundByIdx(SOUND_1UP);
                break;
            case ITEM_FULL_POWER:
                if (g_GameManager.currentPower < 128)
                {
                    g_BulletManager.TurnAllBulletsIntoPoints();
                    g_Gui.ShowFullPowerMode(0);
                    g_SoundPlayer.PlaySoundByIdx(SOUND_POWERUP);
                    g_AsciiManager.CreatePopup1(&curItem->currentPosition, -1, 0xff80c0ff);
                }
                g_GameManager.currentPower = 128;
                g_GameManager.AddScore(1000);
                g_AsciiManager.CreatePopup1(&curItem->currentPosition, 1000, COLOR_WHITE);
                g_Gui.flags.flag2 = 2;
                break;
            case ITEM_POINT_BULLET:
                itemScore = (g_GameManager.grazeInStage / 3) * 10 + 500;
                if (g_Player.bombInfo.isInUse != 0)
                {
                    itemScore = 100;
                }
                g_GameManager.score += itemScore;
                g_AsciiManager.CreatePopup2(&curItem->currentPosition, itemScore, COLOR_WHITE);
                break;
            }
            curItem->isInUse = 0;
            activeItems.Exclude(slot);
            --itemCount;
            itemAcquired = true;
            continue;
        }
        curItem->timer.Tick();
        if (curItem->sprite.currentInstruction)
            g_AnmManager->ExecuteScript(&curItem->sprite);
    }
    if (itemAcquired)
    {
        g_SoundPlayer.PlaySoundByIdx(SOUND_15);
    }
    return;
}

void ItemManager::RemoveAllItems()
{
    if (!itemCount)
        return;

    for (unsigned slot = activeItems.Next(0); slot < std::size(items); slot = activeItems.Next(slot + 1))
    {
        if (items[slot].isInUse)
            items[slot].state = 1;
    }
}

void ItemManager::OnDraw()
{
    if (!itemCount)
        return;

    Item *curItem;
    i32 itemAlpha;

#ifdef __3DS__
    // A bullet clear can create hundreds of identical pickups in one tick.
    // Flush at state changes so other items and offscreen arrows stay ordered.
    const AnmVm *first = nullptr;
    ZunVec3 positions[64];
    unsigned count = 0;
    const auto flush = [&] {
        if (count)
            g_AnmManager->DrawRepeatedSprite(first, positions, count);
        count = 0;
    };
    const bool buffered = !(g_Supervisor.cfg.opts & (1u << GCOS_DONT_USE_VERTEX_BUF));
    const auto &view = g_Supervisor.viewport;
#endif
    for (unsigned slot = activeItems.Next(0); slot < std::size(items); slot = activeItems.Next(slot + 1))
    {
        curItem = &items[slot];
        if (curItem->isInUse == 0)
        {
            continue;
        }
        curItem->sprite.pos.x = g_GameManager.arcadeRegionTopLeftPos.x + curItem->currentPosition.x;
        curItem->sprite.pos.y = g_GameManager.arcadeRegionTopLeftPos.y + curItem->currentPosition.y;
        curItem->sprite.pos.z = 0.01f;
        if (curItem->currentPosition.y < -8.0f)
        {
            curItem->sprite.pos.y = g_GameManager.arcadeRegionTopLeftPos.y + 8.0f;
            if (curItem->unk_142 != 0)
            {
                g_AnmManager->SetActiveSprite(&curItem->sprite, curItem->itemType + 519);
                curItem->unk_142 = 0;
            }
            itemAlpha = 255 - (i32)(((8.0f - curItem->currentPosition.y) * 255.0f) / 128.0f);
            if (itemAlpha < 0x40)
            {
                itemAlpha = 0x40;
            }
            curItem->sprite.color = COLOR_SET_ALPHA3(curItem->sprite.color, itemAlpha);
        }
        else
        {
            if (curItem->unk_142 == 0)
            {
                g_AnmManager->SetActiveSprite(&curItem->sprite, curItem->itemType + 512);
                curItem->unk_142 = 1;
                curItem->sprite.color = COLOR_WHITE;
            }
        }
#ifdef __3DS__
        const auto &vm = curItem->sprite;
        if (buffered && vm.flags.isVisible && vm.flags.flag1 && !vm.flags.anchor && vm.color == COLOR_WHITE &&
            vm.scaleX == 1 && vm.scaleY == 1 && vm.pos.x >= view.x && vm.pos.x <= view.x + view.width &&
            vm.pos.y >= view.y && vm.pos.y <= view.y + view.height)
        {
            if (count && (vm.sprite != first->sprite || vm.flags.blendMode != first->flags.blendMode ||
                          vm.flags.zWriteDisable != first->flags.zWriteDisable || vm.flags.colorOp != first->flags.colorOp))
                flush();
            if (!count)
                first = &vm;
            positions[count++] = vm.pos;
            if (count == std::size(positions))
                flush();
            continue;
        }
        flush();
#endif
        g_AnmManager->DrawNoRotation(&curItem->sprite);
    }
#ifdef __3DS__
    flush();
#endif
    return;
}
