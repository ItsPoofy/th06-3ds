#include "gameplay/GameManager.hpp"
#include <touhou_ctr/Log.hpp>
#include "practice/Retry.hpp"
#ifdef __3DS__
#include "practice/Session.hpp"
#include "practice/Th06Run.hpp"
#include "practice/Th06Progress.hpp"
#include "platform/3ds/system/Runtime.hpp"
#include "practice/Completion.hpp"
#include "practice/RunTransition.hpp"
#include "platform/3ds/menu/ReplayFlow.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/gameplay/PauseMenu.hpp"
#include "platform/3ds/gameplay/StageScores.hpp"
#include "platform/3ds/system/Settings.hpp"
#endif
#include "graphics/AsciiManager.hpp"
#include "gameplay/BulletManager.hpp"
#include "core/ChainPriorities.hpp"
#include "gameplay/EclManager.hpp"
#include "gameplay/EffectManager.hpp"
#include "gameplay/EnemyManager.hpp"
#include "gameplay/Gui.hpp"
#include "gameplay/Player.hpp"
#include "replay/ReplayManager.hpp"
#include "records/ResultScreen.hpp"
#include "core/Rng.hpp"
#include "graphics/ScreenEffect.hpp"
#include "audio/SoundPlayer.hpp"
#include "gameplay/Stage.hpp"
#include "core/Supervisor.hpp"
#include "core/utils.hpp"

static const u32 g_ExtraLivesScores[5] = {10000000, 20000000, 40000000, 60000000, 1900000000};

static const char *const g_EclFiles[9] = {"dummy",
                                          "data/ecldata1.ecl",
                                          "data/ecldata2.ecl",
                                          "data/ecldata3.ecl",
                                          "data/ecldata4.ecl",
                                          "data/ecldata5.ecl",
                                          "data/ecldata6.ecl",
                                          "data/ecldata7.ecl",
                                          NULL};

struct AnmStageFiles
{
    const char *file1;
    const char *file2;
};

static const AnmStageFiles g_AnmStageFiles[8] = {
    {"dummy", "dummy"},
    {"data/stg1enm.anm", "data/stg1enm2.anm"},
    {"data/stg2enm.anm", "data/stg2enm2.anm"},
    {"data/stg3enm.anm", NULL},
    {"data/stg4enm.anm", NULL},
    {"data/stg5enm.anm", "data/stg5enm2.anm"},
    {"data/stg6enm.anm", "data/stg6enm2.anm"},
    {"data/stg7enm.anm", "data/stg7enm2.anm"},
};
struct DifficultyInfo
{
    u32 rank;
    u32 minRank;
    u32 maxRank;
};

static const DifficultyInfo g_DifficultyInfoForReplay[5] = {
    /* EASY    */ {16, 12, 20},
    /* NORMAL  */ {16, 10, 32},
    /* HARD    */ {16, 10, 32},
    /* LUNATIC */ {16, 10, 32},
    /* EXTRA   */ {16, 14, 18},
};

static const DifficultyInfo g_DifficultyInfo[5] = {
    /* EASY    */ {16, 12, 20},
    /* NORMAL  */ {16, 10, 32},
    /* HARD    */ {16, 10, 32},
    /* LUNATIC */ {16, 10, 32},
    /* EXTRA   */ {16, 14, 18},
};

GameManager g_GameManager;

static ChainElem g_GameManagerCalcChain;
static ChainElem g_GameManagerDrawChain;

#define MAX_SCORE 999999999
#define MAX_CLEARS 99

#define DEMO_FADEOUT_FRAMES 3600
#define DEMO_FRAMES 3720

#define GUI_SCORE_STEP 78910

#define MAX_LIVES 8

ChainCallbackResult GameManager::OnUpdate(GameManager *gameManager)
{
    u32 isInMenu;
    u32 scoreIncrement;

    if (gameManager->demoMode)
    {
        if (WAS_PRESSED(TH_BUTTON_ANY))
        {
            g_Supervisor.curState = SUPERVISOR_STATE_MAINMENU;
        }
        gameManager->demoFrames++;
        if (gameManager->demoFrames == DEMO_FADEOUT_FRAMES)
        {
            ScreenEffect::RegisterChain(SCREEN_EFFECT_FADE_OUT, 120, 0x000000, 0, 0);
        }
        if (gameManager->demoFrames >= DEMO_FRAMES)
        {
            g_Supervisor.curState = SUPERVISOR_STATE_MAINMENU;
        }
    }
    if (!gameManager->isInRetryMenu && !gameManager->isInGameMenu && !gameManager->demoMode &&
        WAS_PRESSED(TH_BUTTON_MENU)
#ifdef __3DS__
        && !Practice::Completion::Active()
#endif
    )
    {
        gameManager->isInGameMenu = 1;
#ifdef __3DS__
        CtrPause::CapturePrePauseInput(g_LastFrameInput);
        g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
#endif
        g_GameManager.arcadeRegionTopLeftPos.x = GAME_REGION_LEFT;
        g_GameManager.arcadeRegionTopLeftPos.y = GAME_REGION_TOP;
        g_GameManager.arcadeRegionSize.x = GAME_REGION_WIDTH;
        g_GameManager.arcadeRegionSize.y = GAME_REGION_HEIGHT;
        g_Supervisor.unk198 = 3;
    }

    if (!gameManager->isInRetryMenu && !gameManager->isInGameMenu)
    {
        isInMenu = 1;
    }
    else
    {
        isInMenu = 0;
    }

    gameManager->isInMenu = isInMenu;

    SetupStageViewport(*gameManager);
    g_GfxBackend->SetClearDepth(1.0f);
#ifndef __3DS__
    // The native draw pass clears depth once after all fixed simulation steps.
    g_GfxBackend->Clear(CLEAR_DEPTH_BUFFER);
#endif

    if (gameManager->isInGameMenu == 1 || gameManager->isInGameMenu == 2 || gameManager->isInRetryMenu)
    {
        return CHAIN_CALLBACK_RESULT_BREAK;
    }

    if (gameManager->score >= MAX_SCORE + 1)
    {
        gameManager->score = MAX_SCORE - 9;
    }
    if (gameManager->guiScore != gameManager->score)
    {
        if (gameManager->score < gameManager->guiScore)
        {
            gameManager->score = gameManager->guiScore;
        }

        scoreIncrement = (gameManager->score - gameManager->guiScore) >> 5;
        if (scoreIncrement >= GUI_SCORE_STEP)
        {
            scoreIncrement = GUI_SCORE_STEP;
        }
        else if (scoreIncrement < 10)
        {
            scoreIncrement = 10;
        }
        scoreIncrement = scoreIncrement - scoreIncrement % 10;

        if (gameManager->nextScoreIncrement < scoreIncrement)
        {
            gameManager->nextScoreIncrement = scoreIncrement;
        }
        if (gameManager->guiScore + gameManager->nextScoreIncrement > gameManager->score)
        {
            gameManager->nextScoreIncrement = gameManager->score - gameManager->guiScore;
        }

        gameManager->guiScore += gameManager->nextScoreIncrement;
        if (gameManager->guiScore >= gameManager->score)
        {
            gameManager->nextScoreIncrement = 0;
            gameManager->guiScore = gameManager->score;
        }
        if (gameManager->extraLives >= 0 && g_ExtraLivesScores[gameManager->extraLives] <= gameManager->guiScore)
        {
            if (gameManager->livesRemaining < MAX_LIVES)
            {
                gameManager->livesRemaining++;
                g_SoundPlayer.PlaySoundByIdx(SOUND_1UP);
            }
            g_Gui.flags.flag0 = 2;
            gameManager->extraLives++;
            g_GameManager.IncreaseSubrank(200);
        }
        if (gameManager->highScore < gameManager->guiScore
#ifdef __3DS__
            && Practice::Current().SavesPoints()
#endif
        )
        {
            gameManager->highScore = gameManager->guiScore;
        }
    }
    gameManager->gameFrames++;
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}

ChainCallbackResult GameManager::OnDraw(GameManager *gameManager)
{
#ifdef __3DS__
    CtrPresentation::MarkScene();
#endif

    // Restore the stage camera before every draw, including draws without an update.
    SetupStageViewport(*gameManager);
    if (gameManager->isInGameMenu)
    {
        gameManager->isInGameMenu = 2;
    }
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}

ZunResult GameManager::RegisterChain()
{
    GameManager *mgr = &g_GameManager;

    g_GameManagerCalcChain.callback = (ChainCallback)GameManager::OnUpdate;
    g_GameManagerCalcChain.addedCallback = NULL;
    g_GameManagerCalcChain.deletedCallback = NULL;
    g_GameManagerCalcChain.addedCallback = (ChainAddedCallback)GameManager::AddedCallback;
    g_GameManagerCalcChain.deletedCallback = (ChainDeletedCallback)GameManager::DeletedCallback;
    g_GameManagerCalcChain.arg = mgr;

    mgr->gameFrames = 0;

    if (g_Chain.AddToCalcChain(&g_GameManagerCalcChain, TH_CHAIN_PRIO_CALC_GAMEMANAGER))
    {
        return ZUN_ERROR;
    }
    g_GameManagerDrawChain.callback = (ChainCallback)GameManager::OnDraw;
    g_GameManagerDrawChain.addedCallback = NULL;
    g_GameManagerDrawChain.deletedCallback = NULL;
    g_GameManagerDrawChain.arg = mgr;
    g_Chain.AddToDrawChain(&g_GameManagerDrawChain, TH_CHAIN_PRIO_DRAW_GAMEMANAGER);
    return ZUN_SUCCESS;
}

ZunResult GameManager::AddedCallback(GameManager *mgr)
{
    ScoreDat *scoredat;
    u32 clrdIdx;
    u32 catkCursor;
    i32 i;
    Catk *catk;
    bool failedToLoadReplay;
    i32 padding[3];

    failedToLoadReplay = false;
    const bool freshRun = g_Supervisor.curState != SUPERVISOR_STATE_GAMEMANAGER_REINIT || Practice::Retry::Restoring();
#ifdef __3DS__
    const bool preserveRetryMusic = CtrPause::TakeRetryMusic();
    if (freshRun)
    {
        CtrPause::CaptureRun();
        CtrSettings::BeginRun(mgr->isInReplay || mgr->demoMode);
    }
#endif
    if (freshRun)
    {
        g_Supervisor.defaultConfig.bombCount = g_GameManager.bombsRemaining;
        g_Supervisor.defaultConfig.lifeCount = g_GameManager.livesRemaining;
        mgr->arcadeRegionTopLeftPos.x = 32.0;
        mgr->arcadeRegionTopLeftPos.y = 16.0;
        mgr->arcadeRegionSize.x = 384.0;
        mgr->arcadeRegionSize.y = 448.0;
        mgr->playerMovementAreaTopLeftPos.x = 8.0;
        mgr->playerMovementAreaTopLeftPos.y = 16.0;
        mgr->playerMovementAreaSize.x = 368.0;
        mgr->playerMovementAreaSize.y = 416.0;
        mgr->counat = 0;
        mgr->guiScore = 0;
        mgr->score = 0;
        mgr->nextScoreIncrement = 0;
        mgr->highScore = 100000;
        mgr->currentPower = 0;
        mgr->numRetries = 0;
        if (6 <= mgr->currentStage)
        {
            mgr->difficulty = EXTRA;
        }
        if (mgr->difficulty < EXTRA)
        {
            mgr->extraLives = 0;
        }
        else
        {
            mgr->extraLives = 4;
        }
        g_GameManager.powerItemCountForScore = 0;
        mgr->rank = 8;
        mgr->grazeInTotal = 0;
        mgr->pointItemsCollected = 0;
        for (catk = mgr->catk, i = 0; i < ARRAY_SIZE_SIGNED(mgr->catk); i++, catk++)
        {
            for (catkCursor = 0; catkCursor < sizeof(Catk) / sizeof(u16); catkCursor++)
            {
                ((u16 *)catk)[catkCursor] = g_Rng.GetRandomU16();
            }
            catk->base.magic = CATK_MAGIC;
            catk->base.unkLen = sizeof(Catk);
            catk->base.th6kLen = sizeof(Catk);
            catk->base.version = TH6K_VERSION;
            catk->idx = i;
            catk->numAttempts = 0;
            catk->numSuccess = 0;
        }
        scoredat = ResultScreen::OpenScore("score.dat");
        g_GameManager.highScore =
            ResultScreen::GetHighScore(scoredat, NULL, g_GameManager.CharacterShotType(), g_GameManager.difficulty);
        ResultScreen::ParseCatk(scoredat, mgr->catk);
        ResultScreen::ParseClrd(scoredat, mgr->clrd);
        ResultScreen::ParsePscr(scoredat, (Pscr *)mgr->pscr);
        if (mgr->isInPracticeMode != 0 && mgr->difficulty < EXTRA && mgr->currentStage < 6)
        {
            g_GameManager.highScore =
                mgr->pscr[g_GameManager.CharacterShotType()][g_GameManager.currentStage][g_GameManager.difficulty]
                    .score;
        }
        ResultScreen::ReleaseScoreDat(scoredat);
        mgr->rank = g_DifficultyInfo[g_GameManager.difficulty].rank;
        mgr->minRank = g_DifficultyInfo[g_GameManager.difficulty].minRank;
        mgr->maxRank = g_DifficultyInfo[g_GameManager.difficulty].maxRank;
        mgr->deaths = 0;
        mgr->bombsUsed = 0;
        mgr->spellcardsCaptured = 0;
    }
    else
    {
        mgr->guiScore = mgr->score;
        mgr->nextScoreIncrement = 0;
    }
#ifdef __3DS__
    if (!mgr->isInPracticeMode || mgr->isInReplay)
        Practice::Reset();
#endif
    mgr->subRank = 0;
    mgr->pointItemsCollectedInStage = 0;
    mgr->grazeInStage = 0;
    mgr->isInGameMenu = 0;
    mgr->currentStage = mgr->currentStage + 1;
    if (mgr->CanRecordProgress())
    {
        clrdIdx = g_GameManager.CharacterShotType();
        if (mgr->numRetries == 0 &&
            mgr->clrd[clrdIdx].difficultyClearedWithRetries[g_GameManager.difficulty] < mgr->currentStage - 1)
        {
            mgr->clrd[clrdIdx].difficultyClearedWithRetries[g_GameManager.difficulty] = mgr->currentStage - 1;
        }
        if (mgr->clrd[clrdIdx].difficultyClearedWithoutRetries[g_GameManager.difficulty] < mgr->currentStage - 1)
        {
            mgr->clrd[clrdIdx].difficultyClearedWithoutRetries[g_GameManager.difficulty] = mgr->currentStage - 1;
        }
    }
    if (mgr->isInPracticeMode != 0)
    {
        switch (mgr->currentStage)
        {
        case STAGE2:
            break;
        case STAGE3:
            mgr->currentPower = 64;
            break;
        default:
            mgr->currentPower = 128;
        }
    }
    g_Supervisor.LoadPbg3(CM_PBG3_INDEX, TH_CM_DAT_FILE);
    g_Supervisor.LoadPbg3(ST_PBG3_INDEX, TH_ST_DAT_FILE);
    if (g_GameManager.isInReplay == 1)
    {
        if (ReplayManager::RegisterChain(1, (char *)g_GameManager.replayFile) != ZUN_SUCCESS)
        {
            failedToLoadReplay = true;
        }
        while (g_ExtraLivesScores[mgr->extraLives] <= mgr->guiScore)
        {
            mgr->extraLives++;
        }
        mgr->minRank = g_DifficultyInfoForReplay[g_GameManager.difficulty].minRank;
        mgr->maxRank = g_DifficultyInfoForReplay[g_GameManager.difficulty].maxRank;
    }
    g_Rng.generationCount = 0;
    mgr->randomSeed = g_Rng.seed;
    if (Stage::RegisterChain(mgr->currentStage) != ZUN_SUCCESS)
    {
        g_GameErrorContext.Log(TH_ERR_GAMEMANAGER_FAILED_TO_INITIALIZE_STAGE);
        return ZUN_ERROR;
    }

    if (Player::RegisterChain(0) != ZUN_SUCCESS)
    {
        g_GameErrorContext.Log(TH_ERR_GAMEMANAGER_FAILED_TO_INITIALIZE_PLAYER);
        return ZUN_ERROR;
    }
    if (BulletManager::RegisterChain("data/etama.anm") != ZUN_SUCCESS)
    {
        g_GameErrorContext.Log(TH_ERR_GAMEMANAGER_FAILED_TO_INITIALIZE_BULLETMANAGER);
        return ZUN_ERROR;
    }
    if (EnemyManager::RegisterChain(g_AnmStageFiles[mgr->currentStage].file1,
                                    g_AnmStageFiles[mgr->currentStage].file2) != ZUN_SUCCESS)
    {
        g_GameErrorContext.Log(TH_ERR_GAMEMANAGER_FAILED_TO_INITIALIZE_ENEMYMANAGER);
        return ZUN_ERROR;
    }
    if (g_EclManager.Load(g_EclFiles[mgr->currentStage]) != ZUN_SUCCESS)
    {
        g_GameErrorContext.Log(TH_ERR_GAMEMANAGER_FAILED_TO_INITIALIZE_ECLMANAGER);
        return ZUN_ERROR;
    }
    if (EffectManager::RegisterChain() != ZUN_SUCCESS)
    {
        g_GameErrorContext.Log(TH_ERR_GAMEMANAGER_FAILED_TO_INITIALIZE_EFFECTMANAGER);
        return ZUN_ERROR;
    }
    if (Gui::RegisterChain() != ZUN_SUCCESS)
    {
        g_GameErrorContext.Log(TH_ERR_GAMEMANAGER_FAILED_TO_INITIALIZE_GUI);
        return ZUN_ERROR;
    }
    if (g_GameManager.isInReplay == 0
#ifdef __3DS__
        && !Practice::Current().Custom()
#endif
    )
    {
        ReplayManager::RegisterChain(0, "replay/th6_00.rpy");
    }
    if (g_GameManager.demoMode == 0)
    {
#ifdef __3DS__
        if (!preserveRetryMusic)
#endif
            g_Supervisor.PlayAudio(g_Stage.stdData->songPaths[0]);
    }
    mgr->isInRetryMenu = 0;
    mgr->isInMenu = 1;
    if (freshRun)
    {
        g_Supervisor.unk1b4 = 0.0;
        g_Supervisor.unk1b8 = 0.0;
    }
    mgr->isTimeStopped = false;
#ifdef __3DS__
    CtrStageScores::BeginStage();
#endif
    mgr->score = 0;
    mgr->isGameCompleted = 0;
    g_AsciiManager.InitializeVms();
    if (failedToLoadReplay)
    {
        g_Supervisor.curState = SUPERVISOR_STATE_MAINMENU;
    }
    g_Supervisor.unk198 = 3;
#ifdef __3DS__
    if (!Practice::Th06Run::Begin())
    {
        g_GameErrorContext.Log("The selected practice section could not be initialized\n");
        g_Supervisor.curState = SUPERVISOR_STATE_MAINMENU;
    }
    else if (Practice::Current().Custom() && Practice::Current().running)
    {
        Practice::RunTransition::BeginEntry();
    }
    else if (mgr->isInReplay && !mgr->demoMode && !failedToLoadReplay)
    {
        CtrReplayFlow::Entered();
    }
    else if (!mgr->isInReplay && !mgr->demoMode && !Practice::Current().Custom() &&
             !Practice::Th06Progress::VisitStage(mgr->difficulty, mgr->currentStage))
    {
        TouhouCtr::Log::Error("Unable to save practice stage visit");
    }
#endif
    return ZUN_SUCCESS;
}

ZunResult GameManager::DeletedCallback(GameManager *mgr)
{
#ifdef __3DS__
    CtrStageScores::RecordCurrent();
#endif
    i32 padding1, padding2, padding3;

    if (!g_GameManager.demoMode
#ifdef __3DS__
        && !CtrPause::PreserveRetryMusic()
#endif
    )
    {
        g_Supervisor.StopAudio();
    }
#ifdef __3DS__
    Practice::Th06Run::End();
#endif
    Stage::CutChain();
    BulletManager::CutChain();
    Player::CutChain();
    EnemyManager::CutChain();
    g_EclManager.Unload();
    EffectManager::CutChain();
    Gui::CutChain();
    ReplayManager::StopRecording();
    mgr->isInMenu = 0;
    mgr->isInGameMenu = 0;
    mgr->isInRetryMenu = 0;
    g_AsciiManager.InitializeVms();
    return ZUN_SUCCESS;
}

void GameManager::CutChain()
{
    g_Chain.Cut(&g_GameManagerCalcChain);
    g_Chain.Cut(&g_GameManagerDrawChain);
}

void GameManager::SetupStageViewport(const GameManager &gameManager)
{
    g_AnmManager->FlushVertexBuffer();
    g_Supervisor.viewport.x = gameManager.arcadeRegionTopLeftPos.x;
    g_Supervisor.viewport.y = gameManager.arcadeRegionTopLeftPos.y;
    g_Supervisor.viewport.width = gameManager.arcadeRegionSize.x;
    g_Supervisor.viewport.height = gameManager.arcadeRegionSize.y;
    g_Supervisor.viewport.minZ = 0.5;
    g_Supervisor.viewport.maxZ = 1.0;
    SetupCamera(0);
    g_Supervisor.viewport.Set();
}

void GameManager::SetupCameraStageBackground(f32 extraRenderDistance)
{
    ZunVec3 eyeVec;
    ZunVec3 atVec;
    ZunVec3 upVec;
    f32 fov;
    f32 aspectRatio;
    f32 viewportMiddleWidth;
    f32 viewportMiddleHeight;
    f32 cameraDistance;

    g_AnmManager->SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);

    viewportMiddleWidth = g_Supervisor.viewport.width / 2.0f;
    viewportMiddleHeight = g_Supervisor.viewport.height / 2.0f;
    aspectRatio = (f32)g_Supervisor.viewport.width / (f32)g_Supervisor.viewport.height;
    fov = ZUN_PI * (30.0f / 180.0f);
    cameraDistance = viewportMiddleHeight / ZUN_TANF(fov / 2);
    upVec.x = 0.0f;
    upVec.y = 1.0f;
    upVec.z = 0.0f;
    atVec.x = viewportMiddleWidth;
    atVec.y = -viewportMiddleHeight;
    atVec.z = 0.0f;
    eyeVec.x = viewportMiddleWidth;
    eyeVec.y = -viewportMiddleHeight;
    eyeVec.z = -cameraDistance;
    ZunMatrix viewMatrix = createViewMatrix(eyeVec, atVec, upVec);
    g_AnmManager->SetTransformMatrix(MATRIX_VIEW, viewMatrix);
    g_Supervisor.viewMatrix = viewMatrix;

    g_GameManager.cameraDistance = ZUN_FABSF(cameraDistance);

    ZunMatrix perspectiveMatrix = perspectiveMatrixFromFOV(fov, aspectRatio, 100.0f, 10000.0f + extraRenderDistance);
    g_AnmManager->SetTransformMatrix(MATRIX_PROJECTION, perspectiveMatrix);
    g_Supervisor.projectionMatrix = perspectiveMatrix;
    return;
}

void GameManager::SetupCamera(f32 extraRenderDistance)
{
    ZunVec3 eyeVec;
    ZunVec3 atVec;
    ZunVec3 upVec;
    f32 fov;
    f32 aspectRatio;
    f32 viewportMiddleWidth;
    f32 viewportMiddleHeight;
    f32 cameraDistance;

    f32 atVecY;
    f32 atVecX;
    f32 eyeVecZ;

    g_AnmManager->SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);

    viewportMiddleWidth = g_Supervisor.viewport.width / 2.0f;
    viewportMiddleHeight = g_Supervisor.viewport.height / 2.0f;
    aspectRatio = (f32)g_Supervisor.viewport.width / (f32)g_Supervisor.viewport.height;
    fov = ZUN_PI * (30.0f / 180.0f);
    cameraDistance = viewportMiddleHeight / ZUN_TANF(fov / 2);
    upVec.x = 0.0f;
    upVec.y = 1.0f;
    upVec.z = 0.0f;
    atVecY = -viewportMiddleHeight + (f32)g_GameManager.stageCameraFacingDir.y;
    atVecX = viewportMiddleWidth + (f32)g_GameManager.stageCameraFacingDir.x;
    atVec.x = atVecX;
    atVec.y = atVecY;
    atVec.z = 0;
    eyeVecZ = -cameraDistance * (f32)g_GameManager.stageCameraFacingDir.z;
    eyeVec.x = viewportMiddleWidth;
    eyeVec.y = -viewportMiddleHeight;
    eyeVec.z = eyeVecZ;

    ZunMatrix viewMatrix = createViewMatrix(eyeVec, atVec, upVec);
    g_AnmManager->SetTransformMatrix(MATRIX_VIEW, viewMatrix);
    g_Supervisor.viewMatrix = viewMatrix;

    g_GameManager.cameraDistance = ZUN_FABSF(cameraDistance);

    ZunMatrix perspectiveMatrix = perspectiveMatrixFromFOV(fov, aspectRatio, 100.0f, 10000.0f + extraRenderDistance);
    g_AnmManager->SetTransformMatrix(MATRIX_PROJECTION, perspectiveMatrix);
    g_Supervisor.projectionMatrix = perspectiveMatrix;

    return;
}

void GameManager::IncreaseSubrank(i32 amount)
{
    this->subRank = this->subRank + amount;
    while (this->subRank >= 100)
    {
        this->rank++;
        this->subRank -= 100;
    }
    if (this->rank > this->maxRank)
    {
        this->rank = this->maxRank;
    }
}

void GameManager::DecreaseSubrank(i32 amount)
{
    this->subRank = this->subRank - amount;
    while (this->subRank < 0)
    {
        this->rank--;
        this->subRank += 100;
    }
    if (this->rank < this->minRank)
    {
        this->rank = this->minRank;
    }
}

GameManager::GameManager()
{

    memset(this, 0, sizeof(GameManager));

    (this->arcadeRegionTopLeftPos).x = GAME_REGION_LEFT;
    (this->arcadeRegionTopLeftPos).y = GAME_REGION_TOP;
    (this->arcadeRegionSize).x = GAME_REGION_WIDTH;
    (this->arcadeRegionSize).y = GAME_REGION_HEIGHT;
}

i32 GameManager::HasReachedMaxClears(i32 character, i32 shottype) const
{
    return (this->clrd[shottype + character * 2].difficultyClearedWithRetries[1] == MAX_CLEARS ||
            this->clrd[shottype + character * 2].difficultyClearedWithRetries[2] == MAX_CLEARS ||
            this->clrd[shottype + character * 2].difficultyClearedWithRetries[3] == MAX_CLEARS);
}
