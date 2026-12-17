#pragma once
#include <citro3d.h>

namespace CtrTexture
{
void Synchronize();
C3D_Tex Take(C3D_Tex &texture);
void Retire(C3D_Tex &texture);
void WritePixel(C3D_Tex &texture, unsigned x, unsigned y, u8 red, u8 green, u8 blue, u8 alpha);
} // namespace CtrTexture
