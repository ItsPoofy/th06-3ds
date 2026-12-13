#pragma once
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include "platform/3ds/rendering/SceneResolution.hpp"
namespace CtrLayout
{
inline constexpr float NameCardHeight = 64.f;
// OG mode shows the 640x480 PC frame at half scale between two 40-pixel bars.
inline constexpr float OriginalScale = .5f;
inline constexpr float OriginalFrameLeft = (400.f - 640.f * OriginalScale) * .5f;
inline constexpr float OriginalBarWidth = OriginalFrameLeft;
inline bool Single()
{
    return CtrSettings::Mode() == CtrSettings::ScreenMode::TopOnly;
}
inline bool Original()
{
    return CtrSettings::Mode() == CtrSettings::ScreenMode::Original;
}
inline bool Split()
{
    return CtrSettings::Mode() == CtrSettings::ScreenMode::Split;
}
// Top Only and OG render the world at top-screen resolution; Split renders it at 640x480.
inline bool NativeWorld()
{
    return !Split();
}
inline float WorldScale()
{
    return Original() ? OriginalScale : CtrSceneResolution::TopScreenScale;
}
inline float Scale()
{
    return Split() ? 5.f / 6.f : WorldScale();
}
inline float Left(bool top = true)
{
    if (Original())
        return OriginalFrameLeft + 32.f * OriginalScale;
    return ((top ? 400.f : 320.f) - 384.f * Scale()) * .5f;
}
inline float Offset()
{
    if (Split())
        return CtrDisplay::PlayfieldOffset();
    return Original() ? 16.f * OriginalScale : 0.f;
}
}
