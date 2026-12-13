#include "menu/MainMenu.hpp"
#include "gameplay/GameManager.hpp"
#include "audio/SoundPlayer.hpp"
#include "core/Supervisor.hpp"
#include "core/utils.hpp"
#include <cstring>
#include <SDL2/SDL_timer.h>

void MainMenu::SampleRefreshRate()
{
    auto *menu = this;
    u32 time;
    int deltaTime;
    float deltaTimeAsFrames, deltaTimeAsMs;
    if (menu->timeRelatedArrSize < ARRAY_SIZE_SIGNED(menu->timeRelatedArr))
    {
        if (menu->lastFrameTime == 0)
        {
            menu->lastFrameTime = SDL_GetTicks();
        }
        time = SDL_GetTicks();
        menu->frameCountForRefreshRateCalc = menu->frameCountForRefreshRateCalc + 1;
        deltaTime = time - menu->lastFrameTime;
        if (deltaTime >= 700)
        {
            menu->lastFrameTime = time;
            menu->frameCountForRefreshRateCalc = 0;
        }
        else
        {
            if (500 <= deltaTime)
            {
                deltaTimeAsMs = deltaTime / 1000.f;
                deltaTimeAsFrames = menu->frameCountForRefreshRateCalc * 1000.f / deltaTime;
                if (deltaTimeAsFrames >= 57.f)
                {
                    menu->timeRelatedArr[menu->timeRelatedArrSize] = deltaTimeAsFrames;
                    menu->timeRelatedArrSize = menu->timeRelatedArrSize + 1;
                }
                menu->lastFrameTime = time;
                menu->frameCountForRefreshRateCalc = 0;
            }
        }
    }
}
ChainCallbackResult MainMenu::StartSelectedRun(bool selectionStart)
{
    auto *menu = this;
    int i;
    float local_48, refreshRate;

    g_GameManager.livesRemaining = g_Supervisor.cfg.lifeCount;
    g_GameManager.bombsRemaining = g_Supervisor.cfg.bombCount;
    if ((g_GameManager.difficulty == EXTRA) || (g_GameManager.isInPracticeMode != 0))
    {
        g_GameManager.livesRemaining = 2;
        g_GameManager.bombsRemaining = 3;
    }
    g_Supervisor.curState = SUPERVISOR_STATE_GAMEMANAGER;
#ifdef __3DS__
    // The confirmation press already played its feedback sound.
    if (!selectionStart)
#endif
        g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
    g_GameManager.isInReplay = 0;
    local_48 = 0.0f;
    if (menu->timeRelatedArrSize >= 2)
    {
        for (i = 0; i < menu->timeRelatedArrSize; i++)
        {
            local_48 = local_48 + menu->timeRelatedArr[i];
        }
        local_48 = local_48 / i;
    }
    else
    {
        local_48 = 60.f;
    }

    if (local_48 >= 155.0f)
        refreshRate = 60.0f / 160.0f;
    else if (local_48 >= 135.0f)
        refreshRate = 60.0f / 150.0f;
    else if (local_48 >= 110.0f)
        refreshRate = 60.0f / 120.0f;
    else if (local_48 >= 95.0f)
        refreshRate = 60.0f / 100.0f;
    else if (local_48 >= 87.5f)
        refreshRate = 60.0f / 90.0f;
    else if (local_48 >= 82.5f)
        refreshRate = 60.0f / 85.0f;
    else if (local_48 >= 77.5f)
        refreshRate = 60.0f / 80.0f;
    else if (local_48 >= 73.5f)
        refreshRate = 60.0f / 75.0f;
    else if (local_48 >= 68.0f)
        refreshRate = 60.0f / 70.0f;
    else
        refreshRate = 1.0;
    utils::DebugPrint("Reflesh Rate = %f\n", 60.0f / refreshRate);
    g_Supervisor.framerateMultiplier = refreshRate;
    g_Supervisor.StopAudio();
    return CHAIN_CALLBACK_RESULT_CONTINUE_AND_REMOVE_JOB;
}

ChainCallbackResult MainMenu::StartDemo()
{

    g_GameManager.isInReplay = 1;
    g_GameManager.demoMode = 1;
    g_GameManager.demoFrames = 0;
    g_Supervisor.framerateMultiplier = 1.0;
    std::strcpy((char *)g_GameManager.replayFile, "data/demo/demo00.rpy");
    g_GameManager.currentStage = 3;
    g_GameManager.difficulty = LUNATIC;
    g_Supervisor.curState = SUPERVISOR_STATE_GAMEMANAGER;
    return CHAIN_CALLBACK_RESULT_CONTINUE_AND_REMOVE_JOB;
}
