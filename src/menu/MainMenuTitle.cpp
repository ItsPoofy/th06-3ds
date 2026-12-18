#include "platform/3ds/menu/MenuSlots.hpp"
#include <touhou_ctr/Log.hpp>
#include "menu/MainMenu.hpp"
#include "menu/MenuSupport.hpp"
#include "core/GameErrorContext.hpp"
#include "gameplay/GameManager.hpp"
#include "audio/SoundPlayer.hpp"
#include "core/Supervisor.hpp"
#include "core/utils.hpp"
#include "core/i18n.hpp"
#ifdef __3DS__
#include "platform/3ds/system/GameLoop.hpp"
#include "platform/3ds/menu/OptionsMenu.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/menu/PracticeMenu.hpp"
#include "platform/3ds/system/Runtime.hpp"
#include "platform/3ds/menu/SelectionFlow.hpp"
#include "platform/3ds/menu/SelectionLayout.hpp"
#include "platform/3ds/menu/TitleLogo.hpp"
#include "practice/Session.hpp"
#include "practice/RunTransition.hpp"
#endif
#include <SDL2/SDL_timer.h>

ChainCallbackResult MainMenu::UpdateStartup()
{
    auto *menu = this;
    int i;

#ifdef __3DS__
    if (Practice::Current().reopen)
    {
        auto &session = Practice::Current();
        session.reopen = false;
        menu->returnToMenuList = false;
        g_GameManager.isInPracticeMode = 1;
        if (LoadDiffCharSelect(menu) != ZUN_SUCCESS)
        {
            g_GameErrorContext.Log(TH_ERR_MAINMENU_LOAD_SELECT_SCREEN_FAILED);
            g_Supervisor.curState = SUPERVISOR_STATE_EXITSUCCESS;
            return CHAIN_CALLBACK_RESULT_CONTINUE_AND_REMOVE_JOB;
        }
        // Match the VM interrupts after shot selection.
        for (auto &vm : menu->vm)
        {
            vm.pendingInterrupt = 19;
        }
        menu->vm[CtrMenuSlots::DifficultyBase + g_GameManager.difficulty].pendingInterrupt = 0;
        for (i = 0; i < 2; i++)
        {
            if (i != g_GameManager.character)
            {
                menu->vm[CtrMenuSlots::CharacterBase + i * 2].pendingInterrupt =
                    menu->vm[CtrMenuSlots::CharacterBase + 1 + i * 2].pendingInterrupt = 0;
                menu->vm[CtrMenuSlots::WeaponBase + i * 2].pendingInterrupt =
                    menu->vm[CtrMenuSlots::WeaponBase + 1 + i * 2].pendingInterrupt = 0;
            }
        }
        menu->minimumOpacity = 0;
        menu->numFramesSinceActive = 0;
        menu->framesActive = 0;
        menu->stateTimer = 0;
        if (session.Custom())
        {
            CtrPracticeMenu::OpenSetup(*menu, true);
        }
        else
        {
            menu->gameState = STATE_PRACTICE_LVL_SELECT;
            menu->cursor = g_GameManager.menuCursorBackup;
        }
        if (Practice::RunTransition::ExitPresented())
            Practice::RunTransition::BeginEntry();
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
    if (menu->returnToMenuList)
    {
        menu->returnToMenuList = false;
        if (menu->BeginStartup() != ZUN_SUCCESS)
        {
            return CHAIN_CALLBACK_RESULT_CONTINUE_AND_REMOVE_JOB;
        }
        menu->gameState = STATE_MAIN_MENU;
        menu->stateTimer = 0;
        for (auto &vm : menu->vm)
        {
            vm.pendingInterrupt = 2;
        }
        menu->minimumOpacity = 0;
        menu->menuTextColor = COLOR_MENU_ACTIVE_BACKGROUND;
        menu->numFramesSinceActive = 0;
        menu->framesActive = MenuDuration(60);
        CtrTitleLogo::Return(*menu);
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
#endif
    const auto startedUp = menu->BeginStartup();
    if (startedUp == ZUN_ERROR)
    {
        return CHAIN_CALLBACK_RESULT_CONTINUE_AND_REMOVE_JOB;
    }

    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
ChainCallbackResult MainMenu::UpdateTitleInput()
{
    auto *menu = this;
    if (gameState == STATE_PRE_INPUT)
    {

        menu->idleFrames = menu->idleFrames + 1;
        if ((g_CurFrameInput & 0xffff) != 0)
        {
            menu->idleFrames = 0;
        }
        if (720 <= menu->idleFrames)
        {
            return StartDemo();
        }
        if (menu->WeirdSecondInputCheck())
            return CHAIN_CALLBACK_RESULT_CONTINUE;
        menu->idleFrames = 0;
    }

    menu->DrawStartMenu();
    if ((g_CurFrameInput & 0xffff) != 0)
    {
        menu->idleFrames = 0;
    }
    menu->idleFrames = menu->idleFrames + 1;
    if (720 <= menu->idleFrames)
    {
        return StartDemo();
    }
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
ZunResult MainMenu::BeginStartup()
{
#ifdef __3DS__
    CtrSelectionFlow::Reset();
    CtrSelection::Reset();
    CtrTitleLogo::Reset();
#endif
    ZunVec3 vector3Ptr;
    int i;

    TouhouCtr::Log::Startup("Loading title animation");
    if (LoadTitleAnm(this) != ZUN_SUCCESS)
    {
        TouhouCtr::Log::Error("Title animation load failed");
        g_Supervisor.curState = SUPERVISOR_STATE_EXITSUCCESS;
        return ZUN_ERROR;
    }
    if (g_Supervisor.startupTimeBeforeMenuMusic > 0)
    {
        constexpr u32 titleMusicDelayMs = 3000;
        const u32 elapsed = SDL_GetTicks() - g_Supervisor.startupTimeBeforeMenuMusic;
        if (elapsed < titleMusicDelayMs)
            SDL_Delay(titleMusicDelayMs - elapsed);
        g_Supervisor.startupTimeBeforeMenuMusic = 0;
        TouhouCtr::Log::Startup("Starting title music");
        g_Supervisor.PlayAudio("bgm/th06_01.mid");
    }
    for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
    {
        this->vm[i].pendingInterrupt = 1;
        this->vm[i].flags.colorOp = AnmVmColorOp_Add;
        if ((g_Supervisor.cfg.opts & (1 << GCOS_USE_D3D_HW_TEXTURE_BLENDING)) == 0)
        {
            this->vm[i].color = COLOR_BLACK;
        }
        else
        {
            this->vm[i].color = COLOR_WHITE;
        }
        vector3Ptr.x = 0.0;
        vector3Ptr.y = 0.0;
        vector3Ptr.z = 0.0;
        this->vm[i].posOffset = vector3Ptr;
    }
    this->gameState = STATE_PRE_INPUT;
#ifdef __3DS__
    TouhouCtr::Log::Startup("Title assets ready, waiting for first draw");
    if (Practice::RunTransition::ExitPresented())
        Practice::RunTransition::BeginEntry();
    CtrGameLoop::ResetClock();
#endif
    return ZUN_SUCCESS;
}

bool MainMenu::WeirdSecondInputCheck()
{
    i32 vm;
    ZunVec3 d3dVec;

    if (this->stateTimer < MenuDuration(0x1e))
    {
        return true;
    }

#ifdef __3DS__
    if (!WAS_PRESSED(TH_BUTTON_ANY))
#else
    if (!WAS_PRESSED_PERIODIC(TH_BUTTON_SELECTMENU | TH_BUTTON_BOMB | TH_BUTTON_MENU | TH_BUTTON_Q | TH_BUTTON_S))
#endif
    {
        return true;
    }

#ifdef __3DS__
    TouhouCtr::Log::Startup("Title input accepted, cursor %d", int(cursor));
    g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
#endif
    this->stateTimer = 0;
    this->gameState = STATE_MAIN_MENU;
    for (vm = 0; vm < 122; vm++)
    {
        this->vm[vm].pendingInterrupt = 2;
    }
    if (!((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1))
    {
        this->vm[this->cursor].color = COLOR_RED;
    }
    else
    {
        this->vm[this->cursor].color = COLOR_PINK;
    }
    d3dVec.x = -6.0;
    d3dVec.y = -6.0;
    d3dVec.z = 0.0;
    this->vm[this->cursor].posOffset = d3dVec;

    this->minimumOpacity = 0;
    this->menuTextColor = COLOR_MENU_ACTIVE_BACKGROUND;
    this->numFramesSinceActive = 0;
    this->framesActive = MenuDuration(60);
    return false;
}

ZunResult MainMenu::DrawStartMenu(void)
{
    i32 i;
#ifdef __3DS__
    constexpr int startMenuLength = 7;
    if (this->cursor >= startMenuLength)
        this->cursor = startMenuLength - 1;
#else
    constexpr int startMenuLength = 8;
#endif
    i = MoveCursor(this, startMenuLength);
    if ((this->cursor == 1) && !g_GameManager.HasReachedMaxClears(0, 0) && !g_GameManager.HasReachedMaxClears(0, 1) &&
        !g_GameManager.HasReachedMaxClears(1, 0) && !g_GameManager.HasReachedMaxClears(1, 1))
    {
        this->cursor += i;
    }
    AnmVm *drawVm = this->vm;
    for (i = 0; i < startMenuLength; i++, drawVm++ /* zun why */)
    {
        DrawMenuItem(drawVm, i, this->cursor, COLOR_RED, COLOR_START_MENU_ITEM_INACTIVE, 122);
    }
    if (this->stateTimer >= MenuDuration(0x14))
    {
        if (WAS_PRESSED(TH_BUTTON_SELECTMENU))
        {
            switch (this->cursor)
            {
            case 0:
                for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                {
                    this->vm[i].pendingInterrupt = 4;
                }
                this->gameState = STATE_DIFFICULTY_LOAD;
                g_GameManager.isInPracticeMode = 0;
                if (EXTRA <= g_GameManager.difficulty)
                {
                    g_GameManager.difficulty = NORMAL;
                }
                if (EXTRA <= g_Supervisor.cfg.defaultDifficulty)
                {
                    g_Supervisor.cfg.defaultDifficulty = NORMAL;
                }
                this->stateTimer = 0;
                this->minimumOpacity = 0x40000000;
                this->menuTextColor = COLOR_BLACK;
                this->numFramesSinceActive = 0;
                this->framesActive = MenuDuration(60);
                g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
                break;
            case 1:
                if (!(!g_GameManager.HasReachedMaxClears(0, 0) && !g_GameManager.HasReachedMaxClears(0, 1) &&
                      !g_GameManager.HasReachedMaxClears(1, 0) && !g_GameManager.HasReachedMaxClears(1, 1)))
                {
                    for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                    {
                        this->vm[i].pendingInterrupt = 4;
                    }
                    this->gameState = STATE_DIFFICULTY_LOAD;
                    g_GameManager.isInPracticeMode = 0;
                    g_GameManager.difficulty = EXTRA;
                    this->stateTimer = 0;
                    this->minimumOpacity = 0x40000000;
                    this->menuTextColor = COLOR_BLACK;
                    this->numFramesSinceActive = 0;
                    this->framesActive = MenuDuration(60);
                    g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
                }
                else
                {
                    g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
                }
                break;
            case 2:
#ifdef __3DS__
                CtrPracticeMenu::Begin();
#endif
                g_GameManager.isInPracticeMode = 1;
                for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                {
                    this->vm[i].pendingInterrupt = 4;
                }
                this->gameState = STATE_DIFFICULTY_LOAD;
                if (EXTRA <= g_GameManager.difficulty)
                {
                    g_GameManager.difficulty = NORMAL;
                }
                if (EXTRA <= g_Supervisor.cfg.defaultDifficulty)
                {
                    g_Supervisor.cfg.defaultDifficulty = NORMAL;
                }
                this->stateTimer = 0;
                this->minimumOpacity = 0x40000000;
                this->menuTextColor = COLOR_BLACK;
                this->numFramesSinceActive = 0;
                this->framesActive = MenuDuration(60);
                g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
                break;
            case 3:
                for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                {
                    this->vm[i].pendingInterrupt = 4;
                }
                this->gameState = STATE_REPLAY_LOAD;
                g_GameManager.isInPracticeMode = 0;
                this->stateTimer = 0;
#ifdef __3DS__
                this->minimumOpacity = this->menuTextColor = COLOR_MENU_ACTIVE_BACKGROUND;
#else
                this->minimumOpacity = 0x40000000;
                this->menuTextColor = COLOR_BLACK;
#endif
                this->numFramesSinceActive = 0;
                this->framesActive = MenuDuration(60);
                g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
                break;
            case 4:
                for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                {
                    this->vm[i].pendingInterrupt = 4;
                }
                this->gameState = STATE_SCORE;
                this->stateTimer = 0;
                this->minimumOpacity = 0x40000000;
                this->menuTextColor = COLOR_BLACK;
                this->numFramesSinceActive = 0;
                this->framesActive = MenuDuration(60);
                g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
                break;
            case 5:
                this->gameState = STATE_MUSIC_ROOM;
                this->stateTimer = 0;
                for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                {
                    this->vm[i].pendingInterrupt = 4;
                }
                g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
                break;
            case 6:
                this->gameState = STATE_OPTIONS;
#ifdef __3DS__
                CtrOptions::Open();
#endif
                this->stateTimer = 0;
                for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                {
                    this->vm[i].pendingInterrupt = 3;
                }
                this->cursor = 0;
                this->colorMode16bit = g_Supervisor.cfg.colorMode16bit;
                this->windowed = g_Supervisor.cfg.windowed;
                this->frameskipConfig = g_Supervisor.cfg.frameskipConfig;
                g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
                break;
#ifndef __3DS__
            case 7:
                this->gameState = STATE_QUIT;
                this->stateTimer = 0;
                for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                {
                    this->vm[i].pendingInterrupt = 4;
                }
                g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
                break;
#endif
            }
#ifdef __3DS__
            if (gameState == STATE_DIFFICULTY_LOAD)
            {
                CtrPresentation::PrepareReturn("data/title/select00.jpg");
                framesActive = 0;
            }
#endif
        }
#ifndef __3DS__
        if (WAS_PRESSED(TH_BUTTON_Q))
        {
            this->gameState = STATE_QUIT;
            this->stateTimer = 0;
            for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
            {
                this->vm[i].pendingInterrupt = 4;
            }
            g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
        }
#endif
        if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
        {
#ifdef __3DS__
            this->cursor = 6;
#else
            this->cursor = 7;
#endif
            g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
        }
    }
    return ZUN_SUCCESS;
}
