#include "platform/3ds/menu/MenuSlots.hpp"
#include "menu/MainMenu.hpp"
#include "menu/MenuSupport.hpp"
#include "animation/AnmManager.hpp"
#include "graphics/AsciiManager.hpp"
#include "core/FileSystem.hpp"
#include "core/GameErrorContext.hpp"
#include "gameplay/GameManager.hpp"
#include "replay/ReplayManager.hpp"
#include "audio/SoundPlayer.hpp"
#include "gameplay/Stage.hpp"
#include "core/Supervisor.hpp"
#include "core/utils.hpp"
#ifdef __3DS__
#include "platform/3ds/system/GameLoop.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/menu/ReplayFlow.hpp"
#include "platform/3ds/menu/ReplayPanel.hpp"
#endif
#include <cstring>
#include <cstdlib>
#include <cstdio>

static const char *const g_ShortCharacterList[4] = {"ReimuA ", "ReimuB ", "MarisaA", "MarisaB"};
static const char *const g_DifficultyList[5] = {"Easy   ", "Normal ", "Hard   ", "Lunatic", "Extra  "};
static const char *const g_StageList[7] = {"Stage1", "Stage2", "Stage3", "Stage4", "Stage5", "Stage6", "Extra "};

void MainMenu::ReadReplayList()
{
    replayFilesNum = 0;
    for (int slot = 1; slot <= 15; slot++)
    {
        char path[32];
        std::snprintf(path, sizeof(path), "./replay/th6_%02d.rpy", slot);
        const auto file = FileSystem::ReadFile(path, true);
        auto *header = reinterpret_cast<ReplayHeader *>(file.data);
        if (!header)
            continue;
        if (ReplayManager::ValidateReplayData(header, file.size) != ZUN_SUCCESS)
        {
            std::free(header);
            continue;
        }
        replayFileData[replayFilesNum].header = header;
        std::strcpy(replayFilePaths[replayFilesNum], path);
        std::snprintf(replayFileName[replayFilesNum], sizeof(replayFileName[replayFilesNum]), "No.%02d", slot);
        replayFilesNum++;
    }
}
bool MainMenu::OpenSelectedReplay()
{
    const auto file = FileSystem::ReadFile(replayFilePaths[chosenReplay], true);
    auto *header = reinterpret_cast<ReplayHeader *>(file.data);
    if (!header)
        return false;
    if (ReplayManager::ValidateReplayData(header, file.size) != ZUN_SUCCESS)
    {
        std::free(header);
        return false;
    }
    auto *replay = static_cast<ReplayData *>(std::calloc(1, sizeof(ReplayData)));
    if (!replay)
    {
        std::free(header);
        return false;
    }
    replay->header = header;
    int firstStage = -1;
    for (unsigned stage = 0; stage < std::size(replay->stageReplayData); stage++)
    {
        const auto offset = header->stageReplayDataOffsets[stage];
        if (!offset)
            continue;
        replay->stageReplayData[stage] = reinterpret_cast<StageReplayData *>(file.data + offset);
        if (firstStage < 0)
            firstStage = stage;
    }
    if (firstStage < 0)
    {
        std::free(header);
        std::free(replay);
        return false;
    }
    currentReplay = replay;
    cursor = firstStage;
    return true;
}

i32 MainMenu::ReplayHandling()
{
    AnmVm *anmVm;
    i32 cur;

    switch (this->gameState)
    {
    case STATE_REPLAY_LOAD:
        if (this->stateTimer == MenuDuration(60))
        {
            if (LoadReplayMenu(this))
            {
                g_GameErrorContext.Log("japanese");
                g_Supervisor.curState = SUPERVISOR_STATE_EXITSUCCESS;
                return ZUN_SUCCESS;
            }
            else
            {
                ReadReplayList();
                this->minimumOpacity = 0;
                this->framesInactive = this->framesActive;
                this->framesActive = 0;
                this->gameState = STATE_REPLAY_ANIM;
                anmVm = this->vm;
                for (cur = 0; cur < ARRAY_SIZE_SIGNED(this->vm); cur++, anmVm++)
                {
                    anmVm->pendingInterrupt = 15;
                }
                this->cursor = 0;
#ifdef __3DS__
                CtrReplayFlow::RestoreSelection(*this);
#endif
            }
            break;
        }
        break;
    case STATE_REPLAY_UNLOAD:
        if (this->stateTimer == MenuDuration(0x24))
        {
            this->gameState = STATE_STARTUP;
            this->stateTimer = 0;
        }
        break;
    case STATE_REPLAY_ANIM:
        if (this->stateTimer < MenuDuration(0x28))
        {
            break;
        }
        if (this->replayFilesNum != 0)
        {
            MoveCursor(this, this->replayFilesNum);
            this->chosenReplay = this->cursor;
            if (WAS_PRESSED(TH_BUTTON_SELECTMENU))
            {
                this->gameState = STATE_REPLAY_SELECT;
                anmVm = &(this->vm[CtrMenuSlots::ReplayHeader]);
                for (cur = 0; cur < 0x19; cur += 1, anmVm++)
                {
                    anmVm->pendingInterrupt = 0x11;
                }
                anmVm = &this->vm[CtrMenuSlots::ReplayRowBase + this->chosenReplay];
                anmVm->pendingInterrupt = 0x10;
                this->stateTimer = 0;
                this->cursor = 0;
                g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
                if (!OpenSelectedReplay())
                {
                    this->gameState = STATE_REPLAY_ANIM;
                    this->cursor = this->chosenReplay;
                    return ZUN_SUCCESS;
                }
            }
        }
        if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
        {
            this->gameState = STATE_REPLAY_UNLOAD;
            this->stateTimer = 0;
#ifdef __3DS__
            CtrPresentation::PrepareReturn("data/title/title00.jpg");
#endif
            for (cur = 0; cur < ARRAY_SIZE_SIGNED(this->vm); cur++)
            {
                this->vm[cur].pendingInterrupt = 4;
            }
            g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
            this->cursor = 0;
            break;
        }
        break;
    case STATE_REPLAY_SELECT:
#ifndef __3DS__
        if (this->stateTimer < MenuDuration(0x28))
        {
            break;
        }
#endif
#ifdef __3DS__
        const auto replayAction = CtrReplayFlow::Update(*this);
        if (replayAction == CtrReplayFlow::Action::Block)
            break;
        if (replayAction == CtrReplayFlow::Action::Navigate)
            CtrReplayFlow::MoveStage(*this);
#else
        cur = MoveCursor(this, 7);
        if (cur < 0)
        {
            while (this->replayFileData[this->chosenReplay].header->stageReplayDataOffsets[this->cursor] == 0)
            {
                this->cursor--;
                if (this->cursor < 0)
                {
                    this->cursor = 6;
                }
            }
        }
        else if (cur > 0)
        {
            while (this->replayFileData[this->chosenReplay].header->stageReplayDataOffsets[this->cursor] == 0)
            {
                this->cursor++;
                if (this->cursor >= 7)
                {
                    this->cursor = 0;
                }
            }
        }
#endif
#ifdef __3DS__
        if (replayAction == CtrReplayFlow::Action::Start)
#else
        if (WAS_PRESSED(TH_BUTTON_SELECTMENU))
#endif
        {
            g_GameManager.isInReplay = 1;
            g_Supervisor.framerateMultiplier = 1.0;
            std::strcpy((char *)g_GameManager.replayFile, this->replayFilePaths[this->chosenReplay]);
            g_GameManager.difficulty = (Difficulty)this->currentReplay->header->difficulty;
            g_GameManager.character = this->currentReplay->header->shottypeChara / 2;
            g_GameManager.shotType = this->currentReplay->header->shottypeChara % 2;
            cur = 0;
            while (this->currentReplay->stageReplayData[cur] == NULL)
            {
                cur++;
            }
            g_GameManager.livesRemaining = this->currentReplay->stageReplayData[cur]->livesRemaining;
            g_GameManager.bombsRemaining = this->currentReplay->stageReplayData[cur]->bombsRemaining;
            std::free(this->currentReplay->header);
            std::free(this->currentReplay);
            this->currentReplay = NULL;
            g_GameManager.currentStage = this->cursor;
            g_Supervisor.curState = SUPERVISOR_STATE_GAMEMANAGER;
            return 1;
        }
        if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
        {
            std::free(this->currentReplay->header);
            std::free(this->currentReplay);
            this->currentReplay = NULL;
            this->gameState = STATE_REPLAY_ANIM;
            this->stateTimer = 0;
            for (cur = 0; cur < ARRAY_SIZE_SIGNED(this->vm); cur++)
            {
                this->vm[cur].pendingInterrupt = 4;
            }
            g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
            this->gameState = STATE_REPLAY_ANIM;
            anmVm = this->vm;
            for (cur = 0; cur < ARRAY_SIZE_SIGNED(this->vm); cur += 1, anmVm++)
            {
                anmVm->pendingInterrupt = 0xf;
            }
            this->cursor = this->chosenReplay;
        }
    }
    return 0;
}

ZunResult MainMenu::DrawReplayMenu() const
{
#ifdef __3DS__
    CtrReplayPanel::Show(*this);
    return ZUN_SUCCESS;
#else
    i32 replayAmount;
    i32 i;
    const AnmVm *vmRef;
    bool isSelected;
    bool isSelected2;

    vmRef = &this->vm[98];
    g_AsciiManager.AddFormatText(&vmRef->pos, "No.   Name      Date     Player   Rank");

    for (i = this->chosenReplay - this->chosenReplay % 15, replayAmount = i; i < replayAmount + 15; i++)
    {
        if (i >= this->replayFilesNum)
        {
            break;
        }
        vmRef++;
        if (!g_Supervisor.cfg.IsSoftwareTexturing())
        {
            if (i == this->chosenReplay)
            {
                g_AsciiManager.color = COLOR_LIGHT_RED;
            }
            else
            {
                g_AsciiManager.color = COLOR_GREY;
            }
        }
        else
        {
            isSelected = (i == this->chosenReplay);
            g_AsciiManager.isSelected = isSelected;

            if (i == this->chosenReplay)
            {
                g_AsciiManager.color = COLOR_WHITE;
            }
            else
            {
                g_AsciiManager.color = COLOR_GREY;
            }
        }

        g_AsciiManager.AddFormatText(&vmRef->pos, "%s %8s  %8s %7s  %7s", this->replayFileName[i],
                                     this->replayFileData[i].header->name, this->replayFileData[i].header->date,
                                     g_ShortCharacterList[this->replayFileData[i].header->shottypeChara],
                                     g_DifficultyList[this->replayFileData[i].header->difficulty]);
    }
    if (this->gameState == STATE_REPLAY_SELECT && this->currentReplay)
    {
        g_AsciiManager.color = COLOR_WHITE;
        g_AsciiManager.isSelected = false;

        vmRef = &this->vm[CtrMenuSlots::ReplayHeader];
        g_AsciiManager.AddFormatText(&vmRef->pos, "       %2.3f%%", this->currentReplay->header->slowdownRate);

        vmRef = &this->vm[114];
        g_AsciiManager.AddFormatText(&vmRef->pos, "Stage  LastScore");

        for (i = 0; i < 7; i++)
        {
            vmRef++;
            if (!g_Supervisor.cfg.IsSoftwareTexturing())
            {
                if (i == this->cursor)
                {
                    g_AsciiManager.color = COLOR_LIGHT_RED;
                }
                else
                {
                    g_AsciiManager.color = COLOR_GREY;
                }
            }
            else
            {
                isSelected2 = (i == this->cursor);
                g_AsciiManager.isSelected = isSelected2;
                if (i == this->cursor)
                {
                    g_AsciiManager.color = COLOR_WHITE;
                }
                else
                {
                    g_AsciiManager.color = COLOR_GREY;
                }
            }
            if (this->currentReplay->stageReplayData[i])
            {
                g_AsciiManager.AddFormatText(&vmRef->pos, "%s %9d", g_StageList[i],
                                             this->currentReplay->stageReplayData[i]->score);
            }
            else
            {
                g_AsciiManager.AddFormatText(&vmRef->pos, "%s ---------", g_StageList[i]);
            }
        }
    }
    g_AsciiManager.color = COLOR_WHITE;
    g_AsciiManager.isSelected = false;
    return ZUN_SUCCESS;
#endif
}

ZunResult MainMenu::LoadReplayMenu(MainMenu *menu)
{
    AnmVm *vm;
    i32 fileIdx;

    for (fileIdx = ANM_FILE_TITLE01; fileIdx <= ANM_FILE_TITLE04; fileIdx++)
    {
        g_AnmManager->ReleaseAnm(fileIdx);
    }

    if (g_AnmManager->LoadSurface(0, "data/title/select00.jpg") != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }

    if (g_AnmManager->LoadAnm(ANM_FILE_REPLAY, "data/replay00.anm", ANM_OFFSET_REPLAY) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }

    vm = &menu->vm[CtrMenuSlots::ReplayBegin];
    for (fileIdx = ANM_SCRIPT_REPLAY_START; fileIdx <= ANM_SCRIPT_REPLAY_END; fileIdx++, vm++)
    {
        g_AnmManager->ExecuteAnmIdx(vm, fileIdx);
        vm->flags.isVisible = 0;
        vm->flags.colorOp = AnmVmColorOp_Add;

        if ((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING & 1) == 0)
        {
            vm->color = COLOR_BLACK;
        }
        else
        {
            vm->color = COLOR_WHITE;
        }
        vm->posOffset = ZunVec3(0, 0, 0);
        vm->baseSpriteIndex = vm->activeSpriteIndex;
        vm->flags.zWriteDisable = 1;
    }
#ifdef __3DS__
    CtrReplayFlow::MenuReady();
    CtrGameLoop::ResetClock();
#endif
    return ZUN_SUCCESS;
}
