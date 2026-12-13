#include "menu/MainMenu.hpp"
#include "menu/MenuSupport.hpp"
#include "animation/AnmManager.hpp"
#include "core/Controller.hpp"
#include "audio/SoundPlayer.hpp"
#include "core/Supervisor.hpp"
#include "core/utils.hpp"
#ifdef __3DS__
#include "platform/3ds/system/Controls.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include "platform/3ds/menu/OptionsMenu.hpp"
#endif
#include <SDL2/SDL_gamecontroller.h>

namespace
{
i16 g_LastJoystickInput;
}
void MainMenu::UpdateKeyConfiguration()
{
    auto *menu = this;
    int i;
    AnmVm *vmList;
    i16 mapping, sVar1;
    const u8 *controllerData;
    ControllerMapping mappingData;

#ifdef __3DS__
    CtrControls::UpdateConfig(*menu);
    for (i = 0; i < 11; i++)
        DrawMenuItem(&menu->vm[34 + i], i, menu->cursor, menu->color2, menu->color1, 0x73);
    for (i = 45; i < 72; i++)
    {
        menu->vm[i].flags.flag1 = 0;
        menu->vm[i].flags.isVisible = 0;
    }
    return;
#else
    MoveCursor(menu, 11);
    vmList = &menu->vm[34];
    for (i = 0; i < 11; i++, vmList++)
    {
        DrawMenuItem(vmList, i, menu->cursor, menu->color2, menu->color1, 0x73);
    }
    for (i = 0; i < 9; i++, vmList++)
    {
        if (menu->controlMapping[i] < 0)
        {
            vmList->flags.flag1 = 0;
            continue;
        }
        vmList->flags.flag1 = 1;
        DrawMenuItem(vmList, i, menu->cursor, menu->color2, menu->color1, 0x73);
    }
    for (i = 0; i < 18; i++, vmList++)
    {
        if (menu->controlMapping[i / 2] < 0)
        {
            vmList->flags.flag1 = 0;
            continue;
        }
        vmList->flags.flag1 = 1;
        mapping = menu->controlMapping[i / 2];
        if (i % 2 == 0)
        {
            g_AnmManager->SetActiveSprite(vmList, mapping / 10 + ANM_SPRITE_TITLE01_START);
        }
        else
        {
            g_AnmManager->SetActiveSprite(vmList, mapping % 10 + ANM_SPRITE_TITLE01_START);
        }
        vmList->baseSpriteIndex = vmList->activeSpriteIndex;
        DrawMenuItem(vmList, i / 2, menu->cursor, menu->color2, menu->color1, 0x7a);
    }
    if (32 <= menu->stateTimer)
    {
        controllerData = Controller::GetControllerState();
        for (sVar1 = 0; sVar1 < SDL_CONTROLLER_BUTTON_MAX; sVar1++)
        {
            if ((controllerData[sVar1] & 0x80) != 0)
                break;
        }
        if (sVar1 < SDL_CONTROLLER_BUTTON_MAX && g_LastJoystickInput != sVar1)
        {
            g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
            switch (menu->cursor)
            {
            case 0:
                SwapMapping(menu, sVar1, menu->controlMapping[0], 1);
                menu->controlMapping[0] = sVar1;
                break;
            case 1:
                SwapMapping(menu, sVar1, menu->controlMapping[1], 0);
                menu->controlMapping[1] = sVar1;
                break;
            case 2:
                SwapMapping(menu, sVar1, menu->controlMapping[2], 1);
                menu->controlMapping[2] = sVar1;
                break;
            case 3:
                SwapMapping(menu, sVar1, menu->controlMapping[3], 0);
                menu->controlMapping[3] = sVar1;
                break;
            case 4:
                SwapMapping(menu, sVar1, menu->controlMapping[4], 0);
                menu->controlMapping[4] = sVar1;
                break;
            case 5:
                SwapMapping(menu, sVar1, menu->controlMapping[5], 0);
                menu->controlMapping[5] = sVar1;
                break;
            case 6:
                SwapMapping(menu, sVar1, menu->controlMapping[6], 0);
                menu->controlMapping[6] = sVar1;
                break;
            case 7:
                SwapMapping(menu, sVar1, menu->controlMapping[7], 0);
                menu->controlMapping[7] = sVar1;
                break;
            case 8:
                SwapMapping(menu, sVar1, menu->controlMapping[8], 0);
                menu->controlMapping[8] = sVar1;
            }
        }
        g_LastJoystickInput = sVar1;
        if (WAS_PRESSED(TH_BUTTON_SELECTMENU))
        {
            switch (menu->cursor)
            {
            case 9:
                mappingData.shootButton = 0;
                mappingData.bombButton = 1;
                mappingData.focusButton = 0;
                mappingData.menuButton = 0xffff;
                mappingData.upButton = 0xffff;
                mappingData.downButton = 0xffff;
                mappingData.leftButton = 0xffff;
                mappingData.rightButton = 0xffff;
                mappingData.skipButton = 0xffff;
                memcpy(menu->controlMapping, &mappingData, sizeof(ControllerMapping));
                break;
            case 10:
                menu->gameState = STATE_OPTIONS;
                menu->stateTimer = 0;
                for (sVar1 = 0; sVar1 < ARRAY_SIZE_SIGNED(menu->vm); sVar1++)
                {
                    menu->vm[sVar1].pendingInterrupt = 3;
                }
                menu->cursor = 7;
                g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
                memcpy(&g_ControllerMapping, menu->controlMapping, sizeof(ControllerMapping));
                memcpy(&g_Supervisor.cfg.controllerMapping, menu->controlMapping, sizeof(ControllerMapping));
                break;
            }
        }
    }

#endif
}

void MainMenu::SwapMapping(MainMenu *menu, i16 btnPressed, i16 oldMapping, bool unk)
{
    if (unk == 0 && menu->controlMapping[0] == btnPressed)
    {
        menu->controlMapping[0] = oldMapping;
    }
    if (menu->controlMapping[1] == btnPressed)
    {
        menu->controlMapping[1] = oldMapping;
    }
    if (unk == 0 && menu->controlMapping[2] == btnPressed)
    {
        menu->controlMapping[2] = oldMapping;
    }
    if (menu->controlMapping[4] == btnPressed)
    {
        menu->controlMapping[4] = oldMapping;
    }
    if (menu->controlMapping[5] == btnPressed)
    {
        menu->controlMapping[5] = oldMapping;
    }
    if (menu->controlMapping[6] == btnPressed)
    {
        menu->controlMapping[6] = oldMapping;
    }
    if (menu->controlMapping[7] == btnPressed)
    {
        menu->controlMapping[7] = oldMapping;
    }
    if (menu->controlMapping[3] == btnPressed)
    {
        menu->controlMapping[3] = oldMapping;
    }
    if (menu->controlMapping[8] == btnPressed)
    {
        menu->controlMapping[8] = oldMapping;
    }
}

u32 MainMenu::OnUpdateOptionsMenu()
{
#ifdef __3DS__
    return CtrOptions::Update(*this);
#else

    AnmVm *optionsVm;
    i32 i;

    MoveCursor(this, 9);
    optionsVm = &this->vm[8];
    for (i = 0; i < 9; i++)
    {
        if (i >= 5 && i <= 7)
        {
            this->ColorMenuItem(&this->vm[i + 67], i, i, this->cursor);
        }
        else
        {
            this->ColorMenuItem(optionsVm, i, i, this->cursor);
            optionsVm++;
        }
    }

    for (i = 0; i < 5; i++, optionsVm++)
    {
        this->ColorMenuItem(optionsVm, CURSOR_OPTIONS_POS_LIFECOUNT, i, g_Supervisor.cfg.lifeCount);
    }

    for (i = 0; i < 4; i++, optionsVm++)
    {
        this->ColorMenuItem(optionsVm, CURSOR_OPTIONS_POS_BOMBCOUNT, i, g_Supervisor.cfg.bombCount);
    }
    for (i = 0; i < 2; i++, optionsVm++)
    {
        this->ColorMenuItem(optionsVm, CURSOR_OPTIONS_POS_COLORMODE, i, g_Supervisor.cfg.colorMode16bit);
    }
    for (i = 0; i < 2; i++, optionsVm++)
    {
        this->ColorMenuItem(optionsVm, CURSOR_OPTIONS_POS_PLAYSOUNDS, i, g_Supervisor.cfg.playSounds);
    }
    optionsVm = &this->vm[77];

    for (i = 0; i < 3; i++, optionsVm++)
    {
        this->ColorMenuItem(optionsVm, CURSOR_OPTIONS_POS_MUSICMODE, i, g_Supervisor.cfg.musicMode);
    }
    optionsVm = &this->vm[75];
    for (i = 0; i < 2; i++, optionsVm++)
    {
        this->ColorMenuItem(optionsVm, CURSOR_OPTIONS_POS_SCREENMODE, i, this->windowed);
    }
    if (this->stateTimer >= MenuDuration(32))
    {
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_LEFT))
        {
            switch (this->cursor)
            {
            case CURSOR_OPTIONS_POS_LIFECOUNT:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                if (g_Supervisor.cfg.lifeCount <= 0)
                {
                    g_Supervisor.cfg.lifeCount = 5;
                }
                g_Supervisor.cfg.lifeCount -= 1;
                break;

            case CURSOR_OPTIONS_POS_BOMBCOUNT:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                if (g_Supervisor.cfg.bombCount <= 0)
                {
                    g_Supervisor.cfg.bombCount = 4;
                }
                g_Supervisor.cfg.bombCount -= 1;
                break;

            case CURSOR_OPTIONS_POS_COLORMODE:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                if (g_Supervisor.cfg.colorMode16bit <= 0)
                {
                    g_Supervisor.cfg.colorMode16bit = 2;
                }
                g_Supervisor.cfg.colorMode16bit -= 1;
                break;

            case CURSOR_OPTIONS_POS_MUSICMODE:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                g_Supervisor.StopAudio();
                if (g_Supervisor.cfg.musicMode <= OFF)
                {
                    g_Supervisor.cfg.musicMode = WAV + 1;
                }
                g_Supervisor.cfg.musicMode -= 1;
                g_Supervisor.PlayAudio("bgm/th06_01.mid");
                break;

            case CURSOR_OPTIONS_POS_PLAYSOUNDS:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                if (g_Supervisor.cfg.playSounds <= 0)
                {
                    g_Supervisor.cfg.playSounds = 2;
                }
                g_Supervisor.cfg.playSounds -= 1;
                break;

            case CURSOR_OPTIONS_POS_SCREENMODE:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
#ifdef __3DS__
                CtrDisplay::Cycle(-1);
#else
                if (this->windowed <= 0)
                {
                    this->windowed = 2;
                }
                this->windowed -= 1;
#endif
                break;
            }
        }
        if (WAS_PRESSED(TH_BUTTON_MENU | TH_BUTTON_BOMB))
        {
            this->cursor = CURSOR_OPTIONS_POS_EXIT;
            g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
        }
        if (WAS_PRESSED_PERIODIC(TH_BUTTON_RIGHT))
        {
            switch (this->cursor)
            {
            case CURSOR_OPTIONS_POS_LIFECOUNT:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                g_Supervisor.cfg.lifeCount += 1;
                if (g_Supervisor.cfg.lifeCount >= 5)
                {
                    g_Supervisor.cfg.lifeCount = 0;
                }
                break;
            case CURSOR_OPTIONS_POS_BOMBCOUNT:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                g_Supervisor.cfg.bombCount += 1;
                if (g_Supervisor.cfg.bombCount >= 4)
                {
                    g_Supervisor.cfg.bombCount = 0;
                }
                break;
            case CURSOR_OPTIONS_POS_COLORMODE:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                g_Supervisor.cfg.colorMode16bit += 1;
                if (g_Supervisor.cfg.colorMode16bit >= 2)
                {
                    g_Supervisor.cfg.colorMode16bit = 0;
                }
                break;
            case CURSOR_OPTIONS_POS_MUSICMODE:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                g_Supervisor.StopAudio();
                g_Supervisor.cfg.musicMode += 1;
                if (g_Supervisor.cfg.musicMode >= WAV + 1)
                {
                    g_Supervisor.cfg.musicMode = OFF;
                }
                g_Supervisor.PlayAudio("bgm/th06_01.mid");
                break;
            case CURSOR_OPTIONS_POS_PLAYSOUNDS:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
                g_Supervisor.cfg.playSounds += 1;
                if (g_Supervisor.cfg.playSounds >= 2)
                {
                    g_Supervisor.cfg.playSounds = 0;
                }
                break;
            case CURSOR_OPTIONS_POS_SCREENMODE:

                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
#ifdef __3DS__
                CtrDisplay::Cycle(1);
#else
                this->windowed += 1;
                if (this->windowed >= 2)
                {
                    this->windowed = 0;
                }
#endif
                break;
            }
        }
        if (WAS_PRESSED(TH_BUTTON_SELECTMENU))
        {
            switch (this->cursor)
            {
            case CURSOR_OPTIONS_POS_KEYCONFIG:

                this->gameState = STATE_KEYCONFIG;
                this->stateTimer = 0;
                for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                {
                    this->vm[i].pendingInterrupt = 5;
                }
                this->cursor = 0;
                g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);

                memcpy(this->controlMapping, &g_ControllerMapping, sizeof(ControllerMapping));

                g_ControllerMapping.upButton = -1;
                g_ControllerMapping.downButton = -1;
                break;

            case CURSOR_OPTIONS_POS_SETDEFAULT:
#ifdef __3DS__
                CtrDisplay::Reset();
#endif

                g_Supervisor.StopAudio();
                g_Supervisor.cfg.lifeCount = 2;
                g_Supervisor.cfg.bombCount = 3;
                g_Supervisor.cfg.musicMode = WAV;
                g_Supervisor.cfg.playSounds = true;
                g_Supervisor.cfg.defaultDifficulty = NORMAL;
                g_Supervisor.cfg.windowed = false;
                g_Supervisor.cfg.frameskipConfig = 0;
                g_Supervisor.PlayAudio("bgm/th06_01.mid");
                break;

            case CURSOR_OPTIONS_POS_EXIT:

                this->gameState = STATE_MAIN_MENU;
                this->stateTimer = 0;
                for (i = 0; i < ARRAY_SIZE_SIGNED(this->vm); i++)
                {
                    this->vm[i].pendingInterrupt = 2;
                }
                this->cursor = 6;
                g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
                if (this->colorMode16bit != g_Supervisor.cfg.colorMode16bit ||
                    this->windowed != g_Supervisor.cfg.windowed ||
                    this->frameskipConfig != g_Supervisor.cfg.frameskipConfig)
                {
                    g_Supervisor.cfg.frameskipConfig = this->frameskipConfig;
                    g_Supervisor.cfg.windowed = this->windowed;
#ifndef __3DS__
                    g_Supervisor.curState = SUPERVISOR_STATE_EXITERROR;
                    return 1;
#endif
                }
                break;
            }
        }
    }
    return 0;
#endif
}
