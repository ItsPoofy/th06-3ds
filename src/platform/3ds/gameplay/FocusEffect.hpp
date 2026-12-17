#pragma once
#include <touhou_ctr/ScreenTypes.hpp>
#include "platform/3ds/rendering/SpriteVertex.hpp"
#include <touhou_ctr/SpritePipeline.hpp>
namespace CtrFocusEffect
{
void BeginStage();
void Update();
void Draw(C3D_RenderTarget *top, C3D_RenderTarget *bottom);
// The seal draws over the finished scene, so a fade square drawn above the
// playfield this frame must cover it too.
void Veil(unsigned color);
void Shutdown();
}
