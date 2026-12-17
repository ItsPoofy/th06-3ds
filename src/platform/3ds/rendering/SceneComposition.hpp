#pragma once
#include <touhou_ctr/ScreenTypes.hpp>
#include "platform/3ds/rendering/SpriteVertex.hpp"
#include <touhou_ctr/SpritePipeline.hpp>
class CtrMenuLayer;
namespace CtrSceneComposition
{
void AfterSubmit(bool gameplay);
// uiLayer is false when the scene's UI layer is known to be transparent.
void Draw(C3D_Tex &scene, CtrMenuLayer &menuLayer, C3D_RenderTarget *top, C3D_RenderTarget *bottom,
          bool gameplayLayout, bool uiLayer);
}
