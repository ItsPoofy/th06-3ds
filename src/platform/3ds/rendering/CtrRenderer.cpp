#include "platform/3ds/rendering/NativeImage.hpp"
#include <bunbunmaru.hpp>
#include "platform/3ds/diagnostics/Diagnostics.hpp"
#include "platform/3ds/rendering/SceneComposition.hpp"
#include "platform/3ds/rendering/SceneResolution.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/rendering/TextureFormat.hpp"
#include <touhou_ctr/TextureFile.hpp>
#include <touhou_ctr/TiledTexture.hpp>
#include "platform/3ds/menu/MenuCanvas.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/rendering/BulletAtlas.hpp"
#include <touhou_ctr/ScreenTarget.hpp>
#include "animation/AnmManager.hpp"
#include "platform/3ds/system/Runtime.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/gameplay/BossHealthBar.hpp"
#include "platform/3ds/gameplay/BossSpellHud.hpp"
#include "platform/3ds/gameplay/ClassicBossHud.hpp"
#include "platform/3ds/gameplay/SpellTitleDecoration.hpp"
#include "core/Supervisor.hpp"
#include "platform/3ds/system/AssetPath.hpp"
#include <touhou_ctr/sprite_shader.hpp>
#include <touhou_ctr/ScreenTypes.hpp>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <utility>

namespace
{
using TouhouCtr::TexelOffset;
ZunMatrix ComposeTransform(const ZunMatrix &left, const ZunMatrix &right)
{
    static constexpr float identity[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}};
    if (std::memcmp(right.m, identity, sizeof(identity)) != 0)
        return left * right;

    // Sprite passes frequently use identity model and view matrices. The full
    // dot product starts at +0, so normalize negative zero in the same way.
    ZunMatrix result;
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
        {
            if (!std::isfinite(left.m[i][j]))
                return left * right;
            result.m[i][j] = 0.f + left.m[i][j];
        }
    return result;
}

u32 ABGR(ZunColor c)
{
    return (c & 0xff00ff00) | ((c & 255) << 16) | ((c >> 16) & 255);
}

} // namespace
GfxInterface *CtrRenderer::Init()
{
    auto *r = new CtrRenderer;
    if (!r->Start())
    {
        delete r;
        return nullptr;
    }
    return r;
}
bool CtrRenderer::Start()
{
    TouhouCtr::Log::Startup("Renderer: gfxInit");
    gfxInitDefault();
    if (!C3D_Init(2 * 1024 * 1024))
    {
        TouhouCtr::Log::Error("Renderer: C3D_Init failed");
        return false;
    }
    TouhouCtr::Log::Startup("Renderer: C3D ready");
    started = true;
    frames.Attach(pipeline.state);
    top = TouhouCtr::stereo.Initialize(256);
    bottom = TouhouCtr::CreateScreenTarget(GFX_BOTTOM);
    if (!C3D_TexInitVRAM(&scene, 1024, 512, GPU_RGBA8))
    {
        TouhouCtr::Log::Error("Renderer: scene texture failed");
        return false;
    }
    TouhouCtr::Log::Startup("Renderer: texture ready");
    C3D_TexSetFilter(&scene, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&scene, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    // The PC game renders with a 16-bit depth buffer.
    sceneTarget = C3D_RenderTargetCreateFromTex(&scene, GPU_TEXFACE_2D, 0, GPU_RB_DEPTH16);
    if (!sceneTarget || !top || !bottom)
    {
        TouhouCtr::Log::Error("Renderer: target failed");
        return false;
    }
    TouhouCtr::Log::Startup("Renderer: targets ready");
    if (!pipeline.Initialize(touhou_ctr_sprite_shader, sizeof(touhou_ctr_sprite_shader), MaxVertices, 4096 * 4))
    {
        TouhouCtr::Log::Error("Renderer: sprite pipeline failed");
        return false;
    }
    clipUniform = pipeline.ClipLocation();
    textureUniform = pipeline.TextureLocation();
    if (!menuLayer.Initialize())
    {
        TouhouCtr::Log::Error("Renderer: menu layer failed");
        return false;
    }
    if (!CtrPresentation::Initialize())
    {
        TouhouCtr::Log::Error("Renderer: UI assets failed");
        return false;
    }
    if (!CtrBossHealthBar::Initialize(*this))
    {
        TouhouCtr::Log::Error("Renderer: boss bar texture failed");
        return false;
    }
    CtrBossSpellHud::Initialize(*this);
    CtrSpellTitleDecoration::Initialize(*this);
    modelViewDirty = clipProductDirty = true;
    for (auto &m : matrices)
        m.Identity();
    BeginFrame();
    TouhouCtr::Log::Startup("Renderer initialized");
    return true;
}
CtrRenderer::~CtrRenderer()
{
    PrepareForExit();
    CtrBossHealthBar::Shutdown(*this);
    CtrBossSpellHud::Shutdown(*this);
    CtrClassicBossHud::Shutdown(*this);
    CtrSpellTitleDecoration::Shutdown(*this);
    textures.clear();
    Bunbunmaru::Shutdown();
    CtrPresentation::Shutdown();
    menuLayer.Shutdown();
    pipeline.Shutdown();
    if (sceneTarget)
        C3D_RenderTargetDelete(sceneTarget);
    if (scene.data)
        C3D_TexDelete(&scene);
    TouhouCtr::stereo.Shutdown();
    if (bottom)
        C3D_RenderTargetDelete(bottom);
    if (started)
    {
        C3D_Fini();
    }
    gfxExit();
}
void CtrRenderer::BeginFrame()
{
    if (frames.IsOpen())
        return;
    {
        TouhouCtr::Profiler::Scope wait(TouhouCtr::Profiler::Metric::GpuWait);
        if (!frames.Pace())
            return;
    }
    if (!frames.Begin())
        return;
    TouhouCtr::stereo.Begin(CtrLayout::Split());
    if (promoteTextures)
    {
        promoteTextures = false;
        CtrGraphics::PromoteHotTextures(frames);
    }
    sceneComplete = false;
    drawingGameplayUi = false;
    gameplayUiCleared = false;
    RefreshSceneScale();
    menuLayer.Reset();
    pipeline.ResetArena();
    sceneFill = {};
    C3D_FrameDrawOn(sceneTarget);
    ApplyState();
}
void CtrRenderer::ApplyState()
{
    // Screen composition, target changes and resumed frames invalidate all cached bindings.
    pipeline.Bind();
    viewportDirty = true;
    clipMatrixDirty = textureMatrixDirty = true;
    C3D_DepthMap(true, -1, 0);
    C3D_AlphaTest(true, GPU_GEQUAL, 4);
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_TexBind(0, nullptr);
}
void CtrRenderer::ToggleVertexAttribute(u8 a, bool on)
{
    if (a & VERTEX_ATTR_TEX_COORD)
        attributes[0] = on;
    if (a & VERTEX_ATTR_DIFFUSE)
        attributes[1] = on;
}
void CtrRenderer::SetAttributePointer(VertexAttributeArrays a, std::size_t stride, void *p)
{
    pointers[a] = p;
    strides[a] = stride;
}
void CtrRenderer::GetViewport(u32 *v)
{
    // Engine RHW vertices remain in 640x480 coordinates on the native layer.
    // Report the logical viewport so inverseViewportMatrix does not scale twice.
    for (int i = 0; i < 4; i++)
        v[i] = viewport[i] * (drawingMenuLayer ? 2 : 1);
}
void CtrRenderer::RefreshSceneScale()
{
    sceneScale = gameplayLayout && !drawingMenuLayer && !drawingGameplayUi && CtrLayout::NativeWorld()
                     ? CtrLayout::WorldScale()
                     : 1.f;
    scenePixel = 1 / sceneScale;
}
void CtrRenderer::DrawClearRectangle(int x, int y, int width, int height, u32 color)
{
    auto *clear = ReserveSpriteVertices(4);
    if (!clear)
        return;
    ApplyState();
    C3D_SetViewport(x, y, width, height);
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    C3D_AlphaTest(false, GPU_ALWAYS, 0);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
    for (int row = 0; row < 4; row++)
        C3D_FVUnifSet(GPU_VERTEX_SHADER, clipUniform + row, row == 0, row == 1, row == 2, row == 3);
    auto *environment = C3D_GetTexEnv(0);
    C3D_TexEnvSrc(environment, C3D_Both, GPU_PRIMARY_COLOR);
    C3D_TexEnvFunc(environment, C3D_Both, GPU_REPLACE);
    for (int i = 0; i < 4; i++)
        clear[i] = {ZunVec3(i & 1 ? 1.f : -1.f, i & 2 ? 1.f : -1.f, 0), ZunVec2(0, 0), color};
    pipeline.quads.Draw(unsigned(clear - pipeline.Arena()), 1);
    ApplyState();
}
void CtrRenderer::BeginGameplayUi()
{
    if (!gameplayLayout || !CtrLayout::NativeWorld() || drawingGameplayUi)
        return;
    g_AnmManager->FlushVertexBuffer();
    if (!gameplayUiCleared)
    {
        DrawClearRectangle(CtrSceneResolution::UiLeft, 0, 640, 512, 0);
        uiLayerBlank = true;
    }
    drawingGameplayUi = true;
    RefreshSceneScale();
    ApplyState();
}
void CtrRenderer::SetViewport(i32 x, i32 y, i32 w, i32 h)
{
    if (drawingMenuLayer)
    {
        x /= 2;
        y /= 2;
        w /= 2;
        h /= 2;
    }
    else if (CtrMenuCanvas::FullWidth() && x == 0 && w == 640 && h == 480)
        w = CtrMenuCanvas::Width;
    const u32 nextX = u32(x);
    const u32 nextY = u32(y);
    const u32 nextWidth = u32(w);
    const u32 nextHeight = u32(h);
    if (viewport[0] == nextX && viewport[1] == nextY && viewport[2] == nextWidth && viewport[3] == nextHeight)
        return;
    viewport[0] = nextX;
    viewport[1] = nextY;
    viewport[2] = nextWidth;
    viewport[3] = nextHeight;
    viewportDirty = true;
    // Refresh the projection when switching logical viewport widths.
    if (g_AnmManager && g_AnmManager->projectionMode == PROJECTION_MODE_ORTHOGRAPHIC)
        g_AnmManager->SetTransformMatrix(MATRIX_PROJECTION, inverseViewportMatrix());
}
void CtrRenderer::SetClearColor(f32 r, f32 g, f32 b, f32 a)
{
    // RGBA8 framebuffer memory is A,B,G,R, matching tiled texture memory.
    clearColor = (u32(r * 255) << 24) | (u32(g * 255) << 16) | (u32(b * 255) << 8) | u32(a * 255);
}
void CtrRenderer::FinishTextureReads()
{
    if (!frames.CanRender())
        return;
    if (!frames.IsOpen())
    {
        BeginFrame();
        return;
    }
    if (!frames.HasRetired() && !pipeline.Used() && !frames.Queued())
        return;
    frames.Submit();
    if (!frames.Begin())
        return;
    pipeline.ResetArena();
    if (drawingMenuLayer)
        menuLayer.Begin(false);
    else
        C3D_FrameDrawOn(sceneTarget);
    ApplyState();
}
void CtrRenderer::SynchronizeAssets()
{
    if (!frames.CanRender())
        return;
    if (sceneComplete)
        SwapBuffers();
    if (!frames.IsOpen())
    {
        BeginFrame();
        return;
    }
    // FrameBegin drains GPU reads before an atlas is freed.
    CtrNative::ScreenBatch::Flush();
    frames.Submit();
    if (!frames.Begin())
        return;
    pipeline.ResetArena();
    if (drawingMenuLayer)
        menuLayer.Begin(false);
    else
        C3D_FrameDrawOn(sceneTarget);
    ApplyState();
}
void CtrRenderer::UpdateTextRows(i32 y, i32 width, i32 height, const u8 *rgba)
{
    if (!bound || !bound->ready || !rgba || width <= 0 || height <= 0 || y < 0)
        return;
    auto &texture = bound->gpu;
    if (width > texture.width || height > texture.height - y)
        return;
    // The submitted frame may still read these rows. Between frames, wait for the GPU
    // only: opening the next frame here would also wait for VBlank mid-update.
    if (frames.IsOpen())
        FinishTextureReads();
    else if (frames.CanRender())
        gxCmdQueueWait(&__C3D_Context, -1);
    if (texture.fmt == GPU_RGBA8)
    {
        TouhouCtr::WriteRgba8Rect(texture, 0, y, width, height, rgba);
        return;
    }
    for (int row = 0; row < height; row++)
        for (int x = 0; x < width; x++)
            UploadPixel(*bound, x, y + row, rgba + (row * width + x) * 4, PIXEL_RGBA, PIXEL_UNSIGNED_BYTE);
    TouhouCtr::FlushTextureRows(texture, y, height, TouhouCtr::BytesPerPixel(texture.fmt));
}
GfxTextureHandle CtrRenderer::LoadPreparedTexture(const char *path, u32 &width, u32 &height)
{
    // Present the captured scene before asset loading replaces its textures.
    if (sceneComplete)
        SwapBuffers();
    const auto filename = CtrAssets::PackedPath("textures", (std::string(path) + ".bin").c_str());
    FinishTextureReads();
    const auto handle = CreateTexture();
    auto &texture = *textures[handle.id];
    TouhouCtr::Log::Texture("load %s", filename.c_str());
    if (!TouhouCtr::LoadTextureFile(filename.c_str(), texture.gpu, width, height))
    {
        textures[handle.id].reset();
        TouhouCtr::Log::Error("Invalid prepared texture: %s", filename.c_str());
        return {};
    }
    texture.ready = true;
    C3D_TexSetWrap(&texture.gpu, GPU_REPEAT, GPU_REPEAT);
    return handle;
}
void CtrRenderer::ApplyFog()
{
    const bool enabled = !(g_Supervisor.cfg.opts & (1 << GCOS_DONT_USE_FOG));
    pipeline.state.SetFog(enabled);
    if (!enabled)
        return;
    if (fogDirty)
    {
        fogTables.Bind(matrices[MATRIX_PROJECTION].m, depthNear, depthFar, fogNear, fogFar);
        fogDirty = false;
    }
    pipeline.state.SetFogColor(ABGR(fogColor) & 0xffffff);
}
bool CtrRenderer::SceneHoldsFill(u32 bits, u32 depth) const
{
    if (bits & ~sceneFill.bits)
        return false;
    if ((bits & CLEAR_COLOR_BUFFER) && sceneFill.color != clearColor)
        return false;
    return !(bits & CLEAR_DEPTH_BUFFER) || sceneFill.depth == depth;
}
void CtrRenderer::Clear(u32 bits)
{
    if (!frames.IsOpen())
        BeginFrame();
    if (!frames.IsOpen())
        return;
    const u32 depth = u32(std::clamp(clearDepth, 0.0f, 1.0f) * 0xffffff);
    if (SceneHoldsFill(bits, depth))
        return;
    // libctru retains GX entries until FrameBegin. Reserve room for draws and transfers.
    if (frames.Queued() >= 16)
        FinishTextureReads();
    // Submit pending draws before GX memory fills can overtake them.
    if (pipeline.Used())
        SplitSegment();
    const bool clearNativeWorld = gameplayLayout && CtrLayout::NativeWorld() && !drawingGameplayUi && !pipeline.Used() &&
                                  !frames.Queued() && (bits & CLEAR_COLOR_BUFFER);
    const u32 fill = clearNativeWorld ? 0 : clearColor;
    C3D_RenderTargetClear(sceneTarget, (C3D_ClearBits)bits, fill, depth);
    if (auto *other = TouhouCtr::stereo.World(); other && gameplayLayout && !drawingGameplayUi)
    {
        C3D_RenderTargetClear(other, (C3D_ClearBits)bits, clearColor, depth);
        frames.NoteEntry();
    }
    frames.NoteEntry();
    if (bits & CLEAR_COLOR_BUFFER)
        uiLayerBlank = !fill;
    if (bits & CLEAR_COLOR_BUFFER)
        gameplayUiCleared = clearNativeWorld;
    if (clearNativeWorld)
    {
        const auto scale = CtrLayout::WorldScale();
        const u32 color =
            (clearColor >> 24) | ((clearColor >> 8) & 0xff00) | ((clearColor << 8) & 0xff0000) | (clearColor << 24);
        DrawClearRectangle(0, 0, TouhouCtr::Pixel(640, scale), TouhouCtr::Pixel(480, scale), color);
    }
    if (bits & CLEAR_COLOR_BUFFER)
        sceneFill.color = clearColor;
    if (bits & CLEAR_DEPTH_BUFFER)
        sceneFill.depth = depth;
    sceneFill.bits |= bits;
}
GfxTextureHandle CtrRenderer::CreateTexture()
{
    for (u32 i = 1; i < textures.size(); i++)
        if (!textures[i])
        {
            textures[i] = std::make_unique<Texture>();
            return {i};
        }
    textures.push_back(std::make_unique<Texture>());
    return {u32(textures.size() - 1)};
}
void CtrRenderer::BindTexture(GfxTextureHandle h)
{
    bound = (h.id < textures.size()) ? textures[h.id].get() : nullptr;
}
void CtrRenderer::DeleteTexture(GfxTextureHandle h)
{
    if (!h.id || h.id >= textures.size() || !textures[h.id])
        return;
    if (bound == textures[h.id].get())
        bound = nullptr;
    // The GPU may still be reading a temporary surface after Draw returns.
    if (textures[h.id]->ready)
        frames.Retire(textures[h.id]->gpu);
    textures[h.id]->ready = false;
    textures[h.id].reset();
}
void CtrRenderer::SetTextureFilter()
{
    if (bound && bound->ready)
    {
        C3D_TexSetFilter(&bound->gpu, GPU_LINEAR, GPU_LINEAR);
        pipeline.state.InvalidateTexture();
    }
}
void CtrRenderer::UploadPixel(Texture &tex, int x, int y, const u8 *p, PixelFormat f, PixelDataType t)
{
    u8 r = 0, g = 0, b = 0, a = 255;
    if (p && t == PIXEL_UNSIGNED_BYTE)
    {
        r = p[0];
        g = p[1];
        b = p[2];
        if (f == PIXEL_RGBA)
            a = p[3];
    }
    else if (p)
    {
        u16 v;
        std::memcpy(&v, p, 2);
        if (t == PIXEL_UNSIGNED_SHORT_5_6_5)
        {
            r = ((v >> 11) & 31) * 255 / 31;
            g = ((v >> 5) & 63) * 255 / 63;
            b = (v & 31) * 255 / 31;
        }
        else if (t == PIXEL_UNSIGNED_SHORT_5_5_5_1)
        {
            r = ((v >> 11) & 31) * 255 / 31;
            g = ((v >> 6) & 31) * 255 / 31;
            b = ((v >> 1) & 31) * 255 / 31;
            a = (v & 1) * 255;
        }
        else
        {
            r = ((v >> 12) & 15) * 17;
            g = ((v >> 8) & 15) * 17;
            b = ((v >> 4) & 15) * 17;
            a = (v & 15) * 17;
        }
    }
    CtrTexture::WritePixel(tex.gpu, x, y, r, g, b, a);
}
void CtrRenderer::SetTextureImage(u32 w, u32 h, PixelFormat f, PixelDataType t, const void *data)
{
    if (!bound)
    {
        error = true;
        return;
    }
    // Flush before replacing a texture referenced by already submitted geometry.
    if (bound->ready)
    {
        frames.Retire(bound->gpu);
        bound->ready = false;
    }
    FinishTextureReads();
    GPU_TEXCOLOR format = GPU_RGBA8;
    if (t == PIXEL_UNSIGNED_SHORT_5_6_5)
        format = GPU_RGB565;
    else if (t == PIXEL_UNSIGNED_SHORT_5_5_5_1)
        format = GPU_RGBA5551;
    else if (t == PIXEL_UNSIGNED_SHORT_4_4_4_4)
        format = GPU_RGBA4;
    else if (f == PIXEL_RGB)
        format = GPU_RGB8;
    if (!C3D_TexInit(&bound->gpu, std::max<u32>(8, BitCeil(w)), std::max<u32>(8, BitCeil(h)), format))
    {
        error = true;
        return;
    }
    bound->ready = true;
    TouhouCtr::Log::Texture("create %lux%lu as %ux%u format %d, %lu KiB, %lu KiB linear free", w, h, bound->gpu.width,
                            bound->gpu.height, int(format), static_cast<unsigned long>(bound->gpu.size / 1024),
                            static_cast<unsigned long>(linearSpaceFree() / 1024));
    std::memset(bound->gpu.data, 0, bound->gpu.size);
    C3D_TexSetWrap(&bound->gpu, GPU_REPEAT, GPU_REPEAT);
    C3D_TexSetFilter(&bound->gpu, GPU_LINEAR, GPU_LINEAR);
    const u32 bytes = t == PIXEL_UNSIGNED_BYTE ? (f == PIXEL_RGB ? 3 : 4) : 2;
    if (data)
        for (u32 y = 0; y < h; y++)
            for (u32 x = 0; x < w; x++)
                UploadPixel(*bound, x, y, (const u8 *)data + (y * w + x) * bytes, f, t);
    C3D_TexFlush(&bound->gpu);
}
void CtrRenderer::SetTextureSubImage(i32 x, i32 y, i32 w, i32 h, const void *data)
{
    if (!bound || !bound->ready || !data)
        return;
    FinishTextureReads();
    for (int j = 0; j < h; j++)
        for (int i = 0; i < w; i++)
            if (x + i >= 0 && y + j >= 0 && x + i < bound->gpu.width && y + j < bound->gpu.height)
                UploadPixel(*bound, x + i, y + j, (const u8 *)data + (j * w + i) * 3, PIXEL_RGB, PIXEL_UNSIGNED_BYTE);
    const int first = std::max<int>(y, 0);
    const auto end = std::min<long long>(static_cast<long long>(y) + h, bound->gpu.height);
    if (first < end)
        TouhouCtr::FlushTextureRows(bound->gpu, first, unsigned(end - first), TouhouCtr::BytesPerPixel(bound->gpu.fmt));
}
void CtrRenderer::ReadPixels(i32 x, i32 y, i32 w, i32 h, const void *p)
{
    TouhouCtr::Profiler::Scope timing(TouhouCtr::Profiler::Metric::Readback);
    if (!frames.CanRender())
        return;
    // Finish submitted rendering so bomb snapshots contain this frame's scene.
    frames.Submit();
    // FrameBegin waits for the submitted GPU queue, unlike FrameSync (VBlank only).
    if (!frames.Begin())
        return;
    pipeline.ResetArena();
    GSPGPU_InvalidateDataCache(scene.data, scene.size);
    auto *dst = (u8 *)p;
    const int sceneWidth = CtrMenuCanvas::FullWidth() ? CtrMenuCanvas::Width : 640;
    const bool nativeWorld = gameplayLayout && CtrLayout::NativeWorld();
    const float scale = nativeWorld ? CtrLayout::WorldScale() : 1.f;
    std::vector<u32> columns(std::max<i32>(0, w));
    for (int i = 0; i < w; i++)
        if (x + i >= 0 && x + i < sceneWidth)
            columns[i] = TexelOffset(CtrSceneResolution::SamplePixel(x + i, scale), 0, scene.width);
    for (int j = 0; j < h; j++)
    {
        // ReadPixels uses bottom-left coordinates; framebuffer memory stores rows from the top.
        const int sourceY = scene.height - 1 - CtrSceneResolution::SamplePixel(y + j, scale);
        const u32 row = y + j >= 0 && y + j < 480 ? TexelOffset(0, sourceY, scene.width) : 0;
        for (int i = 0; i < w; i++)
        {
            u8 *d = dst + (j * w + i) * 4;
            if (x + i < 0 || y + j < 0 || x + i >= sceneWidth || y + j >= 480)
            {
                std::memset(d, 0, 4);
                continue;
            }
            const auto *texels = static_cast<const u32 *>(scene.data);
            u32 pixel = TouhouCtr::TexelToRgba(texels[columns[i] + row]);
            if (nativeWorld && drawingGameplayUi)
                pixel = TouhouCtr::CompositeOverlay(
                    pixel,
                    texels[TexelOffset(CtrSceneResolution::UiLeft + x + i, scene.height - 1 - (y + j), scene.width)]);
            std::memcpy(d, &pixel, sizeof(pixel));
        }
    }
    C3D_FrameDrawOn(sceneTarget);
    ApplyState();
}
void CtrRenderer::Draw(PrimitiveType type, i32 first, i32 count)
{
    DrawVertices(type, first, count, false);
}
void CtrRenderer::DrawSpriteQuads(i32 count)
{
    DrawVertices(PRIM_TRIANGLES, 0, count * 4, true);
}
void CtrRenderer::DrawVertices(PrimitiveType type, i32 first, i32 count, bool quads)
{
    if (!frames.IsOpen())
        BeginFrame();
    if (!frames.IsOpen())
        return;
    if (count < 3 || !pointers[VERTEX_ARRAY_POSITION])
        return;
    const bool vertexColors = attributes[1] && pointers[2];
    const auto address = reinterpret_cast<std::uintptr_t>(pointers[0]);
    const auto base = reinterpret_cast<std::uintptr_t>(pipeline.Arena());
    const auto offset = address - base;
    const bool inArena =
        address >= base && offset % sizeof(Vertex) == 0 && offset / sizeof(Vertex) + count <= pipeline.Used();
    const auto *source = reinterpret_cast<const Vertex *>(pointers[0]);
    // Reserved sprite batches remain intact even if an immediate draw follows.
    const bool direct = inArena && first == 0 && vertexColors && attributes[0] && pointers[1] == &source->textureUV &&
                        pointers[2] == &source->diffuse && strides[0] == sizeof(Vertex) &&
                        strides[1] == sizeof(Vertex) && strides[2] == sizeof(Vertex);
    Vertex *out = direct ? nullptr : pipeline.Reserve(u32(count));
    if (!direct && !out)
    {
        error = true;
        return;
    }
    const bool viewportChanged = viewportDirty || appliedSceneScale != sceneScale;
    if (viewportChanged)
    {
        rasterX = TouhouCtr::RasterizeAxis(viewport[0], viewport[2], sceneScale);
        rasterY = TouhouCtr::RasterizeAxis(viewport[1], viewport[3], sceneScale);
        if (drawingGameplayUi && !drawingMenuLayer)
            rasterX.origin += CtrSceneResolution::UiLeft;
    }
    if (clipMatrixDirty || viewportChanged)
    {
        if (modelViewDirty)
        {
            modelView = ComposeTransform(matrices[MATRIX_VIEW], matrices[MATRIX_MODEL]);
            modelViewDirty = false;
        }
        if (clipProductDirty)
        {
            clipMatrix = ComposeTransform(matrices[MATRIX_PROJECTION], modelView);
            clipProductDirty = false;
        }
        const float bias = stageDepthBias;
        pipeline.SetClip(clipMatrix.m, rasterX, rasterY, sceneScale != 1.f,
                         [bias](float z, float w) { return (z - w) * .5f + bias * w; });
        clipMatrixDirty = false;
    }
    if (textureMatrixDirty)
    {
        const auto &m = matrices[MATRIX_TEXTURE];
        C3D_FVUnifSet(GPU_VERTEX_SHADER, textureUniform, m.m[0][0], m.m[1][0], m.m[2][0], m.m[3][0]);
        C3D_FVUnifSet(GPU_VERTEX_SHADER, textureUniform + 1, -m.m[0][1], -m.m[1][1], -m.m[2][1], 1 - m.m[3][1]);
        textureMatrixDirty = false;
    }
    // Submit packed colors directly, preserving the engine's RGB channel order.
    const u32 rgba = (factor & 0xff00ff00u) | ((factor & 255) << 16) | ((factor >> 16) & 255);
    if (!direct)
        for (int n = 0; n < count; n++)
        {
            const int i = first + n;
            std::memcpy(&out[n].position.x, static_cast<u8 *>(pointers[0]) + strides[0] * i, 3 * sizeof(float));
            if (attributes[0] && pointers[1])
                std::memcpy(&out[n].textureUV.x, static_cast<u8 *>(pointers[1]) + strides[1] * i, 2 * sizeof(float));
            else
            {
                out[n].textureUV.x = out[n].textureUV.y = 0;
            }
            if (vertexColors)
                std::memcpy(&out[n].diffuse, static_cast<u8 *>(pointers[2]) + strides[2] * i, sizeof(u32));
            else
                out[n].diffuse = rgba;
        }
    ApplyFog();
    // Keep GL's 0=near, 1=far depth convention after clipping.
    if (viewportChanged)
    {
        pipeline.state.SetViewport(rasterX.origin, rasterY.origin, rasterX.extent, rasterY.extent);
        pipeline.state.SetScissor(rasterX.origin, rasterY.origin, rasterX.origin + rasterX.extent,
                         rasterY.origin + rasterY.extent);
        appliedSceneScale = sceneScale;
        viewportDirty = false;
    }
    pipeline.state.SetDepthMap(depthFar - depthNear, depthFar);
    pipeline.state.SetDepthTest(drawingMenuLayer ? false : depthTest, depthFunc == DEPTH_FUNC_ALWAYS ? GPU_ALWAYS : GPU_LEQUAL,
                       !drawingMenuLayer && depthMask ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
    pipeline.state.SetBlend(GPU_SRC_ALPHA, blend == BLEND_ONE ? GPU_ONE : GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE,
                   GPU_ONE_MINUS_SRC_ALPHA);
    const bool textured = attributes[0] && bound && bound->ready;
    const GPU_TEVSRC combinerSource = textured ? GPU_TEXTURE0 : GPU_PRIMARY_COLOR;
    pipeline.state.SetCombiner({combinerSource, GPU_PRIMARY_COLOR, combinerSource, GPU_PRIMARY_COLOR,
                       !textured || colorOps[0] == COLOR_OP_REPLACE ? GPU_REPLACE
                       : colorOps[0] == COLOR_OP_ADD                ? GPU_ADD
                                                                    : GPU_MODULATE,
                       !textured || colorOps[1] == COLOR_OP_REPLACE ? GPU_REPLACE : GPU_MODULATE, 0xffffffff});
    TouhouCtr::Profiler::CountDraw(unsigned(count), pipeline.state.SetTexture(textured ? &bound->gpu : nullptr));
    const unsigned firstVertex = direct ? u32(offset / sizeof(Vertex)) : unsigned(out - pipeline.Arena());
    auto submit = [&] {
        if (quads)
            pipeline.quads.Draw(firstVertex, unsigned(count) / 4);
        else
            pipeline.quads.DrawArrays(type == PRIM_TRIANGLES ? GPU_TRIANGLES : GPU_TRIANGLE_STRIP, firstVertex, count);
    };
    if (gameplayLayout && !drawingGameplayUi && !drawingMenuLayer)
        TouhouCtr::stereo.Submit(sceneTarget, clipUniform, stageGeometry ? 100.f : 0.f,
                                 viewport[2] * CtrLayout::Scale() * .5f, submit,
                                 rasterX.origin, rasterY.origin, rasterX.extent, rasterY.extent);
    else
        submit();
    if (!drawingMenuLayer)
    {
        sceneFill = {};
        // Native world geometry stays left of the UI layer.
        if (drawingGameplayUi || sceneScale == 1.f)
            uiLayerBlank = false;
    }
    frames.NoteDraw();
    if (g_Supervisor.wantedState != SUPERVISOR_STATE_INIT && frames.ShouldKick())
        KickRecorded();
}
void CtrRenderer::KickRecorded()
{
    if (gameplayLayout)
        frames.StartRecorded(pipeline);
}
void CtrRenderer::KickPassDraws()
{
    // While profiling, each draw callback's geometry is its own command list.
    if (frames.IsOpen() && frames.HasUnstartedDraws() && frames.Queued() < 14)
        KickRecorded();
}
void CtrRenderer::CompleteScene()
{
    sceneComplete = true;
    // The GPU renders the finished scene while the CPU composes the screens.
    if (g_Supervisor.wantedState != SUPERVISOR_STATE_INIT && frames.ShouldKickBeforeComposition())
        KickRecorded();
}
void CtrRenderer::SplitSegment()
{
    if (frames.Queued() >= 16)
        FinishTextureReads();
    // Keep menu draws and clears ordered on the dormant queue until presentation.
    if (gameplayLayout || frames.Kicked())
        frames.StartRecorded(pipeline, true);
    else
    {
        C3D_FrameSplit(GX_CMDLIST_FLUSH);
        frames.NoteSplit();
    }
}
void CtrRenderer::SwapBuffers()
{
    if (!frames.IsOpen() || !sceneComplete || !frames.CanRender())
        return;
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_DepthMap(true, -1, 0);
    {
        // Composition only: a pending swap's VBlank wait counts under GpuWait.
        TouhouCtr::Profiler::Scope timing(TouhouCtr::Profiler::Metric::Compose);
        CtrNative::ScreenBatch screen(pipeline);
        CtrSceneComposition::Draw(scene, menuLayer, top, bottom, gameplayLayout, !uiLayerBlank);
        TouhouCtr::Profiler::SectionScope flushTiming(CtrDiagnostics::Section::ComposeFlush);
        CtrNative::ScreenBatch::Flush();
    }
    bool submitted;
    {
        TouhouCtr::Profiler::Scope wait(TouhouCtr::Profiler::Metric::GpuWait);
        if (!gameplayLayout && (gspIsPresentPending(GSP_SCREEN_TOP) || gspIsPresentPending(GSP_SCREEN_BOTTOM)))
            C3D_FrameSync();
        submitted = frames.SubmitDisplay(pipeline);
    }
    if (!submitted)
        return;
    sceneComplete = false;
    CtrSceneComposition::AfterSubmit(gameplayLayout);
    // Defer the GPU wait until the vertex arena is reused.
}

void CtrRenderer::BeginMenuLayer(bool clear)
{
    if (!frames.IsOpen())
        BeginFrame();
    if (!frames.IsOpen())
        return;
    SplitSegment();
    frames.NoteEntry();
    std::copy(viewport, viewport + 4, savedViewport);
    menuLayer.Begin(clear);
    drawingMenuLayer = true;
    RefreshSceneScale();
    SetViewport(0, 0, 640, 480);
    ApplyState();
}
void CtrRenderer::EndMenuLayer()
{
    if (!frames.IsOpen())
        return;
    drawingMenuLayer = false;
    RefreshSceneScale();
    SetViewport(savedViewport[0], savedViewport[1], savedViewport[2], savedViewport[3]);
    C3D_FrameDrawOn(sceneTarget);
    ApplyState();
}
void CtrRenderer::ShowLoadingScreen()
{
    // Loading retains both completed displays until the new scene is ready.
    if (sceneComplete)
        SwapBuffers();
}
void CtrRenderer::ResumeFromApplet()
{
    BeginFrame();
}

C3D_Tex *CtrRenderer::TextureImage(GfxTextureHandle handle)
{
    if (handle.id >= textures.size() || !textures[handle.id] || !textures[handle.id]->ready)
        return nullptr;
    return &textures[handle.id]->gpu;
}
