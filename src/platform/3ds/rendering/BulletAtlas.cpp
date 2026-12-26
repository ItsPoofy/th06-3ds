#include "platform/3ds/rendering/BulletAtlas.hpp"
#include "animation/AnmManager.hpp"
#include "animation/AnmIdx.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/rendering/TextureFormat.hpp"
#include <touhou_ctr/TextureFile.hpp>
#include <touhou_ctr/TiledTexture.hpp>
#include <touhou_ctr/VramTexture.hpp>
#include <algorithm>
#include <cstring>

namespace
{
// Both original bullet sheets fit in a double-width texture with a one-texel
// border around each frame. Keep logical sizes for transforms and collisions.
constexpr unsigned SourceSize = 256;
constexpr unsigned AtlasWidth = SourceSize * 2;
constexpr int FrameBorder = 1;

struct AtlasPosition
{
    unsigned x;
    unsigned y;
};

struct Shelf
{
    unsigned x = 0;
    unsigned y = 0;
    unsigned height = 0;

    bool Reserve(unsigned width, unsigned rows, AtlasPosition &position)
    {
        const unsigned paddedWidth = width + 2 * FrameBorder;
        if (x + paddedWidth > AtlasWidth)
        {
            x = 0;
            y += height;
            height = 0;
        }
        height = std::max(height, rows + 2 * FrameBorder);
        if (y + height > SourceSize)
            return false;

        position = {x, y};
        x += paddedWidth;
        return true;
    }
};

void CopyFrame(const C3D_Tex &source, C3D_Tex &atlas, const AnmLoadedSprite &sprite, const AtlasPosition &position)
{
    const unsigned bytes = TouhouCtr::BytesPerPixel(source.fmt);
    const int width = int(sprite.widthPx);
    const int height = int(sprite.heightPx);
    for (int row = -FrameBorder; row <= height; ++row)
    {
        const unsigned y = int(sprite.startPixelInclusive.y) + std::clamp(row, 0, height - 1);
        for (int column = -FrameBorder; column <= width; ++column)
        {
            const unsigned x = int(sprite.startPixelInclusive.x) + std::clamp(column, 0, width - 1);
            const auto from = TouhouCtr::TexelOffset(x, y, SourceSize);
            const auto to = TouhouCtr::TexelOffset(position.x + (column + FrameBorder),
                                                 position.y + (row + FrameBorder), AtlasWidth);
            std::memcpy(static_cast<u8 *>(atlas.data) + to * bytes, static_cast<const u8 *>(source.data) + from * bytes,
                        bytes);
        }
    }
}
}

void CtrGraphics::PadBulletAtlas(C3D_Tex &texture, const AnmRawEntry &sheet, AnmLoadedSprite *sprites, bool reuse)
{
    // Retry keeps the GPU texture but recreates the sprite descriptors.
    if (sheet.width != SourceSize || sheet.height != SourceSize || texture.height != SourceSize ||
        texture.width != (reuse ? AtlasWidth : SourceSize) || !TouhouCtr::BytesPerPixel(texture.fmt))
        return;

    const auto frameAt = [&](int index) -> AnmLoadedSprite & {
        const auto *data = reinterpret_cast<const u8 *>(&sheet) + sheet.spriteOffsets[index];
        return sprites[reinterpret_cast<const AnmRawSprite *>(data)->id];
    };

    // Validate the entire layout before replacing any UVs. If the sheet is
    // unsupported or linear allocation fails, retain the inset source UVs.
    Shelf layout;
    AtlasPosition position{};
    for (int i = 0; i < sheet.numSprites; ++i)
    {
        const auto &frame = frameAt(i);
        if (frame.startPixelInclusive.x < 0 || frame.startPixelInclusive.y < 0 || frame.widthPx < 1 ||
            frame.heightPx < 1 || frame.endPixelInclusive.x > SourceSize || frame.endPixelInclusive.y > SourceSize ||
            !layout.Reserve(unsigned(frame.widthPx), unsigned(frame.heightPx), position))
            return;
    }

    C3D_Tex atlas{};
    if (!reuse && !C3D_TexInit(&atlas, AtlasWidth, SourceSize, texture.fmt))
        return;

    Shelf shelf;
    for (int i = 0; i < sheet.numSprites; ++i)
    {
        auto &frame = frameAt(i);
        // The validation pass already proved that the same reservations fit.
        shelf.Reserve(unsigned(frame.widthPx), unsigned(frame.heightPx), position);
        if (!reuse)
            CopyFrame(texture, atlas, frame, position);
        const float x = position.x + FrameBorder;
        const float y = position.y + FrameBorder;
        frame.uvStart = {x / AtlasWidth, y / SourceSize};
        frame.uvEnd = {(x + frame.widthPx) / AtlasWidth, (y + frame.heightPx) / SourceSize};
    }
    if (!reuse)
    {
        C3D_TexSetFilter(&atlas, GPU_LINEAR, GPU_LINEAR);
        C3D_TexSetWrap(&atlas, GPU_REPEAT, GPU_REPEAT);
        C3D_TexFlush(&atlas);
        C3D_TexDelete(&texture);
        texture = atlas;
    }
}
void CtrGraphics::PromoteHotTextures(TouhouCtr::FrameLifecycle &frames)
{
    if (!g_AnmManager)
        return;
    auto &renderer = *static_cast<CtrRenderer *>(g_GfxBackend);
    // Give the two bullet atlases first choice of VRAM.
    for (const int file : {ANM_FILE_BULLET3, ANM_FILE_BULLET4})
        if (auto *texture = renderer.TextureImage(g_AnmManager->textures[file].handle))
            TouhouCtr::MoveTextureToVram(frames, *texture);
    for (const int file : {ANM_FILE_ASCII, ANM_FILE_STAGEBG, ANM_FILE_PLAYER})
        if (auto *texture = renderer.TextureImage(g_AnmManager->textures[file].handle))
            TouhouCtr::MoveTextureToVram(frames, *texture, 16 * 1024);
}
