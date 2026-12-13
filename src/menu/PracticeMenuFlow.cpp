#include "platform/3ds/menu/MenuSlots.hpp"
#include "menu/MainMenu.hpp"
#include "menu/MenuSupport.hpp"
#include "gameplay/GameManager.hpp"
#include "audio/SoundPlayer.hpp"
#include "core/utils.hpp"
#ifdef __3DS__
#include "platform/3ds/menu/PracticeMenu.hpp"
#include "platform/3ds/menu/PracticeSelection.hpp"
#include "platform/3ds/menu/SelectionFlow.hpp"
#include "practice/Session.hpp"
#endif
#include <algorithm>

void MainMenu::ReturnToShotSelection()
{
    auto *menu = this;
    int i;
    AnmVm *vmList;
    menu->gameState = STATE_SHOT_SELECT;
    menu->stateTimer = 0;
    for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
    {
        menu->vm[i].pendingInterrupt = 13;
    }
    vmList = &menu->vm[CtrMenuSlots::DifficultyBase + g_GameManager.difficulty];
    vmList->pendingInterrupt = 0;
    vmList = &menu->vm[CtrMenuSlots::CharacterBase];
    for (i = 0; i < 2; i++, vmList += 2)
    {
        if (i != g_GameManager.character)
        {
            vmList[0].pendingInterrupt = 0;
            vmList[1].pendingInterrupt = 0;
        }
    }
    vmList = &menu->vm[CtrMenuSlots::WeaponBase];
    for (i = 0; i < 2; i++, vmList += 2)
    {
        if (i != g_GameManager.character)
        {
            vmList[0].pendingInterrupt = 0;
            vmList[1].pendingInterrupt = 0;
        }
    }
    menu->cursor = g_GameManager.shotType;
#ifdef __3DS__
    if (!CtrSelectionFlow::ReturnDelivered())
#endif
        g_SoundPlayer.PlaySoundByIdx(
#ifdef __3DS__
            SOUND_BACK
#else
        SOUND_SELECT
#endif
        );
}
ChainCallbackResult MainMenu::UpdatePracticeSelection(bool selectionStart)
{
    auto *menu = this;
    u32 chosenStage;
    int i;
    AnmVm *vmList;

    chosenStage = g_GameManager.clrd[g_GameManager.CharacterShotType()]
                              .difficultyClearedWithoutRetries[g_GameManager.difficulty] > 6
                      ? 6
                      : g_GameManager.clrd[g_GameManager.CharacterShotType()]
                            .difficultyClearedWithoutRetries[g_GameManager.difficulty];
    if (g_GameManager.difficulty == EASY && chosenStage == 6)
    {
        chosenStage = 5;
    }
#ifdef __3DS__
    chosenStage = CtrPractice::UnlockedCount();
#endif
    MoveCursor(menu, chosenStage);
    if (MenuDuration(30) > menu->stateTimer)
    {
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
    if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
    {
        ReturnToShotSelection();
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
    else if (WAS_PRESSED(TH_BUTTON_SELECTMENU)
#ifdef __3DS__
             || selectionStart
#endif
    )
    {
#ifdef __3DS__
        if (!CtrPractice::Available(menu->cursor))
            return CHAIN_CALLBACK_RESULT_CONTINUE;
#endif
        g_GameManager.currentStage = menu->cursor;
        g_GameManager.menuCursorBackup = menu->cursor;
        return StartSelectedRun(selectionStart);
    }
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}

#ifdef __3DS__
ChainCallbackResult MainMenu::UpdatePracticeMode()
{
    if (Practice::Current().mode == Practice::Mode::None && stateTimer <= 1)
        cursor = Practice::Current().previous == Practice::Mode::Custom ? 1 : 0;
    const int choice = CtrPracticeMenu::ChooseMode(*this);
    if (choice < 0)
        ReturnSelectionToTitle(2);
    if (choice > 0)
    {
        gameState = STATE_DIFFICULTY_SELECT;
        stateTimer = 0;
        cursor = std::clamp(int(g_GameManager.difficulty), 0, CustomPracticeSelection() ? 4 : 3);
    }
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
ChainCallbackResult MainMenu::UpdatePracticeSetup(bool selectionStart)
{
    if (selectionStart)
    {
        g_GameManager.currentStage = Practice::Current().stage - 1;
        g_GameManager.menuCursorBackup = g_GameManager.currentStage;
        return StartSelectedRun(selectionStart);
    }
    if (CtrPracticeMenu::Update(*this) < 0)
        ReturnToShotSelection();
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
#endif
