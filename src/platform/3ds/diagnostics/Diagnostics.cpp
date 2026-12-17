#include "platform/3ds/diagnostics/Diagnostics.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "core/Supervisor.hpp"
#include "gameplay/GameManager.hpp"
#include "gameplay/BulletManager.hpp"
#include "gameplay/EnemyManager.hpp"
#include "gameplay/Player.hpp"

namespace
{
constexpr const char *UpdateNames[] = {
    "supervisor", "ascii",   "menu",    "ending", "game",    "replay_demo_low", "stage",  "player",          "unused",
    "enemy",      "effects", "bullets", "gui",    "records", "screen_effect",   "replay", "replay_demo_high"};
constexpr const char *DrawNames[] = {"menu",    "ending",      "game",       "stage_high", "stage_low",    "player_low",
                                     "enemy",   "player_high", "effects",    "bullets",    "popups",       "gui",
                                     "records", "replay",      "supervisor", "ascii",      "screen_effect"};
constexpr const char *SectionNames[] = {
    "compose_background", "compose_scene", "compose_hud",   "compose_menu",  "compose_overlays", "compose_flush",
    "items_update",       "bullets_update", "lasers_update", "lasers_draw",  "items_draw",       "bullets_draw",
    "enemy_timeline",     "enemy_move",     "enemy_scripts", "enemy_anm",    "sfx_mix"};
static_assert(std::size(SectionNames) == size_t(CtrDiagnostics::Section::Count));
void Describe(TouhouCtr::Profiler::ReportText &text)
{
    const bool playing = g_Supervisor.wantedState == SUPERVISOR_STATE_GAMEMANAGER ||
                         g_Supervisor.wantedState == SUPERVISOR_STATE_GAMEMANAGER_REINIT;
    text.Append(" scene=%d stage=%d difficulty=%d screen=%s graphics=%s replay=%d bullets=%d bomb=%d spell=%d "
                "capturing=%d",
                int(g_Supervisor.wantedState), playing ? int(g_GameManager.currentStage) : 0,
                int(g_GameManager.difficulty), CtrSettings::ScreenModeName(CtrSettings::Mode()),
                CtrSettings::Retexture() ? "retexture" : "original", playing && g_GameManager.isInReplay,
                playing ? int(g_BulletManager.bulletCount) : 0, playing && g_Player.bombInfo.isInUse,
                playing ? int(g_EnemyManager.spellcardInfo.idx) : -1,
                playing && g_EnemyManager.spellcardInfo.isCapturing);
}
void PassChanged()
{
    if (g_GfxBackend)
        static_cast<CtrRenderer *>(g_GfxBackend)->KickPassDraws();
}
} // namespace

void CtrDiagnostics::Initialize()
{
    TouhouCtr::Log::Initialize("sdmc:/3ds/th06");
    TouhouCtr::Profiler::Configure({"TH06", "sdmc:/3ds/th06", UpdateNames, std::size(UpdateNames), DrawNames,
                                    std::size(DrawNames), Describe, PassChanged, SectionNames,
                                    std::size(SectionNames)});
}
void CtrDiagnostics::SetPerformanceLog(bool enabled)
{
    TouhouCtr::Profiler::SetEnabled(enabled || TouhouCtr::Log::ProfilerRequested());
}
void CtrDiagnostics::Shutdown()
{
    TouhouCtr::Profiler::Shutdown();
    TouhouCtr::Log::Shutdown();
}
