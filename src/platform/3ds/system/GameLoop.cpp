#include "platform/3ds/system/GameLoop.hpp"
#include "platform/3ds/system/FixedStepClock.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/menu/ReplayFlow.hpp"
#include "animation/AnmManager.hpp"
#include "core/Chain.hpp"
#include "audio/SoundPlayer.hpp"
#include "gameplay/GameManager.hpp"
#include "gameplay/Stage.hpp"
#include "core/Supervisor.hpp"
#include "platform/3ds/system/Settings.hpp"
#include <touhou_ctr/FrameSteps.hpp>
#include <touhou_ctr/Log.hpp>
#include "menu/MainMenu.hpp"
#include <SDL2/SDL_timer.h>
#include "platform/3ds/diagnostics/Diagnostics.hpp"

namespace
{
FixedStepClock simulationClock;
unsigned clockGeneration = 0;

bool GameplayActive()
{
    return g_Supervisor.curState == SUPERVISOR_STATE_GAMEMANAGER &&
           g_Supervisor.wantedState == SUPERVISOR_STATE_GAMEMANAGER &&
           !g_GameManager.isInGameMenu && !g_GameManager.isInRetryMenu;
}

void DrawFrame()
{
    TouhouCtr::Profiler::Scope timing(TouhouCtr::Profiler::Metric::Draw);
    // curState is the requested scene; wantedState is the installed chain.
    // A retiring scene can already have removed its draw callback. Retain the
    // completed display until Supervisor constructs and draws the next one.
    if (g_Supervisor.curState != g_Supervisor.wantedState)
        return;
    CtrPresentation::BeginScene();
    ZunViewport fullscreen{0, 0, GAME_WINDOW_WIDTH, GAME_WINDOW_HEIGHT, 0, 1};
    fullscreen.Set();
    // Main-menu backgrounds are composed once at the native 400px width.
    // Its engine layer contains only the original animated foreground sprites.
    const bool playing = g_Supervisor.wantedState == SUPERVISOR_STATE_GAMEMANAGER ||
                         g_Supervisor.wantedState == SUPERVISOR_STATE_GAMEMANAGER_REINIT;
    static_cast<CtrRenderer *>(g_GfxBackend)->SetGameplayLayout(playing);
    const auto color = playing ? (g_Stage.skyFog.color | 0xff000000u) : 0u;
    g_GfxBackend->SetClearColor(((color >> 16) & 255) / 255.0f, ((color >> 8) & 255) / 255.0f, (color & 255) / 255.0f,
                                (color >> 24) / 255.0f);
    g_GfxBackend->Clear(CLEAR_COLOR_BUFFER | CLEAR_DEPTH_BUFFER);
    g_AnmManager->SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
    g_Supervisor.viewport.Set();
    g_AnmManager->ClearVertexBuffer();
    g_AnmManager->flushesThisFrame = 0;
    g_Chain.RunDrawChain();
    g_AnmManager->SetCurrentTexture(0);
    g_AnmManager->FlushVertexBuffer();
    if (CtrPresentation::HasScene())
        static_cast<CtrRenderer *>(g_GfxBackend)->CompleteScene();
}
}

void CtrGameLoop::ResetClock()
{
    simulationClock.Reset(SDL_GetPerformanceCounter(), SDL_GetPerformanceFrequency());
    ++clockGeneration;
}

RenderResult CtrGameLoop::Render(GameWindow &window)
{
    TouhouCtr::Profiler::Scope frameTiming(TouhouCtr::Profiler::Metric::Frame);
    if (static_cast<CtrRenderer *>(g_GfxBackend)->TakeResume())
        ResetClock();
    if (!window.lastActiveAppValue)
    {
        ResetClock();
        return RENDER_RESULT_KEEP_RUNNING;
    }
    if (!clockGeneration)
        ResetClock();
    simulationClock.Advance(SDL_GetPerformanceCounter());
    // Calculate before drawing so fresh input reaches the current display.
    // The fixed 60 Hz clock still controls simulation and replay timing.
    const unsigned generation = clockGeneration;
    {
        TouhouCtr::Profiler::Scope updateTiming(TouhouCtr::Profiler::Metric::Update);
        const bool catchUp = CtrSettings::Enabled(CtrSettings::Toggle::CatchUp) && GameplayActive();
        TouhouCtr::FrameSteps steps;
        const auto consumeTick = [catchUp](bool) { return simulationClock.ConsumeStep(catchUp); };
        while (steps.Next(catchUp, CtrReplayFlow::PlaybackSteps(), consumeTick))
        {
            g_Supervisor.framerateMultiplier = 1.0f;
            g_Supervisor.effectiveFramerateMultiplier = 1.0f;
            g_Supervisor.viewport.x = 0;
            g_Supervisor.viewport.y = 0;
            g_Supervisor.viewport.width = GAME_WINDOW_WIDTH;
            g_Supervisor.viewport.height = GAME_WINDOW_HEIGHT;
            g_AnmManager->SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
            g_Supervisor.viewport.Set();
            const int result = g_Chain.RunCalcChain();
            TouhouCtr::Profiler::Count(TouhouCtr::Profiler::Counter::UpdateSteps);
            {
                TouhouCtr::Profiler::Scope audioTiming(TouhouCtr::Profiler::Metric::Audio);
                g_SoundPlayer.PlaySounds();
            }
            if (result == 0)
                return RENDER_RESULT_EXIT_SUCCESS;
            if (result == -1)
                return RENDER_RESULT_EXIT_ERROR;
            // Stop queued updates when loading establishes a new scene.
            // The new scene has not been drawn yet. Keep the previous completed
            // display intact until the next render.
            if (generation != clockGeneration)
                return RENDER_RESULT_KEEP_RUNNING;
            if (catchUp && !GameplayActive())
                break;
        }
    }
    static GameState lastMenuState = STATE_STARTUP;
    static unsigned menuFrames = 0;
    const auto state = g_Supervisor.wantedState == SUPERVISOR_STATE_MAINMENU ? g_MainMenu.gameState : STATE_STARTUP;
    if (lastMenuState != state)
    {
        lastMenuState = state;
        menuFrames = 0;
    }
    const bool title = state == STATE_PRE_INPUT || state == STATE_MAIN_MENU;
    const bool trace = title && menuFrames < 2 && TouhouCtr::Log::Startup.Enabled();
    if (trace)
        TouhouCtr::Log::Startup("%s draw %u beginning, %lu KiB linear free",
                                state == STATE_PRE_INPUT ? "Title" : "Main menu", menuFrames + 1,
                                static_cast<unsigned long>(linearSpaceFree() / 1024));
    DrawFrame();
    if (trace)
        TouhouCtr::Log::Startup("Menu draw complete, presenting");
    window.curFrame = 0;
    {
        TouhouCtr::Profiler::Scope presentTiming(TouhouCtr::Profiler::Metric::Present);
        GameWindow::Present();
        if (trace)
            TouhouCtr::Log::Startup("Menu present returned");
        if (title && ++menuFrames == 60)
            TouhouCtr::Log::Startup("%s active after 60 frames, cursor %d",
                                    state == STATE_PRE_INPUT ? "Title" : "Main menu", int(g_MainMenu.cursor));
    }
    return RENDER_RESULT_KEEP_RUNNING;
}
