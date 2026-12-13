#pragma once
#include "platform/3ds/rendering/NativeImage.hpp"
#include <cmath>
namespace CtrMenuCaption
{
inline constexpr float Scale = 1;
inline constexpr unsigned Active = 0xffe0a0, Idle = 0x968282;
inline void Draw(C2D_Image image, float x, float y, float inkCenterY, bool active, unsigned alpha)
{
    const unsigned tint = active ? Active : Idle;
    CtrNative::DrawImage(image, std::round(x), std::round(y + 5.5f - inkCenterY),
                         C2D_Color32(tint >> 16, (tint >> 8) & 255, tint & 255, alpha), Scale, Scale);
}
inline void Rule(float left, float top, float labelWidth, float right, unsigned alpha)
{
    const float start = left + labelWidth + 6;
    if (right > start)
        C2D_DrawRectSolid(start, top + 5, 0, right - start, 1, C2D_Color32(120, 60, 60, alpha));
}
}
