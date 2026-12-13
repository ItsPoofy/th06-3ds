#include "platform/3ds/rendering/TextureFormat.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "core/GameWindow.hpp"
#include "platform/3ds/rendering/TiledTexture.hpp"
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>
#include <utility>

namespace
{
std::vector<C3D_Tex> retiredTextures;
}
C3D_Tex CtrTexture::Take(C3D_Tex &texture)
{
    // Citro2D keeps a pointer to the texture descriptor until its batch is submitted.
    C2D_Flush();
    return std::exchange(texture, {});
}
void CtrTexture::Retire(C3D_Tex &texture)
{
    retiredTextures.push_back(Take(texture));
}
void CtrTexture::CollectRetired()
{
    for (auto &texture : retiredTextures)
        C3D_TexDelete(&texture);
    retiredTextures.clear();
}

unsigned CtrTexture::BytesPerPixel(GPU_TEXCOLOR format)
{
    switch (format)
    {
    case GPU_RGBA8:
        return 4;
    case GPU_RGB8:
        return 3;
    case GPU_RGBA5551:
    case GPU_RGB565:
    case GPU_RGBA4:
        return 2;
    default:
        return 0;
    }
}

void CtrTexture::Synchronize()
{
    if (g_GfxBackend)
        static_cast<CtrRenderer *>(g_GfxBackend)->SynchronizeAssets();
}

bool CtrTexture::Load(const char *path, C3D_Tex &texture, u32 &width, u32 &height)
{
    using File = std::unique_ptr<FILE, decltype(&fclose)>;
    File file(fopen(path, "rb"), fclose);
    if (!file)
        return false;
    Header header{};
    if (fread(&header, sizeof(header), 1, file.get()) != 1 || header.magic != Magic)
        return false;
    const auto validSize = [](u32 size) { return size >= 8 && size <= 1024 && !(size & (size - 1)); };
    if (!validSize(header.paddedWidth) || !validSize(header.paddedHeight) || !header.width || !header.height ||
        header.width > header.paddedWidth || header.height > header.paddedHeight || header.format > GPU_RGBA4 ||
        header.maxLevel > u32(C3D_TexCalcMaxLevel(header.paddedWidth, header.paddedHeight)))
        return false;
    const auto format = static_cast<GPU_TEXCOLOR>(header.format);
    const u32 baseSize = header.paddedWidth * header.paddedHeight * BytesPerPixel(format);
    const u32 bytes = C3D_TexCalcTotalSize(baseSize, header.maxLevel);
    if (fseek(file.get(), 0, SEEK_END) || ftell(file.get()) != long(sizeof(Header) + bytes) ||
        fseek(file.get(), sizeof(Header), SEEK_SET))
        return false;
    // Older packs may contain mip tails. Only level zero is uploaded.
    const C3D_TexInitParams params{u16(header.paddedWidth), u16(header.paddedHeight), 0, format, GPU_TEX_2D, false};
    if (!C3D_TexInitWithParams(&texture, nullptr, params))
        return false;
    if (fread(texture.data, 1, baseSize, file.get()) != baseSize)
    {
        C3D_TexDelete(&texture);
        texture = {};
        return false;
    }
    C3D_TexSetFilter(&texture, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    C3D_TexFlush(&texture);
    width = header.width;
    height = header.height;
    return true;
}

void CtrTexture::WritePixel(C3D_Tex &texture, unsigned x, unsigned y, u8 red, u8 green, u8 blue, u8 alpha)
{
    auto *pixel = static_cast<u8 *>(texture.data) + TexelOffset(x, y, texture.width) * BytesPerPixel(texture.fmt);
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
