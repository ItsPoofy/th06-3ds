#include "platform/3ds/menu/MenuSlots.hpp"
#include "menu/MainMenu.hpp"
#include "menu/MenuSupport.hpp"
#include "gameplay/GameManager.hpp"
#include "audio/SoundPlayer.hpp"
#include "core/Supervisor.hpp"
#include "core/utils.hpp"
#ifdef __3DS__
#include "platform/3ds/menu/PracticeMenu.hpp"
#include "platform/3ds/menu/PracticeSelection.hpp"
#include "platform/3ds/menu/SelectionFlow.hpp"
#include "practice/Session.hpp"
#endif
#include <cstring>

ChainCallbackResult MainMenu::UpdateDifficultySelection()
{
    auto *menu = this;
    int i;
    AnmVm *vmList;
    ZunVec3 pos1, pos2, pos3;

#ifdef __3DS__
    if (g_GameManager.isInPracticeMode && WAS_PRESSED(TH_BUTTON_RETURNMENU))
    {
        menu->gameState = STATE_PRACTICE_TYPE;
        menu->stateTimer = 0;
        menu->cursor = Practice::Current().Custom() ? 1 : 0;
        CtrSelectionFlow::Reset();
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
#endif
    vmList = &menu->vm[CtrMenuSlots::DifficultyBase];
    if (g_GameManager.difficulty < 4
#ifdef __3DS__
        || (g_GameManager.isInPracticeMode && Practice::Current().Custom())
#endif
    )
    {
        MoveCursor(menu,
#ifdef __3DS__
                   g_GameManager.isInPracticeMode && Practice::Current().Custom() ? 5 :
#endif
                                                                                  4);
        for (i = 0; i < 4; i++, vmList++)
        {
            if (i != menu->cursor)
            {
                if (((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1) == 0)
                {
                    vmList->color = 0x60000000;
                }
                else
                {
                    vmList->color = 0x60ffffff;
                }
                pos1.x = 0.0;
                pos1.y = 0.0;
                pos1.z = 0.0;
                std::memcpy(&vmList->posOffset, &pos1, sizeof(ZunVec3));
                vmList->alphaInterpEndTime = 0;
            }
            else
            {
                if (((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1) == 0)
                {
                    vmList->color = COLOR_BLACK;
                }
                else
                {
                    vmList->color = COLOR_WHITE;
                }
                pos2.x = -6.0f;
                pos2.y = -6.0f;
                pos2.z = 0.0;
                std::memcpy(&vmList->posOffset, &pos2, sizeof(ZunVec3));
            }
        }
        vmList->flags.flag1 = 0;
    }
    else
    {
        for (i = 0; i < 4; i++, vmList++)
        {
            vmList->flags.flag1 = 0;
        }
        for (i = 4; i < 5; i++, vmList++)
        {
            if (((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1) == 0)
            {
                vmList->color = COLOR_BLACK;
            }
            else
            {
                vmList->color = COLOR_WHITE;
            }
            pos3.x = -6.0f;
            pos3.y = -6.0f;
            pos3.z = 0.0;
            std::memcpy(&vmList->posOffset, &pos3, sizeof(ZunVec3));
        }
    }
    if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
    {
#ifdef __3DS__
        if (g_GameManager.difficulty < EXTRA)
            g_Supervisor.cfg.defaultDifficulty = menu->cursor;
        menu->ReturnSelectionToTitle(g_GameManager.difficulty == EXTRA ? 1 : 0);
        g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
        return CHAIN_CALLBACK_RESULT_CONTINUE;
#endif
        menu->gameState = STATE_CHARACTER_LOAD;
        menu->stateTimer = 0;
        for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
        {
            menu->vm[i].pendingInterrupt = 4;
        }
#ifdef __3DS__
        if (!CtrSelectionFlow::ReturnDelivered())
#endif
            g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
        if (g_GameManager.difficulty < 4)
        {
            g_Supervisor.cfg.defaultDifficulty = menu->cursor;
            if (g_GameManager.isInPracticeMode == 0)
            {
                menu->cursor = 0;
            }
            else
            {
                menu->cursor = 2;
            }
        }
        else
        {
            menu->cursor = 1;
        }
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
    else if (WAS_PRESSED(TH_BUTTON_SELECTMENU))
    {
        menu->gameState = STATE_CHARACTER_SELECT;
        menu->stateTimer = 0;
        for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
        {
            menu->vm[i].pendingInterrupt = 7;
        }
        g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
        if (g_GameManager.difficulty < 4 || CustomPracticeSelection())
        {
            vmList = &menu->vm[CtrMenuSlots::DifficultyBase + menu->cursor];
            vmList->pendingInterrupt = 8;
            g_GameManager.difficulty = (Difficulty)menu->cursor;
            menu->cursor = g_GameManager.character;
        }
        else
        {
            vmList = &menu->vm[85];
            vmList->pendingInterrupt = 8;
            g_GameManager.difficulty = EXTRA;
            if (g_GameManager.HasReachedMaxClears(g_GameManager.character, 0) ||
                g_GameManager.HasReachedMaxClears(g_GameManager.character, 1))
            {
                menu->cursor = g_GameManager.character;
            }
            else
            {
                menu->cursor = 1 - g_GameManager.character;
            }
        }
        g_Supervisor.cfg.defaultDifficulty = g_GameManager.difficulty;
        vmList = &menu->vm[CtrMenuSlots::CharacterBase];
        for (i = 0; i < 2; i++, vmList += 2)
        {
            if (i != menu->cursor)
            {
                vmList[0].pendingInterrupt = 0;
                vmList[1].pendingInterrupt = 0;
            }
        }
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
bool MainMenu::MoveSelectedCharacter(int direction, int selectedInterrupt, int otherInterrupt)
{
    const int next = (cursor + direction + 2) % 2;
    if (g_GameManager.difficulty == EXTRA && !CustomPracticeSelection() &&
        !g_GameManager.HasReachedMaxClears(next, 0) && !g_GameManager.HasReachedMaxClears(next, 1))
        return false;
    cursor = next;
    g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
    for (int character = 0; character < 2; character++)
    {
        const int interrupt = character == cursor ? selectedInterrupt : otherInterrupt;
        vm[CtrMenuSlots::CharacterBase + character * 2].pendingInterrupt = interrupt;
        vm[CtrMenuSlots::CharacterBase + character * 2 + 1].pendingInterrupt = interrupt;
    }
    return true;
}
ChainCallbackResult MainMenu::UpdateCharacterSelection()
{
    auto *menu = this;
    int i;
    AnmVm *vmList;

    if (menu->stateTimer < MenuDuration(30))
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    const bool blockedLeft = WAS_PRESSED_PERIODIC(TH_BUTTON_LEFT) && !MoveSelectedCharacter(1, 9, 12);
    if (!blockedLeft && WAS_PRESSED_PERIODIC(TH_BUTTON_RIGHT))
        MoveSelectedCharacter(-1, 10, 11);

    if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
    {
        menu->gameState = STATE_DIFFICULTY_SELECT;
        menu->stateTimer = 0;
        if (g_GameManager.difficulty < 4)
        {
            for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
            {
                menu->vm[i].pendingInterrupt = 6;
            }
            menu->cursor = g_Supervisor.cfg.defaultDifficulty;
        }
        else
        {
            for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
            {
                menu->vm[i].pendingInterrupt = 18;
            }
            menu->cursor = CustomPracticeSelection() ? 4 : 0;
        }
#ifdef __3DS__
        if (!CtrSelectionFlow::ReturnDelivered())
#endif
            g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
    if (WAS_PRESSED(TH_BUTTON_SELECTMENU))
    {
#ifdef __3DS__
        // Finish the character spin before interrupt 13 opens the weapon cards.
        if (!CtrSelectionFlow::CharacterReady(*menu))
            return CHAIN_CALLBACK_RESULT_CONTINUE;
#endif
        menu->gameState = STATE_SHOT_SELECT;
        menu->stateTimer = 0;
        for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
        {
            menu->vm[i].pendingInterrupt = 13;
        }
        vmList = &menu->vm[g_GameManager.difficulty + CtrMenuSlots::DifficultyBase];
        vmList->pendingInterrupt = 0;
        vmList = &menu->vm[CtrMenuSlots::CharacterBase];
        for (i = 0; i < 2; i++, vmList += 2)
        {
            if (i != menu->cursor)
            {
                vmList[0].pendingInterrupt = 0;
                vmList[1].pendingInterrupt = 0;
            }
        }
        vmList = &menu->vm[CtrMenuSlots::WeaponBase];
        for (i = 0; i < 2; i++, vmList += 2)
        {
            if (i != menu->cursor)
            {
                vmList[0].pendingInterrupt = 0;
                vmList[1].pendingInterrupt = 0;
            }
        }
        g_GameManager.character = menu->cursor;
        if (g_GameManager.difficulty < 4 || CustomPracticeSelection())
        {
            menu->cursor = g_GameManager.shotType;
        }
        else
        {
            if (g_GameManager.HasReachedMaxClears(g_GameManager.character, g_GameManager.shotType) != 0)
            {
                menu->cursor = g_GameManager.shotType;
            }
            else
            {
                menu->cursor = 1 - g_GameManager.shotType;
            }
        }
        g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
    }
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
ChainCallbackResult MainMenu::UpdateShotSelection(bool selectionStart)
{
    auto *menu = this;
    int i, local_4c;
    AnmVm *vmList;
    ZunVec3 pos4, pos5;

    MoveCursor(menu, 2);
    if (g_GameManager.difficulty == EXTRA && !CustomPracticeSelection() &&
        g_GameManager.HasReachedMaxClears(g_GameManager.character, menu->cursor) == 0)
    {
        menu->cursor = 1 - menu->cursor;
    }
    vmList = &menu->vm[CtrMenuSlots::WeaponBase];
    for (i = 0; i < 2; i++, vmList += 2)
    {
        vmList[1].flags.colorOp = AnmVmColorOp_Add;
    }
    vmList = &menu->vm[CtrMenuSlots::WeaponBase + g_GameManager.character * 2];
    for (i = 0; i < 2; i++, vmList++)
    {
        vmList->flags.colorOp = AnmVmColorOp_Add;
        vmList->flags.isVisible = 1;
        if (i != menu->cursor)
        {
            if (((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1) == 0)
            {
                vmList->color = 0xa0000000;
            }
            else
            {
                vmList->color = 0xa0d0d0d0;
            }
            pos4.x = 0.0;
            pos4.y = 0.0;
            pos4.z = 0.0;
            memcpy(&vmList->posOffset, &pos4, sizeof(ZunVec3));
        }
        else
        {
            if (((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1) == 0)
            {
                vmList->color = 0xff202020;
            }
            else
            {
                vmList->color = 0xffffffff;
            }
            pos5.x = -6.f;
            pos5.y = -6.f;
            pos5.z = 0.0;
            memcpy(&vmList->posOffset, &pos5, sizeof(ZunVec3));
        }
    }
    if (MenuDuration(30) > menu->stateTimer)
    {
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
    if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
    {
        menu->gameState = STATE_CHARACTER_SELECT;
        menu->stateTimer = 0;
        for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
        {
            menu->vm[i].pendingInterrupt = 7;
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
        vmList = &menu->vm[CtrMenuSlots::DifficultyBase + g_GameManager.difficulty];
        vmList->pendingInterrupt = 0;
#ifdef __3DS__
        if (!CtrSelectionFlow::ReturnDelivered())
#endif
            g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
        g_GameManager.shotType = menu->cursor;
        menu->cursor = g_GameManager.character;
        vmList = &menu->vm[CtrMenuSlots::CharacterBase];
        for (i = 0; i < 2; i++, vmList += 2)
        {
            if (i != menu->cursor)
            {
                vmList[0].pendingInterrupt = 0;
                vmList[1].pendingInterrupt = 0;
            }
        }
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
    else if (WAS_PRESSED(TH_BUTTON_SELECTMENU)
#ifdef __3DS__
             || selectionStart
#endif
    )
    {
        g_GameManager.shotType = menu->cursor;
        if (g_GameManager.isInPracticeMode == 0)
        {
            if (g_GameManager.difficulty < 4)
            {
                g_GameManager.currentStage = 0;
            }
            else
            {
                g_GameManager.currentStage = 6;
            }
            return StartSelectedRun(selectionStart);
        }
#ifdef __3DS__
        g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
#endif
        menu->gameState = STATE_PRACTICE_LVL_SELECT;
        menu->stateTimer = 0;
        for (i = 0; i < ARRAY_SIZE_SIGNED(menu->vm); i++)
        {
            menu->vm[i].pendingInterrupt = 19;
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
#ifdef __3DS__
        if (Practice::Current().Custom())
        {
            CtrPracticeMenu::OpenSetup(*menu);
            return CHAIN_CALLBACK_RESULT_CONTINUE;
        }
#endif
        menu->cursor = g_GameManager.menuCursorBackup;
        local_4c = g_GameManager.clrd[g_GameManager.CharacterShotType()]
                               .difficultyClearedWithoutRetries[g_GameManager.difficulty] > 6
                       ? 6
                       : g_GameManager.clrd[g_GameManager.CharacterShotType()]
                             .difficultyClearedWithoutRetries[g_GameManager.difficulty];
        if (g_GameManager.difficulty == EASY && local_4c == 6)
        {
            local_4c = 5;
        }
#ifdef __3DS__
        local_4c = CtrPractice::UnlockedCount();
#endif
        if (menu->cursor >= local_4c)
        {
            menu->cursor = 0;
        }
    }
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
