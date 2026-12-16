#pragma once

#include "core/ActiveRange.hpp"
#include "core/Chain.hpp"
#include "gameplay/EclManager.hpp"
#include "gameplay/Enemy.hpp"
#include "core/ZunResult.hpp"
#include "core/inttypes.hpp"
// #include <Windows.h>

struct RunningSpellcardInfo
{
    bool isCapturing;
    u32 isActive;
    i32 captureScore;
    u32 idx;
    bool usedBomb;
};

struct EnemyManager
{
    void Initialize();
    EnemyManager();
    static ZunResult RegisterChain(const char *stgEnm1, const char *stgEnm2);
    static void CutChain();
    static ChainCallbackResult OnUpdate(EnemyManager *enemyManager);
    static ChainCallbackResult OnDraw(EnemyManager *enemyManager);
    static ZunResult AddedCallback(EnemyManager *enemyManager);
    static ZunResult DeletedCallback(EnemyManager *enemyManager);

    void RunEclTimeline();
    Enemy *SpawnEnemy(i32 eclSubId, const ZunVec3 *pos, i16 life, i16 itemDrop, i32 score);

    const char *stgEnmAnmFilename;
    const char *stgEnm2AnmFilename;
    Enemy enemyTemplate;
    Enemy enemies[257];
    // Every active enemy lies inside this slot range.
    ActiveRange liveSlots;
    Enemy *bosses[8];
    u16 randomItemSpawnIndex;
    u16 randomItemTableIndex;
    i32 enemyCount;
    i8 unk_ee5c0[4];
    RunningSpellcardInfo spellcardInfo;
    i32 unk_ee5d8;
    const EclTimelineInstr *timelineInstr;
    ZunTimer timelineTime;
};

extern EnemyManager g_EnemyManager;
