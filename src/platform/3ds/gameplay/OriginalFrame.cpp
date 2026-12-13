#include "platform/3ds/gameplay/OriginalFrame.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "animation/AnmManager.hpp"
namespace
{
// The 640x480 frame at OG scale, in a render-target texture (Citro3D attaches only VRAM textures).
constexpr int CacheWidth = 320, CacheHeight = 240;
constexpr int TextureWidth = 512, TextureHeight = 256;
// Gui::DrawGameScene's tile layout in 640x480 coordinates.
constexpr float TileSize = 32, EdgeHeight = 16;
constexpr float RightBlockLeft = 416, RightBlockRight = 640, FieldLeft = 32, FieldRight = 416;
constexpr float BottomEdgeTop = 464;

C3D_Tex texture{};
C3D_RenderTarget *target = nullptr;
bool textureReady = false, cached = false;
const AnmLoadedSprite *sprites[3] = {};

void DrawTile(const AnmLoadedSprite &sprite, float x, float y)
{
    auto *gpu = static_cast<CtrRenderer *>(g_GfxBackend)
                    ->TextureImage(g_AnmManager->textures[sprite.sourceFileIndex].handle);
    if (!gpu)
        return;
    const Tex3DS_SubTexture sub{u16(sprite.widthPx), u16(sprite.heightPx), sprite.uvStart.x, 1 - sprite.uvStart.y,
                                sprite.uvEnd.x,      1 - sprite.uvEnd.y};
    constexpr float scale = CtrLayout::OriginalScale;
    C2D_DrawImageAt({gpu, &sub}, x * scale, y * scale, 0, nullptr, scale, scale);
}

void Build()
{
    const auto &[tile, topEdge, bottomEdge] = sprites;
    C2D_TargetClear(target, 0);
    C2D_SceneBegin(target);
    for (float y = 0; y < BottomEdgeTop; y += TileSize)
    {
        DrawTile(*tile, 0, y);
        for (float x = RightBlockLeft; x < RightBlockRight; x += TileSize)
            DrawTile(*tile, x, y);
    }
    for (float x = FieldLeft; x < FieldRight; x += TileSize)
    {
        DrawTile(*topEdge, x, 0);
        DrawTile(*bottomEdge, x, BottomEdgeTop);
    }
    cached = true;
}
} // namespace
bool CtrOriginalFrame::Initialize()
{
    if (!C3D_TexInitVRAM(&texture, TextureWidth, TextureHeight, GPU_RGBA8))
        return false;
    textureReady = true;
    C3D_TexSetFilter(&texture, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&texture, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    target = C3D_RenderTargetCreateFromTex(&texture, GPU_TEXFACE_2D, 0, -1);
    return target != nullptr;
}
void CtrOriginalFrame::Shutdown()
{
    if (target)
        C3D_RenderTargetDelete(target);
    target = nullptr;
    if (textureReady)
        C3D_TexDelete(&texture);
    textureReady = cached = false;
}
void CtrOriginalFrame::Invalidate()
{
    cached = false;
}
void CtrOriginalFrame::Capture(const AnmLoadedSprite *tile, const AnmLoadedSprite *topEdge,
                               const AnmLoadedSprite *bottomEdge)
{
    sprites[0] = tile;
    sprites[1] = topEdge;
    sprites[2] = bottomEdge;
}
void CtrOriginalFrame::Draw(C3D_RenderTarget *top)
{
    if (!target || !sprites[0] || !sprites[1] || !sprites[2])
        return;
    if (!cached)
        Build();
    // Citro2D renders y-down over the whole target, so the cache keeps the usual texture orientation.
    const Tex3DS_SubTexture sub{CacheWidth, CacheHeight, 0, 1, float(CacheWidth) / TextureWidth,
                                1 - float(CacheHeight) / TextureHeight};
    C2D_SceneBegin(top);
    C2D_DrawImageAt({&texture, &sub}, CtrLayout::OriginalFrameLeft, 0, 0);
}
