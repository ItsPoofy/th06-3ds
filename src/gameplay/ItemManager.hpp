#pragma once
#include "core/ActiveRange.hpp"

#include "animation/AnmVm.hpp"
#include "core/ZunTimer.hpp"
#include "core/inttypes.hpp"

// #include <d3dx8math.h>

enum ItemType // This enum is 1 byte in size on Enemy
{
    ITEM_POWER_SMALL,
    ITEM_POINT,
    ITEM_POWER_BIG,
    ITEM_BOMB,
    ITEM_FULL_POWER,
    ITEM_LIFE,
    ITEM_POINT_BULLET,
    ITEM_NO_ITEM = 0xffffffff,
};

struct Item
{
    // Update and draw passes read these fields first, next to the sprite's hot fields.
    i8 itemType;
    i8 isInUse;
    i8 unk_142;
    i8 state;
    ZunVec3 currentPosition;
    ZunVec3 startPosition;
    ZunTimer timer;
    AnmVm sprite;
    ZunVec3 targetPosition;
};

struct ItemManager
{
    ItemManager();
    void SpawnItem(const ZunVec3 *position, ItemType type, i32 state);
    void OnUpdate();
    void OnDraw();
    void RemoveAllItems();
#ifdef __3DS__
    void PrepareSprites();
#endif

    static constexpr unsigned OriginalCapacity = 512;
    static constexpr unsigned DropCapacity = OriginalCapacity + 128;
    Item items[DropCapacity + 1];
    unsigned nextIndex;
    u32 itemCount = 0;
    SlotMask<DropCapacity + 1> activeItems;
};

extern ItemManager g_ItemManager;
