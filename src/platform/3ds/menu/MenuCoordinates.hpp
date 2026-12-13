#pragma once
namespace CtrMenuCoordinates
{
inline constexpr float ScreenPerLayer = 0.5f;
inline constexpr float ToScreen(float layerPixels)
{
    return layerPixels * ScreenPerLayer;
}
inline constexpr float ToLayer(float screenPixels)
{
    return screenPixels / ScreenPerLayer;
}
} // namespace CtrMenuCoordinates
