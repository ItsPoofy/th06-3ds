#pragma once
#include <touhou_ctr/Log.hpp>
#include <touhou_ctr/Profiler.hpp>

namespace CtrDiagnostics
{
// CPU sections in performance.log. Keep SectionNames in Diagnostics.cpp in this order.
enum class Section : unsigned
{
    ComposeBackground,
    ComposeScene,
    ComposeHud,
    ComposeMenu,
    ComposeOverlays,
    ComposeFlush,
    ItemsUpdate,
    BulletsUpdate,
    LasersUpdate,
    LasersDraw,
    ItemsDraw,
    BulletsDraw,
    EnemyTimeline,
    EnemyMove,
    EnemyScripts,
    EnemyAnimation,
    SfxMix,
    Count
};
// Opens debug.log and prepares the profiler. The game folder must exist.
void Initialize();
// The Performance Log option, or "perf" in logging.cfg, enables the profiler.
void SetPerformanceLog(bool enabled);
void Shutdown();
} // namespace CtrDiagnostics
