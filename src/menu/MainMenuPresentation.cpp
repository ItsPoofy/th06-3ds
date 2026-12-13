#include "platform/3ds/menu/MenuSlots.hpp"
#include "menu/MainMenu.hpp"
#include "menu/MenuSupport.hpp"
#include "animation/AnmManager.hpp"
#include "graphics/AsciiManager.hpp"
#include "gameplay/GameManager.hpp"
#include "graphics/ScreenEffect.hpp"
#include "core/Supervisor.hpp"
#ifdef __3DS__
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/menu/SelectionFlow.hpp"
#include "platform/3ds/menu/SelectionLayout.hpp"
#include "platform/3ds/menu/TitleLogo.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#endif
#include <cstring>

void MainMenu::DrawMenuItem(AnmVm *vm, i32 itemNumber, i32 cursor, ZunColor currentItemColor, ZunColor otherItemColor,
                            i32 vm_amount)
{
    ZunVec3 otherItemPos;
    ZunVec3 currentItemPos;

    if (itemNumber == cursor)
    {
        if (!g_Supervisor.cfg.IsSoftwareTexturing())
        {
            vm->color = currentItemColor;
        }
        else
        {
            g_AnmManager->SetActiveSprite(vm, vm->baseSpriteIndex + vm_amount);
            vm->color = (currentItemColor & COLOR_BLACK) | COLOR_RGB_MASK; // just... why?
        }

        currentItemPos.x = -4.0f;
        currentItemPos.y = -4.0f;
        currentItemPos.z = 0.0f;
        vm->posOffset = currentItemPos;
    }
    else
    {
        if (!g_Supervisor.cfg.IsSoftwareTexturing())
        {
            vm->color = otherItemColor;
        }

        else
        {
            g_AnmManager->SetActiveSprite(vm, vm->baseSpriteIndex);
            vm->color = (otherItemColor & COLOR_BLACK) | COLOR_RGB_MASK; // again, why?
        }
        otherItemPos.x = 0.0f;
        otherItemPos.y = 0.0f;
        otherItemPos.z = 0.0f;
        vm->posOffset = otherItemPos;
    }
}

void MainMenu::ColorMenuItem(AnmVm *vm, i32 item, i32 subItem, i32 subItemSelected) const
{
    if (subItem != subItemSelected)
    {
        if (!g_Supervisor.cfg.IsSoftwareTexturing())
        {
            vm->color = COLOR_MENU_ITEM_DEFAULT;
        }
        else
        {
            g_AnmManager->SetActiveSprite(vm, vm->baseSpriteIndex);
        }
        vm->scaleX = 1.0;
        vm->scaleY = 1.0;
        vm->posOffset = ZunVec3(0.0, 0.0, 0.0);
    }
    else
    {
        if (!g_Supervisor.cfg.IsSoftwareTexturing())
        {
            vm->color = COLOR_MENU_ITEM_HIGHLIGHT;
        }
        else if (vm->baseSpriteIndex < ANM_OFFSET_TITLE04)
        {
            g_AnmManager->SetActiveSprite(vm, vm->baseSpriteIndex + (ANM_OFFSET_TITLE01S - ANM_OFFSET_TITLE01));
        }
        else
        {
            g_AnmManager->SetActiveSprite(vm, vm->baseSpriteIndex + (ANM_OFFSET_TITLE04S - ANM_OFFSET_TITLE04));
        }
        vm->posOffset = ZunVec3(-2.0, -2.0, 0.0);
    }

    if (item != this->cursor)
    {
        if ((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING & 1) == 0)
        {
            vm->color = COLOR_SET_ALPHA2(vm->color, 128);
        }
        else
        {
            vm->color = COLOR_SET_ALPHA2(vm->color, 128);
        }

        vm->posOffset += ZunVec3(0.0, 0.0, 0.0);
    }
    else
    {
        if ((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING & 1) == 0)
        {
            vm->color = COLOR_SET_ALPHA2(vm->color, 255);
        }
        else
        {
            vm->color = COLOR_SET_ALPHA2(vm->color, 255);
        }

        vm->posOffset += ZunVec3(-4.0, -4.0, 0.0);
    }
}

ZunResult MainMenu::ChoosePracticeLevel() const
{
    if (this->gameState == STATE_PRACTICE_LVL_SELECT)
    {
        ZunVec3 textPos(320.0, 200.0, 0.0);
        u32 color = (this->stateTimer < MenuDuration(30)) ? this->stateTimer * 0xFF / MenuDuration(30) : 0xff;
        i32 charShotType = (g_GameManager.character << 1) + g_GameManager.shotType;
        i32 selectedStage =
            (g_GameManager.clrd[charShotType].difficultyClearedWithoutRetries[g_GameManager.difficulty] > 6)
                ? 6
                : g_GameManager.clrd[charShotType].difficultyClearedWithoutRetries[g_GameManager.difficulty];

        if (g_GameManager.difficulty == EASY && selectedStage == 6)
        {
            selectedStage = 5;
        }

        i32 stageNum;
#ifdef __3DS__
#else
        for (stageNum = 0; stageNum < selectedStage; stageNum++)
        {
            if (stageNum == this->cursor)
            {
                g_AsciiManager.color = color << 0x18 | 0x00C0F0F0;
            }
            else
            {
                g_AsciiManager.color = (color >> 1) << 0x18 | 0x0080C0C0;
            }
            g_AsciiManager.AddFormatText(&textPos, "STAGE %d  %.9d", stageNum + 1,
                                         g_GameManager.pscr[charShotType][stageNum][g_GameManager.difficulty].score);
            textPos.y += 24;
        }
#endif
        g_AsciiManager.color = 0xFFFFFFFF;
    }
    return ZUN_SUCCESS;
}

ChainCallbackResult MainMenu::OnDraw(MainMenu *menu)
{
    ZunVec3 posBackup;
    ZunVec3 *pos;
    const ZunVec3 *offset;
    bool shouldDraw;
    AnmVm *curVm;
    i32 vmIdx;
    ZunRect window;
    i32 targetOpacity;
    AnmManager *mgr;

    curVm = menu->vm;
    window.left = 0.0;
    window.top = 0.0;
    window.right = GAME_WINDOW_WIDTH;
    window.bottom = GAME_WINDOW_HEIGHT;
    if (menu->gameState == STATE_STARTUP)
    {
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
#ifdef __3DS__
    CtrPresentation::CaptureMenu(*menu);
    if (CtrSelectionFlow::ReturningToTitle())
        CtrPresentation::SetContentOpacity(CtrSelectionFlow::TitleReturnOpacity());
#endif
    mgr = g_AnmManager;
    mgr->currentTextureHandle = 0;
#ifndef __3DS__
    g_AnmManager->CopySurfaceToBackBuffer(0, 0, 0, 0, 0);
#endif
    if (menu->framesActive != 0)
    {
        if (menu->numFramesSinceActive < (i32)menu->framesActive)
        {
            menu->numFramesSinceActive += 1;
        }
        targetOpacity = COLOR_ALPHA(menu->menuTextColor) - COLOR_ALPHA(menu->minimumOpacity);
        ScreenEffect::DrawSquare(
            &window,
            COLOR_SET_ALPHA(menu->menuTextColor, targetOpacity * menu->numFramesSinceActive / menu->framesActive +
                                                     COLOR_ALPHA(menu->minimumOpacity)),
            true);
    }
    else if (menu->numFramesSinceActive != 0)
    {
        menu->numFramesSinceActive -= 1;
        targetOpacity = COLOR_ALPHA(menu->menuTextColor) - COLOR_ALPHA(menu->minimumOpacity);
        ScreenEffect::DrawSquare(
            &window,
            COLOR_SET_ALPHA(menu->menuTextColor, targetOpacity * menu->numFramesSinceActive / menu->framesInactive +
                                                     COLOR_ALPHA(menu->minimumOpacity)),
            true);
    }
    for (vmIdx = 0; vmIdx < 98; vmIdx++, curVm++)
    {
#ifdef __3DS__
        if (CtrPresentation::ReplacesMenu(*menu, vmIdx))
            continue;
#endif
        if (curVm->sprite == NULL)
        {
            shouldDraw = false;
        }
        else if (curVm->sprite->sourceFileIndex < 0)
        {
            shouldDraw = false;
        }
        else
        {
            shouldDraw = g_AnmManager->textures[curVm->sprite->sourceFileIndex].handle != 0;
        }
        if (shouldDraw)
        {
            std::memcpy(&posBackup, &curVm->pos, sizeof(ZunVec3));
            offset = &curVm->posOffset;
            pos = &curVm->pos;
            pos->x += offset->x;
            pos->y += offset->y;
            pos->z += offset->z;
#ifdef __3DS__
            const auto originalColor = curVm->color;
            if (vmIdx >= CtrMenuSlots::SharedBegin && vmIdx < CtrMenuSlots::SharedEnd)
                curVm->color =
                    (curVm->color & 0xffffff) | (((curVm->color >> 24) * CtrPresentation::LogoOpacity() / 255) << 24);
            CtrTitleLogo::SubtitleOffset(vmIdx, *curVm);
#endif
            g_AnmManager->Draw(curVm);
#ifdef __3DS__
            curVm->color = originalColor;
#endif
            std::memcpy(&curVm->pos, &posBackup, sizeof(ZunVec3));
        }
    }
#ifdef __3DS__
    if (CtrPresentation::IsSelection(*menu))
    {
        CtrSelection::DrawTopScene(*menu);
        mgr->FlushVertexBuffer();
        auto *renderer = static_cast<CtrRenderer *>(g_GfxBackend);
        renderer->BeginMenuLayer();
        CtrSelection::Draw(*menu);
        mgr->FlushVertexBuffer();
        renderer->EndMenuLayer();
    }
#endif
    switch (menu->gameState)
    {
    case STATE_KEYCONFIG:
#ifdef __3DS__
        // Bindings are rendered on the lower display by CtrPresentation.
#endif
        break;
    case STATE_REPLAY_ANIM:
    case STATE_REPLAY_UNLOAD:
    case STATE_REPLAY_SELECT:
        menu->DrawReplayMenu();
    default:
        menu->ChoosePracticeLevel();
    }
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}
