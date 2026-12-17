#pragma once
#include <touhou_ctr/ScreenTypes.hpp>
#include "platform/3ds/rendering/SpriteVertex.hpp"
#include <touhou_ctr/ScreenBatch.hpp>

namespace CtrPracticeReturn
{
bool Initialize();
void Shutdown();
void ReleaseAssets();
void Update();
void Draw(C3D_RenderTarget *top, C3D_RenderTarget *bottom);
void DrawTransition(C3D_RenderTarget *top, C3D_RenderTarget *bottom);
}
