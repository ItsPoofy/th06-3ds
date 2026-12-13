#pragma once
#include <citro2d.h>
class CtrMenuLayer;
namespace CtrSceneComposition
{
void AfterSubmit(bool gameplay);
void Draw(C3D_Tex &scene, CtrMenuLayer &menuLayer, C3D_RenderTarget *top, C3D_RenderTarget *bottom,
          bool gameplayLayout);
}
