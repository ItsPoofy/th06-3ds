#pragma once
#include <cmath>

namespace CtrSceneResolution
{
inline constexpr float TopScreenScale = 240.f / 448.f;
inline constexpr int UiLeft = 384;
inline int Pixel(float coordinate, float scale)
{
    return int(std::lround(coordinate * scale));
}
inline int SamplePixel(int coordinate, float scale)
{
    return int(std::floor((coordinate + .5f) * scale));
}
struct Rectangle
{
    int left, bottom, width, height;
};
struct Axis
{
    int origin, extent;
    float clipScale, clipOffset;
};
inline Axis RasterizeAxis(int origin, int extent, float scale)
{
    const int rasterOrigin = Pixel(origin, scale), rasterExtent = Pixel(extent, scale);
    const float clipScale = extent * scale / rasterExtent;
    const float clipOffset = 2 * (origin * scale - rasterOrigin) / rasterExtent + clipScale - 1;
    return {rasterOrigin, rasterExtent, clipScale, clipOffset};
}
inline Rectangle Playfield(float scale)
{
    return {Pixel(32, scale), Pixel(16, scale), Pixel(384, scale), Pixel(448, scale)};
}
} // namespace CtrSceneResolution
