#pragma once
#include <citro3d.h>

struct AnmRawEntry;
struct AnmLoadedSprite;

namespace CtrGraphics
{
void PadBulletAtlas(C3D_Tex &texture, const AnmRawEntry &sheet, AnmLoadedSprite *sprites, bool reuse);
}
