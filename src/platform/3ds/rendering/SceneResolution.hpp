#pragma once
#include <cmath>
#include <touhou_ctr/SceneRaster.hpp>

namespace CtrSceneResolution
{
inline constexpr float TopScreenScale = 240.f / 448.f;
inline constexpr int UiLeft = 384;
inline int SamplePixel(int coordinate, float scale)
{
    return int(std::floor((coordinate + .5f) * scale));
}
struct Rectangle
{
    int left, bottom, width, height;
};
inline Rectangle Playfield(float scale)
{
    using TouhouCtr::Pixel;
    return {Pixel(32, scale), Pixel(16, scale), Pixel(384, scale), Pixel(448, scale)};
}
} // namespace CtrSceneResolution
