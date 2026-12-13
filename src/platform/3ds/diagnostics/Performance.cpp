#include "platform/3ds/diagnostics/Performance.hpp"
#include "platform/3ds/diagnostics/LogWriter.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "core/Supervisor.hpp"
#include "gameplay/GameManager.hpp"
#include "gameplay/BulletManager.hpp"
#include "gameplay/EnemyManager.hpp"
#include "gameplay/Player.hpp"
#include <3ds.h>
#include <citro3d.h>
#include <algorithm>
#include <array>
#include <cstdarg>
#include <cstdio>
#include <cstring>

namespace
{
using namespace CtrPerformance;
constexpr u64 ReportTicks = 2ULL * SYSCLOCK_ARM11;
struct Cost
{
    u64 total = 0, maximum = 0;
    unsigned calls = 0;
    void Add(u64 ticks)
    {
        total += ticks;
        maximum = std::max(maximum, ticks);
        calls++;
    }
};
std::array<Cost, size_t(Metric::Count)> costs;
std::array<std::array<Cost, 17>, 2> callbacks;
std::array<unsigned, size_t(Counter::Count)> counters{};
u64 windowStart = 0, lastFrame = 0;
bool requested = false;
double gpuTotal = 0, gpuMaximum = 0;
unsigned gpuSamples = 0;
constexpr const char *MetricNames[] = {"frame",   "interval", "update",   "draw", "present",
                                       "compose", "gpu_wait", "readback", "audio"};
constexpr const char *UpdateNames[] = {
    "supervisor", "ascii",   "menu",    "ending", "game",    "replay_demo_low", "stage",  "player",          "unused",
    "enemy",      "effects", "bullets", "gui",    "records", "screen_effect",   "replay", "replay_demo_high"};
constexpr const char *DrawNames[] = {"menu",    "ending",      "game",       "stage_high", "stage_low",    "player_low",
                                     "enemy",   "player_high", "effects",    "bullets",    "popups",       "gui",
                                     "records", "replay",      "supervisor", "ascii",      "screen_effect"};
struct ReportText
{
    char bytes[8192];
    size_t size = 0;
    void Append(const char *format, ...)
    {
        va_list arguments;
        va_start(arguments, format);
        const int length = vsnprintf(bytes + size, sizeof(bytes) - size, format, arguments);
        va_end(arguments);
        if (length > 0)
            size += std::min(size_t(length), sizeof(bytes) - size - 1);
    }
};
double Milliseconds(u64 ticks)
{
    return double(ticks) * 1000 / SYSCLOCK_ARM11;
}
void ResetWindow(u64 now)
{
    costs = {};
    callbacks = {};
    counters = {};
    gpuTotal = gpuMaximum = 0;
    gpuSamples = 0;
    windowStart = now;
}
void Report(u64 now)
{
    const auto frames = costs[size_t(Metric::Frame)].calls;
    if (!frames)
        return;
    const bool playing = g_Supervisor.wantedState == SUPERVISOR_STATE_GAMEMANAGER ||
                         g_Supervisor.wantedState == SUPERVISOR_STATE_GAMEMANAGER_REINIT;
    const double seconds = double(now - windowStart) / SYSCLOCK_ARM11;
    ReportText text;
    text.Append(
        "window seconds=%.3f frames=%u presented=%u updates=%u fps=%.2f scene=%d stage=%d difficulty=%d screen=%s "
        "graphics=%s replay=%d bullets=%d bomb=%d spell=%d capturing=%d linear_free_kib=%lu dropped=%u\n",
        seconds, frames, counters[size_t(Counter::SubmittedFrames)], counters[size_t(Counter::UpdateSteps)],
        seconds > 0 ? counters[size_t(Counter::SubmittedFrames)] / seconds : 0, int(g_Supervisor.wantedState),
        playing ? int(g_GameManager.currentStage) : 0, int(g_GameManager.difficulty),
        CtrSettings::ScreenModeName(CtrSettings::Mode()),
        CtrSettings::Retexture() ? "retexture" : "original", playing && g_GameManager.isInReplay,
        playing ? int(g_BulletManager.bulletCount) : 0, playing && g_Player.bombInfo.isInUse,
        playing ? int(g_EnemyManager.spellcardInfo.idx) : -1, playing && g_EnemyManager.spellcardInfo.isCapturing,
        static_cast<unsigned long>(linearSpaceFree() / 1024), CtrLogWriter::Dropped());
    text.Append("cpu avg_ms_per_frame/max_call_ms");
    for (size_t index = 0; index < costs.size(); index++)
    {
        const auto &cost = costs[index];
        const unsigned divisor = index == size_t(Metric::Interval) ? cost.calls : frames;
        text.Append(" %s=%.3f/%.3f", MetricNames[index], divisor ? Milliseconds(cost.total) / divisor : 0,
                    Milliseconds(cost.maximum));
    }
    text.Append("\n");
    for (size_t phase = 0; phase < callbacks.size(); phase++)
    {
        text.Append("%s avg_ms_per_frame/max_call_ms", phase == 0 ? "update_callbacks" : "draw_callbacks");
        for (size_t index = 0; index < callbacks[phase].size(); index++)
        {
            const auto &cost = callbacks[phase][index];
            if (cost.calls)
                text.Append(" %s=%.3f/%.3f", phase == 0 ? UpdateNames[index] : DrawNames[index],
                            Milliseconds(cost.total) / frames, Milliseconds(cost.maximum));
        }
        text.Append("\n");
    }
    text.Append("gpu last_completed_avg_ms=%.3f max_ms=%.3f samples=%u draws_per_frame=%.1f vertices_per_frame=%.1f "
                "binds_per_frame=%.1f\n\n",
                gpuSamples ? gpuTotal / gpuSamples : 0, gpuMaximum, gpuSamples,
                double(counters[size_t(Counter::DrawCalls)]) / frames,
                double(counters[size_t(Counter::Vertices)]) / frames,
                double(counters[size_t(Counter::TextureBinds)]) / frames);
    CtrLogWriter::Write(text.bytes, text.size);
    ResetWindow(now);
}
}
bool CtrPerformance::Enabled()
{
    return requested && CtrLogWriter::Accepting();
}
bool CtrPerformance::Failed()
{
    return CtrLogWriter::Failed();
}
bool CtrPerformance::SetEnabled(bool value)
{
    if (value == requested && !Failed())
        return true;
    if (!value && Enabled())
        Report(svcGetSystemTick());
    requested = false;
    lastFrame = 0;
    if (!CtrLogWriter::SetEnabled(value))
        return false;
    requested = value;
    if (value)
    {
        ResetWindow(svcGetSystemTick());
        constexpr char header[] = "=== TH06 performance " __DATE__ " " __TIME__ " ===\n"
                                  "Times are milliseconds. CPU scopes overlap: do not add parent and child times. GPU "
                                  "samples describe the last completed command list; GPU wait includes frame pacing. "
                                  "Draw counters cover engine geometry, not Citro2D composition.\n";
        CtrLogWriter::Write(header, sizeof(header) - 1);
    }
    return true;
}
void CtrPerformance::Shutdown()
{
    SetEnabled(false);
    CtrLogWriter::Shutdown();
}
CtrPerformance::Scope::Scope(Metric value) : metric(value), started(Enabled() ? svcGetSystemTick() : 0)
{
    if (started && metric == Metric::Frame)
    {
        if (lastFrame)
            costs[size_t(Metric::Interval)].Add(started - lastFrame);
        lastFrame = started;
    }
}
CtrPerformance::Scope::~Scope()
{
    if (!started || !Enabled())
        return;
    const u64 now = svcGetSystemTick();
    costs[size_t(metric)].Add(now - started);
    if (metric == Metric::Frame && now - windowStart >= ReportTicks)
        Report(now);
}
CtrPerformance::CallbackScope::CallbackScope(Phase value, int index)
    : phase(value), priority(index), started(Enabled() ? svcGetSystemTick() : 0)
{
}
CtrPerformance::CallbackScope::~CallbackScope()
{
    if (started && Enabled() && priority >= 0 && priority < 17)
        callbacks[size_t(phase)][priority].Add(svcGetSystemTick() - started);
}
bool CtrPerformance::BeginGpuFrame(u8 flags)
{
    Scope wait(Metric::GpuWait);
    const bool begun = C3D_FrameBegin(flags);
    if (begun && Enabled())
    {
        const double milliseconds = C3D_GetDrawingTime();
        gpuTotal += milliseconds;
        gpuMaximum = std::max(gpuMaximum, milliseconds);
        gpuSamples++;
    }
    return begun;
}
void CtrPerformance::Count(Counter counter, unsigned amount)
{
    if (Enabled())
        counters[size_t(counter)] += amount;
}
