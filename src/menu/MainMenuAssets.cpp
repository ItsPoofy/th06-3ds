#include "platform/3ds/menu/MenuSlots.hpp"
#include "menu/MainMenu.hpp"
#include "core/i18n.hpp"
#include "menu/MenuSupport.hpp"
#include "animation/AnmManager.hpp"
#include "core/Chain.hpp"
#include "core/ChainPriorities.hpp"
#include "gameplay/GameManager.hpp"
#include "records/ResultScreen.hpp"
#include "graphics/ScreenEffect.hpp"
#include "core/Supervisor.hpp"
#ifdef __3DS__
#include "platform/3ds/audio/NdspAudio.hpp"
#include "platform/3ds/system/GameLoop.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/menu/ReplayFlow.hpp"
#include "platform/3ds/menu/ReplayPanel.hpp"
#include "platform/3ds/menu/SelectionFlow.hpp"
#include "platform/3ds/menu/SelectionLayout.hpp"
#include "platform/3ds/gameplay/StageScores.hpp"
#include "practice/RunTransition.hpp"
#endif
#include <cstring>
#include <cstdlib>

ZunResult MainMenu::LoadTitleAnm(MainMenu *menu)
{
    i32 i;

    g_Supervisor.LoadPbg3(3, TH_TL_DAT_FILE);
    for (i = ANM_FILE_SELECT01; i <= ANM_FILE_REPLAY; i++)
    {
        g_AnmManager->ReleaseAnm(i);
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_TITLE01, "data/title01.anm", ANM_OFFSET_TITLE01))
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_TITLE02, "data/title02.anm", ANM_OFFSET_TITLE02))
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_TITLE03, "data/title03.anm", ANM_OFFSET_TITLE03))
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_TITLE04, "data/title04.anm", ANM_OFFSET_TITLE04))
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_TITLE01S, "data/title01s.anm", ANM_OFFSET_TITLE01S))
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_TITLE04S, "data/title04s.anm", ANM_OFFSET_TITLE04S))
    {
        return ZUN_ERROR;
    }

    for (i = 0; i < CtrMenuSlots::SelectionBegin; i++)
    {
        g_AnmManager->ExecuteAnmIdx(&menu->vm[i], ANM_SCRIPT_TITLE01_START + i);
        menu->vm[i].flags.isVisible = 0;
        menu->vm[i].baseSpriteIndex = menu->vm[i].activeSpriteIndex;
        menu->vm[i].flags.zWriteDisable = 1;
    }

    if (g_AnmManager->LoadSurface(0, "data/title/title00.jpg"))
    {
        return ZUN_ERROR;
    }

    return ZUN_SUCCESS;
}

ZunResult MainMenu::LoadDiffCharSelect(MainMenu *menu)
{
#ifdef __3DS__
    CtrSelectionFlow::Reset();
    CtrSelection::Reset();
#endif
    AnmVm *vm;
    i32 i;

    for (i = ANM_FILE_TITLE01; i <= ANM_FILE_TITLE04; i++)
    {
        g_AnmManager->ReleaseAnm(i);
    }
    if (g_AnmManager->LoadSurface(0, "data/title/select00.jpg") != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_SELECT01, "data/select01.anm", ANM_OFFSET_SELECT01) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_SELECT02, "data/select02.anm", ANM_OFFSET_SELECT02) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_SELECT03, "data/select03.anm", ANM_OFFSET_SELECT03) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_SELECT04, "data/select04.anm", ANM_OFFSET_SELECT04) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_SELECT05, "data/select05.anm", ANM_OFFSET_SELECT05) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_SLPL00A, "data/slpl00a.anm", ANM_OFFSET_SLPL00A) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_SLPL00B, "data/slpl00b.anm", ANM_OFFSET_SLPL00B) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_SLPL01A, "data/slpl01a.anm", ANM_OFFSET_SLPL01A) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    if (g_AnmManager->LoadAnm(ANM_FILE_SLPL01B, "data/slpl01b.anm", ANM_OFFSET_SLPL01B) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    for (vm = &menu->vm[0x50], i = ANM_SCRIPT_SELECT01_START; i <= ANM_SCRIPT_SELECT01_END; i++, vm++)
    {
        g_AnmManager->ExecuteAnmIdx(vm, i);
        vm->flags.isVisible = 0;
        vm->flags.colorOp = AnmVmColorOp_Add;
        if (((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1) == 0)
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
    CtrGameLoop::ResetClock();
#endif
    return ZUN_SUCCESS;
}

ZunResult MainMenu::RegisterChain(u32 isDemo)
{
    MainMenu *menu = &g_MainMenu;

    std::memset(menu, 0, sizeof(MainMenu));
    g_GameManager.isInGameMenu = 0;
#ifdef __3DS__
    menu->gameState = isDemo || CtrReplayFlow::ReturningToList() ? STATE_REPLAY_LOAD : STATE_STARTUP;
#else
    menu->gameState = isDemo ? STATE_REPLAY_LOAD : STATE_STARTUP;
#endif
    g_Supervisor.framerateMultiplier = 0.0;
    menu->chainCalc = g_Chain.CreateElem((ChainCallback)MainMenu::OnUpdate);
    menu->chainCalc->arg = menu;
    menu->chainCalc->addedCallback = (ChainAddedCallback)MainMenu::AddedCallback;
    menu->chainCalc->deletedCallback = (ChainDeletedCallback)MainMenu::DeletedCallback;
    menu->stateTimer = 0;
    if (g_Chain.AddToCalcChain(menu->chainCalc, TH_CHAIN_PRIO_CALC_MAINMENU) != 0)
    {
        return ZUN_ERROR;
    }
    menu->chainDraw = g_Chain.CreateElem((ChainCallback)MainMenu::OnDraw);
    menu->chainDraw->arg = menu;
    g_Chain.AddToDrawChain(menu->chainDraw, TH_CHAIN_PRIO_DRAW_MAINMENU);
    menu->lastFrameTime = 0;
    menu->stateTimer = MenuDuration(60);
    menu->frameCountForRefreshRateCalc = 0;
    return ZUN_SUCCESS;
}

ZunResult MainMenu::AddedCallback(MainMenu *m)
{
    i32 i;
    ScoreDat *scoredat;
    AnmManager *anmmgr;

    anmmgr = g_AnmManager;

    for (i = 0; i < ANM_OFFSET_TITLE01S - ANM_OFFSET_TITLE01; i++)
    {
        anmmgr->scripts[i + ANM_OFFSET_TITLE01] = NULL;
    }
    m->unk_81e4 = 0;

#ifdef __3DS__
    m->returnToMenuList = g_Supervisor.wantedState2 == SUPERVISOR_STATE_RESULTSCREEN ||
                          g_Supervisor.wantedState2 == SUPERVISOR_STATE_MUSICROOM;
#endif
    switch (g_Supervisor.wantedState2)
    {
    case SUPERVISOR_STATE_GAMEMANAGER:
    case SUPERVISOR_STATE_GAMEMANAGER_REINIT:
    case SUPERVISOR_STATE_RESULTSCREEN_FROMGAME:
        m->cursor = g_GameManager.difficulty == EXTRA;
        break;
    case SUPERVISOR_STATE_RESULTSCREEN:
        m->cursor = 4;
        break;
    case SUPERVISOR_STATE_MUSICROOM:
        m->cursor = 5;
        break;
    case SUPERVISOR_STATE_INIT:
    case SUPERVISOR_STATE_MAINMENU:
    default:
        m->cursor = 0;
    }

    if (g_GameManager.isInPracticeMode != 0)
    {
        m->cursor = 2;
    }

    g_GameManager.isInPracticeMode = 0;
    if ((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING & 1) == 0)
    {
        m->color1 = 0x80004000;
        m->color2 = 0xff008000;
    }
    else
    {
        m->color1 = 0x80ffffff;
        m->color2 = 0xffffffff;
    }
    m->minimumOpacity = 0;
    m->menuTextColor = 0x40000000;
    m->numFramesSinceActive = 0;
    m->framesActive = 0;
    m->unk_10f28 = 0x10;
    m->currentReplay = NULL;
    scoredat = ResultScreen::OpenScore("score.dat");
    ResultScreen::ParseCatk(scoredat, g_GameManager.catk);
    ResultScreen::ParseClrd(scoredat, g_GameManager.clrd);
    ResultScreen::ParsePscr(scoredat, (Pscr *)g_GameManager.pscr);
#ifdef __3DS__
    CtrStageScores::Load(scoredat->rawScoreFile);
#endif
    ResultScreen::ReleaseScoreDat(scoredat);
    if (g_GameManager.demoMode == 0)
    {
#ifdef __3DS__
        constexpr unsigned titleFadeColor = 0;
#else
        constexpr unsigned titleFadeColor = 0xffffff;
#endif
        if (g_Supervisor.startupTimeBeforeMenuMusic == 0)
        {
#ifdef __3DS__
            if (!CtrAudio::MusicPlaying("bgm/th06_01.wav"))
#endif
                g_Supervisor.PlayAudio("bgm/th06_01.mid");
#ifdef __3DS__
            if (!m->returnToMenuList && !CtrReplayFlow::ReturningToList() && !Practice::RunTransition::ExitPresented())
#endif
                ScreenEffect::RegisterChain(SCREEN_EFFECT_FADE_IN, MenuDuration(120), titleFadeColor, 0, 0);
        }
        else
        {
#ifdef __3DS__
            if (!Practice::RunTransition::ExitPresented())
#endif
                ScreenEffect::RegisterChain(SCREEN_EFFECT_FADE_IN, MenuDuration(200), titleFadeColor, 0, 0);
        }
    }
    g_GameManager.demoMode = 0;
    g_GameManager.demoFrames = 0;
    return ZUN_SUCCESS;
}

ZunResult MainMenu::DeletedCallback(MainMenu *menu)
{
    AnmManager *mgr;
    void *replay;
    i32 i1, i2;

    MainMenu::ReleaseTitleAnm();
#ifdef __3DS__
    // Score and Music Room immediately reuse the title's font atlases.
    if (g_Supervisor.curState == SUPERVISOR_STATE_RESULTSCREEN || g_Supervisor.curState == SUPERVISOR_STATE_MUSICROOM)
        CtrReplayPanel::Release();
    else
        CtrPresentation::ReleaseMenuText();
#endif
    for (i1 = ANM_FILE_SELECT01; i1 <= ANM_FILE_REPLAY; i1++)
    {
        g_AnmManager->ReleaseAnm(i1);
    }
    g_AnmManager->ReleaseSurface(0);

    mgr = g_AnmManager;
    for (i2 = 0; i2 < ANM_OFFSET_TITLE01S - ANM_OFFSET_TITLE01; i2++)
    {
        mgr->scripts[ANM_OFFSET_TITLE01 + i2] = NULL;
    }
    g_Chain.Cut(menu->chainDraw);
    menu->chainDraw = NULL;

    replay = menu->currentReplay;
    free(replay);
    return ZUN_SUCCESS;
}

void MainMenu::ReleaseTitleAnm()
{
    for (i32 i = ANM_FILE_TITLE01; i <= ANM_FILE_SELECT01; i++)
    {
        g_AnmManager->ReleaseAnm(i);
    }
}
