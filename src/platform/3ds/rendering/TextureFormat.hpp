#pragma once
#include <citro3d.h>

namespace CtrTexture
{
struct Header
{
    u32 magic;
    u32 width;
    u32 height;
    u32 paddedWidth;
    u32 paddedHeight;
    u32 format;
    u32 maxLevel;
};
static_assert(sizeof(Header) == 28);
constexpr u32 Magic = 0x324e5854; // TXN2
unsigned BytesPerPixel(GPU_TEXCOLOR format);
bool Load(const char *path, C3D_Tex &texture, u32 &width, u32 &height);
void Synchronize();
C3D_Tex Take(C3D_Tex &texture);
void Retire(C3D_Tex &texture);
void CollectRetired();
void WritePixel(C3D_Tex &texture, unsigned x, unsigned y, u8 red, u8 green, u8 blue, u8 alpha);
} // namespace CtrTexture
