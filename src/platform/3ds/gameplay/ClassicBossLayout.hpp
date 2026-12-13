#pragma once
#include <algorithm>

namespace CtrClassicBossLayout
{
// TH07 Gui::DrawStageElements (0x42c577), front.anm script 11 and text.anm scripts 4/5.
namespace Pc
{
inline constexpr float BarLeft = 64, BarTop = 19, BarWidth = 320, BarHeight = 4;
inline constexpr float NameTop = 26, TimerLeft = 384, MarkerWidth = 26;
inline constexpr float TitleLeft = 96, TitleCenter = 40;
inline constexpr float BonusLeft = 248, BonusRight = 333, HistoryLeft = 336, HistoryRight = 404;
}
inline constexpr float BarLeft = 88, BarTop = 22, BarHeight = 6, TimerGap = 12;
inline constexpr float NameLeft = 32, NameTop = 34, NameScale = 1, TimerTop = 16;
inline constexpr float BossRight = 416, PlayerLeft = 56, PlayerBottom = 436;
inline constexpr float TitleTop = 34, TitleBandWidth = 255, TitleGap = 6;
inline constexpr float InfoScale = 1, BonusLeft = 180, BonusRight = 304, HistoryLeft = 312, HistoryRight = 416;
// Ink widths in the port's boss-spell-hud atlas, before scaling.
inline constexpr float NameInk[11] = {111, 124, 49, 73, 42, 100, 70, 161, 106, 120, 121};
inline float TitleLeft(int name)
{
    return std::max(BossRight - TitleBandWidth, NameLeft + NameInk[std::clamp(name, 0, 10)] * NameScale + TitleGap);
}
inline float TimerLeft(float scale)
{
    return BossRight - 30 * scale;
}
inline float BarWidth(float timerScale)
{
    return TimerLeft(timerScale) - TimerGap - BarLeft;
}
inline float MarkerLeft(int index, int count, bool pc = false)
{
    return 35 + index * (pc ? Pc::MarkerWidth : 45.f) / count;
}
inline float MarkerRight(int index, int count, bool pc = false)
{
    const int gap = (count <= 5 ? 3 : 2) - (pc ? 1 : 0);
    return 35 + (index + 1) * (pc ? Pc::MarkerWidth : 45.f) / count - gap;
}
inline float SpellFraction(bool active, int threshold, int maxLife)
{
    return active ? 1.f : std::clamp(float(threshold) / std::max(1, maxLife), 0.f, 1.f);
}
}
