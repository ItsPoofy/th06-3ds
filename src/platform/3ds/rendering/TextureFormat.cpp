#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/rendering/TextureFormat.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "core/GameWindow.hpp"
#include <touhou_ctr/TextureFile.hpp>
#include <touhou_ctr/TiledTexture.hpp>
#include <cstring>
#include <vector>
#include <utility>

C3D_Tex CtrTexture::Take(C3D_Tex &texture)
{
    // Prismriver keeps a pointer to the texture descriptor until its batch is submitted.
    CtrNative::ScreenBatch::Flush();
    return std::exchange(texture, {});
}
void CtrTexture::Retire(C3D_Tex &texture)
{
    C3D_Tex taken = Take(texture);
    if (g_GfxBackend)
        static_cast<CtrRenderer *>(g_GfxBackend)->RetireTexture(taken);
    else
        C3D_TexDelete(&taken);
}

void CtrTexture::Synchronize()
{
    if (g_GfxBackend)
        static_cast<CtrRenderer *>(g_GfxBackend)->SynchronizeAssets();
}

void CtrTexture::WritePixel(C3D_Tex &texture, unsigned x, unsigned y, u8 red, u8 green, u8 blue, u8 alpha)
{
    auto *pixel = static_cast<u8 *>(texture.data) + TouhouCtr::TexelOffset(x, y, texture.width) * TouhouCtr::BytesPerPixel(texture.fmt);
    u16 packed;
    switch (texture.fmt)
    {
    case GPU_RGBA8:
        pixel[0] = alpha;
        pixel[1] = blue;
        pixel[2] = green;
        pixel[3] = red;
        return;
    case GPU_RGB8:
        pixel[0] = blue;
        pixel[1] = green;
        pixel[2] = red;
        return;
    case GPU_RGBA5551:
        packed = (red >> 3) << 11 | (green >> 3) << 6 | (blue >> 3) << 1 | (alpha >= 128);
        break;
    case GPU_RGB565:
        packed = (red >> 3) << 11 | (green >> 2) << 5 | (blue >> 3);
        break;
    case GPU_RGBA4:
        packed = (red >> 4) << 12 | (green >> 4) << 8 | (blue >> 4) << 4 | (alpha >> 4);
        break;
    default:
        return;
    }
    std::memcpy(pixel, &packed, sizeof(packed));
}
