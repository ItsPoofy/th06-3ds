#include "platform/3ds/menu/MenuSlots.hpp"
#include "menu/MainMenu.hpp"
#include "menu/MenuSupport.hpp"
#include "animation/AnmManager.hpp"
#include "gameplay/GameManager.hpp"
#include "audio/SoundPlayer.hpp"
#include "core/Supervisor.hpp"
#include "core/utils.hpp"
#ifdef __3DS__
#include "platform/3ds/system/GameLoop.hpp"
#include "platform/3ds/menu/MenuAnimation.hpp"
#include "platform/3ds/menu/MenuTiming.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/menu/SelectionFlow.hpp"
#include "platform/3ds/menu/TitleLogo.hpp"
#include "platform/3ds/system/Touch.hpp"
#include "practice/Session.hpp"
#endif

MainMenu::MainMenu() = default;
#ifdef __3DS__
void MainMenu::ReturnSelectionToTitle(i32 cursor)
{
    CtrSelectionFlow::BeginTitleReturn(*this, cursor);
    CtrGameLoop::ResetClock();
}
#endif

CursorMovement MainMenu::MoveCursor(MainMenu *menu, i32 menuLength)
{
    if (WAS_PRESSED_PERIODIC(TH_BUTTON_UP))
    {
        menu->cursor--;
        g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
        if (menu->cursor < 0)
        {
            menu->cursor = menuLength - 1;
        }
        if (menu->cursor >= menuLength)
        {
            menu->cursor = 0;
        }
        return CURSOR_MOVE_UP;
    }

    if (WAS_PRESSED_PERIODIC(TH_BUTTON_DOWN))
    {
        menu->cursor++;
        g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
        if (menu->cursor < 0)
        {
            menu->cursor = menuLength - 1;
        }
        if (menu->cursor >= menuLength)
        {
            menu->cursor = 0;
        }
        return CURSOR_MOVE_DOWN;
    }

    return CURSOR_DONT_MOVE;
}

ChainCallbackResult MainMenu::UpdateState(bool selectionStart)
{
    switch (gameState)
    {
    case STATE_STARTUP: {
        const auto result = UpdateStartup();
        if (result != CHAIN_CALLBACK_RESULT_CONTINUE || gameState != STATE_PRE_INPUT)
            return result;
        return UpdateTitleInput();
    }
    case STATE_PRE_INPUT:
    case STATE_MAIN_MENU:
        return UpdateTitleInput();
    case STATE_REPLAY_LOAD:
    case STATE_REPLAY_ANIM:
    case STATE_REPLAY_UNLOAD:
    case STATE_REPLAY_SELECT:
        return ReplayHandling() ? CHAIN_CALLBACK_RESULT_CONTINUE_AND_REMOVE_JOB : CHAIN_CALLBACK_RESULT_CONTINUE;
    case STATE_OPTIONS:
        return OnUpdateOptionsMenu() ? CHAIN_CALLBACK_RESULT_CONTINUE_AND_REMOVE_JOB : CHAIN_CALLBACK_RESULT_CONTINUE;
    case STATE_KEYCONFIG:
        UpdateKeyConfiguration();
        break;
    case STATE_DIFFICULTY_LOAD:
        return UpdateSelectionLoad();
    case STATE_CHARACTER_LOAD:
        if (stateTimer == MenuDuration(36))
        {
            gameState = STATE_STARTUP;
            stateTimer = 0;
        }
        break;
    case STATE_DIFFICULTY_SELECT:
        return UpdateDifficultySelection();
    case STATE_CHARACTER_SELECT:
        return UpdateCharacterSelection();
    case STATE_SHOT_SELECT:
        return UpdateShotSelection(selectionStart);
    case STATE_PRACTICE_LVL_SELECT:
        return UpdatePracticeSelection(selectionStart);
#ifdef __3DS__
    case STATE_PRACTICE_TYPE:
        return UpdatePracticeMode();
    case STATE_PRACTICE_SETUP:
        return UpdatePracticeSetup(selectionStart);
#endif
    case STATE_QUIT:
    case STATE_SCORE:
    case STATE_MUSIC_ROOM:
        if (stateTimer >= MenuDuration(60))
        {
            switch (gameState)
            {
            case STATE_QUIT:
                g_Supervisor.curState = SUPERVISOR_STATE_EXITSUCCESS;
                break;
            case STATE_SCORE:
                g_Supervisor.curState = SUPERVISOR_STATE_RESULTSCREEN;
                break;
            default:
                g_Supervisor.curState = SUPERVISOR_STATE_MUSICROOM;
                break;
            }
            return CHAIN_CALLBACK_RESULT_CONTINUE_AND_REMOVE_JOB;
        }
        break;
    }
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
ChainCallbackResult MainMenu::OnUpdate(MainMenu *menu)
{
    menu->SampleRefreshRate();
    bool selectionStart = false;
    bool selectionBlocked = false;
#ifdef __3DS__
    if (CtrSelectionFlow::UpdateTitleReturn(*menu))
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    int touchX = 0, touchY = 0;
    if (CtrTouch::Tap(touchX, touchY))
        CtrPresentation::TouchMenu(*menu, touchX, touchY);
    if (g_GameManager.isInPracticeMode)
    {
        Practice::Current().difficulty = g_GameManager.difficulty;
        Practice::Current().shot = g_GameManager.CharacterShotType();
    }
    selectionBlocked = CtrSelectionFlow::Update(*menu);
    selectionStart = CtrSelectionFlow::TakeStartRequest();
#endif
    if (!selectionBlocked)
    {
        const auto result = menu->UpdateState(selectionStart);
        if (result != CHAIN_CALLBACK_RESULT_CONTINUE)
            return result;
    }
    menu->AdvanceMenuAnimations();
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
void MainMenu::AdvanceMenuAnimations()
{
#ifdef __3DS__
    static CtrMenuTiming::Clock animationClocks[122];
#endif
    auto *menu = this;
    int i;
    const AnmVm *vm;
    bool hasLoadedSprite;
    menu->stateTimer = menu->stateTimer + 1;
    for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
    {
        vm = &menu->vm[i];
        if (vm->sprite == NULL)
        {
            hasLoadedSprite = false;
        }
        else if (vm->sprite->sourceFileIndex < 0)
        {
            hasLoadedSprite = false;
        }
        else
        {
            hasLoadedSprite = g_AnmManager->textures[vm->sprite->sourceFileIndex].handle != 0;
        }
        if (hasLoadedSprite)
        {
#ifdef __3DS__
            // Keep the logo animation running through Settings transitions.
            if (i >= CtrMenuSlots::SharedBegin && i < CtrMenuSlots::SharedEnd && menu->gameState != STATE_PRE_INPUT &&
                menu->gameState != STATE_MAIN_MENU)
                menu->vm[i].pendingInterrupt = 0;
#endif
#ifdef __3DS__
            if (i == CtrMenuSlots::SharedBegin)
                CtrTitleLogo::Tick(*menu);
            if (i >= CtrMenuSlots::SharedBegin && i < CtrMenuSlots::SharedEnd)
                g_AnmManager->ExecuteScript(&menu->vm[i]);
            else
                CtrMenuAnimation::Advance(menu->vm[i], animationClocks[i]);
#else
            g_AnmManager->ExecuteScript(&menu->vm[i]);
#endif
        }
    }
}

MainMenu g_MainMenu;
