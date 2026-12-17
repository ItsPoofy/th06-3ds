#pragma once
#include <touhou_ctr/ScreenTypes.hpp>
#include "platform/3ds/rendering/SpriteVertex.hpp"
#include <touhou_ctr/ScreenBatch.hpp>
namespace CtrNative
{
using ScreenBatch = TouhouCtr::ScreenBatch<CtrGraphics::SpriteVertex, false>;
inline void DrawImage(TouhouCtr::ScreenImage image, float x, float y, unsigned color = 0xffffffff,
                      float sx = 1, float sy = 1, bool additive = false)
{
    if (additive)
        ScreenBatch::Flush();
    if (ScreenBatch::Image(image, x, y, color, sx, sy) && additive)
        ScreenBatch::Composite(true, false);
}
inline void DrawTextGradient(TouhouCtr::ScreenImage image, float x, float y, unsigned color, float faceTop, float faceBottom,
                             float sx = 1, float sy = 1)
{
    // Share the normal glyph's antialiasing and opacity. Only its face tint
    // changes; three adjacent quads retain a pure-white upper highlight.
    const auto &source = *image.subtex;
    const float start = faceTop + (faceBottom - faceTop) * .18f;
    const float cuts[] = {0, start, faceBottom, float(source.height)};
    const unsigned white = (color & 0xff000000) | 0xffffff;
    for (int i = 0; i < 3; i++)
    {
        Tex3DS_SubTexture sub = source;
        sub.height = u16(cuts[i + 1] - cuts[i]);
        if (!sub.height)
            continue;
        sub.top = source.top + (source.bottom - source.top) * cuts[i] / source.height;
        sub.bottom = source.top + (source.bottom - source.top) * cuts[i + 1] / source.height;
        const unsigned topColor = i == 2 ? color : white;
        const unsigned bottomColor = i == 0 ? white : color;
        const float top = y + cuts[i] * sy;
        const float scale = sy * (cuts[i + 1] - cuts[i]) / sub.height;
        ScreenBatch::GradientImage({image.tex, &sub}, x, top, topColor, bottomColor, sx, scale);
    }
}
inline void DrawImageRotated(TouhouCtr::ScreenImage image, float centerX, float centerY, float angle, unsigned color, float sx = 1,
                             float sy = 1, bool subtractAlpha = false, bool additive = false)
{
    if (additive || subtractAlpha)
        ScreenBatch::Flush();
    if (additive)
    {
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE, GPU_ONE, GPU_ONE);
        ScreenBatch::Rotated(image, centerX, centerY, angle, color | 0xffffff, sx, sy);
        ScreenBatch::Flush();
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE,
                       GPU_ONE_MINUS_SRC_ALPHA);
    }
    else if (ScreenBatch::Rotated(image, centerX, centerY, angle, color, sx, sy) && subtractAlpha)
        ScreenBatch::Composite(false, true);
}
}
