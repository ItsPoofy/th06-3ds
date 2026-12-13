#include "platform/3ds/diagnostics/Performance.hpp"
#include "platform/3ds/rendering/SceneComposition.hpp"
#include "platform/3ds/rendering/SceneResolution.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/rendering/TextureFormat.hpp"
#include "platform/3ds/rendering/TiledTexture.hpp"
#include "platform/3ds/menu/MenuCanvas.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "animation/AnmManager.hpp"
#include "platform/3ds/system/Runtime.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/gameplay/BossHealthBar.hpp"
#include "platform/3ds/gameplay/BossSpellHud.hpp"
#include "platform/3ds/gameplay/ClassicBossHud.hpp"
#include "platform/3ds/gameplay/SpellTitleDecoration.hpp"
#include "core/Supervisor.hpp"
#include "platform/3ds/system/AssetPath.hpp"
#include "scene_shader.hpp"
#include <citro2d.h>
#include <algorithm>
#include <cstring>
#include <cmath>
#include <utility>

namespace
{
using CtrTexture::TexelOffset;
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
    CtrRuntime::Log("Renderer: gfxInit");
    gfxInitDefault();
    gfxSet3D(false);
    if (!C3D_Init(2 * 1024 * 1024))
    {
        CtrRuntime::Log("Renderer: C3D_Init failed");
        return false;
    }
    CtrRuntime::Log("Renderer: C3D ready");
    started = true;
    if (!C2D_Init(4096))
    {
        CtrRuntime::Log("Renderer: C2D_Init failed");
        return false;
    }
    top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    if (!C3D_TexInitVRAM(&scene, 1024, 512, GPU_RGBA8))
    {
        CtrRuntime::Log("Renderer: scene texture failed");
        return false;
    }
    CtrRuntime::Log("Renderer: texture ready");
    C3D_TexSetFilter(&scene, GPU_LINEAR, GPU_LINEAR);
    C3D_TexSetWrap(&scene, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    sceneTarget = C3D_RenderTargetCreateFromTex(&scene, GPU_TEXFACE_2D, 0, GPU_RB_DEPTH24);
    shader = DVLB_ParseFile((u32 *)scene_shader, sizeof(scene_shader));
    if (!shader || !sceneTarget || !top || !bottom)
    {
        CtrRuntime::Log("Renderer: shader or target failed");
        return false;
    }
    CtrRuntime::Log("Renderer: targets ready");
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &shader->DVLE[0]);
    clipUniform = shaderInstanceGetUniformLocation(program.vertexShader, "clipRows");
    textureUniform = shaderInstanceGetUniformLocation(program.vertexShader, "textureRows");
    if (clipUniform < 0 || textureUniform < 0)
        return false;
    vertices = (Vertex *)linearAlloc(sizeof(Vertex) * MaxVertices);
    if (!vertices)
    {
        CtrRuntime::Log("Renderer: vertex allocation failed");
        return false;
    }
    if (!quadBatch.Initialize())
    {
        CtrRuntime::Log("Renderer: quad indices failed");
        return false;
    }
    if (!menuLayer.Initialize())
    {
        CtrRuntime::Log("Renderer: menu layer failed");
        return false;
    }
    if (!CtrPresentation::Initialize())
    {
        CtrRuntime::Log("Renderer: UI assets failed");
        return false;
    }
    if (!CtrBossHealthBar::Initialize(*this))
    {
        CtrRuntime::Log("Renderer: boss bar texture failed");
        return false;
    }
    CtrBossSpellHud::Initialize(*this);
    CtrSpellTitleDecoration::Initialize(*this);
    for (auto &m : matrices)
        m.Identity();
    // Submit geometry before citro3d's suspend hook drains the GPU and disables VBlank.
    aptHook(&lifecycleHook, OnLifecycle, this);
    lifecycleHooked = true;
    BeginFrame();
    CtrRuntime::Log("Renderer initialized");
    return true;
}
void CtrRenderer::OnLifecycle(APT_HookType type, void *context)
{
    auto &renderer = *static_cast<CtrRenderer *>(context);
    if (type == APTHOOK_ONSUSPEND)
    {
        if (renderer.frameOpen)
        {
            renderer.FlushVertices();
            renderer.EndSegment();
        }
        renderer.suspended = true;
    }
    else if (type == APTHOOK_ONRESTORE)
    {
        renderer.suspended = false;
        renderer.applied.valid = false;
        // Begin the next frame after all SDK restore hooks have completed.
    }
}
void CtrRenderer::PrepareForExit()
{
    if (exiting)
        return;
    exiting = true;
    if (frameOpen)
    {
        FlushVertices();
        EndSegment();
    }
    if (started && !suspended)
    {
        // Cancellation can disable VBlank permanently. Wait for GPU reads directly.
        if (CtrPerformance::BeginGpuFrame(0))
            C3D_FrameEnd(0);
    }
}
CtrRenderer::~CtrRenderer()
{
    PrepareForExit();
    if (lifecycleHooked)
        aptUnhook(&lifecycleHook);
    CtrBossHealthBar::Shutdown(*this);
    CtrBossSpellHud::Shutdown(*this);
    CtrClassicBossHud::Shutdown(*this);
    CtrSpellTitleDecoration::Shutdown(*this);
    textures.clear();
    retired.clear();
    CtrTexture::CollectRetired();
    CtrPresentation::Shutdown();
    CtrTexture::CollectRetired();
    menuLayer.Shutdown();
    quadBatch.Shutdown();
    if (vertices)
        linearFree(vertices);
    if (shader)
    {
        shaderProgramFree(&program);
        DVLB_Free(shader);
    }
    if (sceneTarget)
        C3D_RenderTargetDelete(sceneTarget);
    if (scene.data)
        C3D_TexDelete(&scene);
    if (top)
        C3D_RenderTargetDelete(top);
    if (bottom)
        C3D_RenderTargetDelete(bottom);
    if (started)
    {
        C2D_Fini();
        C3D_Fini();
    }
    gfxExit();
}
void CtrRenderer::BeginFrame()
{
    if (frameOpen || exiting || suspended || aptShouldClose())
        return;
    if (!CtrPerformance::BeginGpuFrame(C3D_FRAME_SYNCDRAW))
        return;
    frameOpen = true;
    sceneComplete = false;
    drawingGameplayUi = false;
    gameplayUiCleared = false;
    menuLayer.Reset();
    vertexCursor = 0;
    queuedCommands = 0;
    retired.clear();
    CtrTexture::CollectRetired();
    sceneFill = {};
    C3D_FrameDrawOn(sceneTarget);
    ApplyState();
}
void CtrRenderer::ApplyState()
{
    // citro2d, target changes and resumed frames invalidate all cached bindings.
    applied.valid = false;
    viewportDirty = true;
    C3D_BindProgram(&program);
    clipMatrixDirty = textureMatrixDirty = true;
    C3D_AttrInfo *a = C3D_GetAttrInfo();
    AttrInfo_Init(a);
    AttrInfo_AddLoader(a, 0, GPU_FLOAT, 3);
    AttrInfo_AddLoader(a, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(a, 2, GPU_UNSIGNED_BYTE, 4);
    vertexBinding.Invalidate();
    if (vertices)
        vertexBinding.Bind(vertices);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DepthMap(true, -1, 0);
    C3D_AlphaTest(true, GPU_GEQUAL, 4);
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_TexBind(0, nullptr);
    for (int i = 0; i < 6; i++)
        C3D_TexEnvInit(C3D_GetTexEnv(i));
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
float CtrRenderer::SceneScale() const
{
    return gameplayLayout && !drawingMenuLayer && !drawingGameplayUi && CtrLayout::NativeWorld()
               ? CtrLayout::WorldScale()
               : 1.f;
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
    quadBatch.Draw(clear, 1, vertexBinding);
    ApplyState();
}
void CtrRenderer::BeginGameplayUi()
{
    if (!gameplayLayout || !CtrLayout::NativeWorld() || drawingGameplayUi)
        return;
    g_AnmManager->FlushVertexBuffer();
    if (!gameplayUiCleared)
        DrawClearRectangle(CtrSceneResolution::UiLeft, 0, 640, 512, 0);
    drawingGameplayUi = true;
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
    if (exiting || suspended)
        return;
    if (!frameOpen)
    {
        BeginFrame();
        return;
    }
    if (retired.empty() && !vertexCursor && !queuedCommands)
        return;
    if (frameOpen)
        EndSegment();
    CtrPerformance::BeginGpuFrame(0);
    frameOpen = true;
    retired.clear();
    CtrTexture::CollectRetired();
    vertexCursor = 0;
    queuedCommands = 0;
    if (drawingMenuLayer)
        menuLayer.Begin(false);
    else
        C3D_FrameDrawOn(sceneTarget);
    ApplyState();
}
void CtrRenderer::SynchronizeAssets()
{
    if (exiting || suspended)
        return;
    if (sceneComplete)
        SwapBuffers();
    if (!frameOpen)
    {
        BeginFrame();
        return;
    }
    // FrameBegin drains GPU reads before an atlas is freed.
    C2D_Flush();
    if (frameOpen)
        EndSegment();
    CtrPerformance::BeginGpuFrame(0);
    frameOpen = true;
    retired.clear();
    CtrTexture::CollectRetired();
    vertexCursor = 0;
    queuedCommands = 0;
    if (drawingMenuLayer)
        menuLayer.Begin(false);
    else
        C3D_FrameDrawOn(sceneTarget);
    ApplyState();
}
void CtrRenderer::UpdateTextRows(i32 y, i32 width, i32 height, const u8 *rgba)
{
    if (!bound || !bound->ready)
        return;
    FinishTextureReads();
    for (int row = 0; row < height; row++)
        for (int x = 0; x < width; x++)
            UploadPixel(*bound, x, y + row, rgba + (row * width + x) * 4, PIXEL_RGBA, PIXEL_UNSIGNED_BYTE);
    C3D_TexFlush(&bound->gpu);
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
    if (!CtrTexture::Load(filename.c_str(), texture.gpu, width, height))
    {
        textures[handle.id].reset();
        CtrRuntime::Log(("Invalid prepared texture: " + filename).c_str());
        return {};
    }
    texture.ready = true;
    C3D_TexSetWrap(&texture.gpu, GPU_REPEAT, GPU_REPEAT);
    return handle;
}
void CtrRenderer::ApplyFog()
{
    const bool enabled = !(g_Supervisor.cfg.opts & (1 << GCOS_DONT_USE_FOG));
    if (!applied.valid || applied.fogEnabled != enabled)
        C3D_FogGasMode(enabled ? GPU_FOG : GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    applied.fogEnabled = enabled;
    if (!enabled)
        return;
    if (fogDirty)
    {
        const auto &p = matrices[MATRIX_PROJECTION];
        const float key[] = {p.m[2][3], p.m[2][2], p.m[3][2], p.m[3][3], depthNear, depthFar, fogNear, fogFar};
        FogTable *table = nullptr;
        // Reuse fog tables when only the projection changes.
        for (auto &candidate : fogTables)
            if (candidate.valid && std::memcmp(candidate.key, key, sizeof(key)) == 0)
            {
                table = &candidate;
                break;
            }
        if (!table)
        {
            table = &fogTables[nextFogTable++ % 4];
            float data[256], previous = 0;
            for (int i = 0; i <= 128; i++)
            {
                const float depth = i / 128.0f;
                const float ndc = 2 * (depth - depthNear) / (depthFar - depthNear) - 1;
                const float denominator = ndc * p.m[2][3] - p.m[2][2];
                const float viewZ = std::abs((p.m[3][2] - ndc * p.m[3][3]) / denominator);
                const float value = std::clamp((fogFar - viewZ) / (fogFar - fogNear), 0.0f, 1.0f);
                if (i < 128)
                    data[i] = value;
                if (i > 0)
                    data[i + 127] = value - previous;
                previous = value;
            }
            FogLut_FromArray(&table->lut, data);
            std::memcpy(table->key, key, sizeof(key));
            table->valid = true;
        }
        C3D_FogLutBind(&table->lut);
        fogDirty = false;
    }
    if (!applied.valid || applied.fogColor != fogColor)
        C3D_FogColor(ABGR(fogColor) & 0xffffff);
    applied.fogColor = fogColor;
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
    if (!frameOpen)
        BeginFrame();
    if (!frameOpen)
        return;
    const u32 depth = u32(std::clamp(clearDepth, 0.0f, 1.0f) * 0xffffff);
    if (SceneHoldsFill(bits, depth))
        return;
    // libctru retains GX entries until FrameBegin. Reserve room for draws and transfers.
    if (queuedCommands >= 16)
        FinishTextureReads();
    // Submit pending draws before GX memory fills can overtake them.
    if (vertexCursor)
    {
        FlushVertices();
        SplitSegment();
    }
    const bool clearNativeWorld = gameplayLayout && CtrLayout::NativeWorld() && !drawingGameplayUi && !vertexCursor &&
                                  !queuedCommands && (bits & CLEAR_COLOR_BUFFER);
    C3D_RenderTargetClear(sceneTarget, (C3D_ClearBits)bits, clearNativeWorld ? 0 : clearColor, depth);
    ++queuedCommands;
    if (bits & CLEAR_COLOR_BUFFER)
        gameplayUiCleared = clearNativeWorld;
    if (clearNativeWorld)
    {
        const auto scale = CtrLayout::WorldScale();
        const u32 color =
            (clearColor >> 24) | ((clearColor >> 8) & 0xff00) | ((clearColor << 8) & 0xff0000) | (clearColor << 24);
        DrawClearRectangle(0, 0, CtrSceneResolution::Pixel(640, scale), CtrSceneResolution::Pixel(480, scale), color);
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
    retired.push_back(std::move(textures[h.id]));
}
void CtrRenderer::SetTextureFilter()
{
    if (bound && bound->ready)
    {
        C3D_TexSetFilter(&bound->gpu, GPU_LINEAR, GPU_LINEAR);
        applied.texture = nullptr;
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
        auto old = std::make_unique<Texture>();
        old->gpu = std::exchange(bound->gpu, {});
        old->ready = std::exchange(bound->ready, false);
        retired.push_back(std::move(old));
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
    C3D_TexFlush(&bound->gpu);
}
void CtrRenderer::ReadPixels(i32 x, i32 y, i32 w, i32 h, const void *p)
{
    CtrPerformance::Scope timing(CtrPerformance::Metric::Readback);
    if (exiting || suspended || aptShouldClose())
        return;
    // Finish submitted rendering so bomb snapshots contain this frame's scene.
    if (frameOpen)
        EndSegment();
    // FrameBegin waits for the submitted GPU queue, unlike FrameSync (VBlank only).
    CtrPerformance::BeginGpuFrame(0);
    frameOpen = true;
    vertexCursor = 0;
    queuedCommands = 0;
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
            const u8 *s = (u8 *)scene.data + (columns[i] + row) * 4;
            d[0] = s[3];
            d[1] = s[2];
            d[2] = s[1];
            d[3] = s[0];
            if (nativeWorld && drawingGameplayUi)
            {
                const auto overlayOffset =
                    TexelOffset(CtrSceneResolution::UiLeft + x + i, scene.height - 1 - (y + j), scene.width);
                const auto *overlay = static_cast<const u8 *>(scene.data) + overlayOffset * 4;
                const unsigned inverseAlpha = 255 - overlay[0];
                for (int channel = 0; channel < 3; channel++)
                    d[channel] = std::min(255u, overlay[3 - channel] + (d[channel] * inverseAlpha + 127) / 255);
                d[3] = 255;
            }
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
    if (!frameOpen)
        BeginFrame();
    if (!frameOpen)
        return;
    if (count < 3 || !pointers[VERTEX_ARRAY_POSITION])
        return;
    const bool vertexColors = attributes[1] && pointers[2];
    const auto address = reinterpret_cast<std::uintptr_t>(pointers[0]);
    const auto base = reinterpret_cast<std::uintptr_t>(vertices);
    const auto offset = address - base;
    const bool inArena =
        address >= base && offset % sizeof(Vertex) == 0 && offset / sizeof(Vertex) + count <= vertexCursor;
    const auto *source = reinterpret_cast<const Vertex *>(pointers[0]);
    // Reserved sprite batches remain intact even if an immediate draw follows.
    const bool direct = inArena && first == 0 && vertexColors && attributes[0] && pointers[1] == &source->textureUV &&
                        pointers[2] == &source->diffuse && strides[0] == sizeof(Vertex) &&
                        strides[1] == sizeof(Vertex) && strides[2] == sizeof(Vertex);
    if (!direct && u32(count) > MaxVertices - vertexCursor)
    {
        error = true;
        return;
    }
    const float sceneScale = SceneScale();
    const bool viewportChanged = !applied.valid || viewportDirty || applied.sceneScale != sceneScale;
    if (viewportChanged)
    {
        rasterX = CtrSceneResolution::RasterizeAxis(viewport[0], viewport[2], sceneScale);
        rasterY = CtrSceneResolution::RasterizeAxis(viewport[1], viewport[3], sceneScale);
        if (drawingGameplayUi && !drawingMenuLayer)
            rasterX.origin += CtrSceneResolution::UiLeft;
    }
    if (clipMatrixDirty || viewportChanged)
    {
        clipMatrix = matrices[MATRIX_PROJECTION] * (matrices[MATRIX_VIEW] * matrices[MATRIX_MODEL]);
        for (int row = 0; row < 4; row++)
        {
            float values[4];
            for (int col = 0; col < 4; col++)
            {
                values[col] = row == 2 ? (clipMatrix.m[col][2] - clipMatrix.m[col][3]) * .5f +
                                             stageDepthBias * clipMatrix.m[col][3]
                                       : clipMatrix.m[col][row];
                if (sceneScale != 1.f && row < 2)
                {
                    const auto &axis = row ? rasterY : rasterX;
                    values[col] = values[col] * axis.clipScale + clipMatrix.m[col][3] * axis.clipOffset;
                }
            }
            C3D_FVUnifSet(GPU_VERTEX_SHADER, clipUniform + row, values[0], values[1], values[2], values[3]);
        }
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
    Vertex *out = vertices + vertexCursor;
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
        C3D_SetViewport(rasterX.origin, rasterY.origin, rasterX.extent, rasterY.extent);
        // SetViewport disables scissoring, so restore it with the viewport.
        C3D_SetScissor(GPU_SCISSOR_NORMAL, rasterX.origin, rasterY.origin, rasterX.origin + rasterX.extent,
                       rasterY.origin + rasterY.extent);
        applied.sceneScale = sceneScale;
        viewportDirty = false;
    }
    if (!applied.valid || applied.depthNear != depthNear || applied.depthFar != depthFar)
        C3D_DepthMap(true, depthFar - depthNear, depthFar);
    if (!applied.valid || applied.menu != drawingMenuLayer || applied.depthTest != depthTest ||
        applied.depthFunc != depthFunc || applied.depthMask != depthMask)
        C3D_DepthTest(drawingMenuLayer ? false : depthTest, depthFunc == DEPTH_FUNC_ALWAYS ? GPU_ALWAYS : GPU_LEQUAL,
                      !drawingMenuLayer && depthMask ? GPU_WRITE_ALL : GPU_WRITE_COLOR);
    if (!applied.valid || applied.blend != blend)
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                       blend == BLEND_ONE ? GPU_ONE : GPU_ONE_MINUS_SRC_ALPHA, GPU_ONE, GPU_ONE_MINUS_SRC_ALPHA);
    const bool textured = attributes[0] && bound && bound->ready;
    if (!applied.valid || applied.textured != textured || applied.colorOps[0] != colorOps[0] ||
        applied.colorOps[1] != colorOps[1])
    {
        auto *env = C3D_GetTexEnv(0);
        C3D_TexEnvSrc(env, C3D_Both, textured ? GPU_TEXTURE0 : GPU_PRIMARY_COLOR, GPU_PRIMARY_COLOR);
        C3D_TexEnvFunc(env, C3D_RGB,
                       !textured || colorOps[0] == COLOR_OP_REPLACE ? GPU_REPLACE
                       : colorOps[0] == COLOR_OP_ADD                ? GPU_ADD
                                                                    : GPU_MODULATE);
        C3D_TexEnvFunc(env, C3D_Alpha, !textured || colorOps[1] == COLOR_OP_REPLACE ? GPU_REPLACE : GPU_MODULATE);
    }
    C3D_Tex *texture = textured ? &bound->gpu : nullptr;
    if (!applied.valid || applied.texture != texture)
    {
        CtrPerformance::Count(CtrPerformance::Counter::TextureBinds);
        C3D_TexBind(0, texture);
    }
    applied.depthNear = depthNear;
    applied.depthFar = depthFar;
    applied.menu = drawingMenuLayer;
    applied.depthTest = depthTest;
    applied.depthFunc = depthFunc;
    applied.depthMask = depthMask;
    applied.blend = blend;
    applied.textured = textured;
    applied.texture = texture;
    applied.colorOps[0] = colorOps[0];
    applied.colorOps[1] = colorOps[1];
    applied.valid = true;
    CtrPerformance::Count(CtrPerformance::Counter::DrawCalls);
    CtrPerformance::Count(CtrPerformance::Counter::Vertices, unsigned(count));
    if (quads)
        quadBatch.Draw(direct ? source : out, unsigned(count) / 4, vertexBinding);
    else
    {
        vertexBinding.Bind(vertices);
        C3D_DrawArrays(type == PRIM_TRIANGLES ? GPU_TRIANGLES : GPU_TRIANGLE_STRIP,
                       direct ? u32(offset / sizeof(Vertex)) : vertexCursor, count);
    }
    if (!drawingMenuLayer)
        sceneFill = {};
    if (!direct)
        vertexCursor += count;
}
void CtrRenderer::FlushVertices()
{
    if (vertexCursor)
        GSPGPU_FlushDataCache(vertices, sizeof(Vertex) * vertexCursor);
}
void CtrRenderer::EndSegment()
{
    // Flush citro3d's cache, including split lists and citro2d buffers.
    C3D_FrameEnd(0);
    frameOpen = false;
}
void CtrRenderer::SplitSegment()
{
    if (queuedCommands >= 16)
        FinishTextureReads();
    C3D_FrameSplit(0);
    ++queuedCommands;
}
void CtrRenderer::SwapBuffers()
{
    if (!frameOpen || !sceneComplete)
        return;
    // Flush external scene vertices before C2D_TargetClear submits their copy.
    FlushVertices();
    C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);
    C3D_FogGasMode(GPU_NO_FOG, GPU_PLAIN_DENSITY, false);
    C3D_DepthMap(true, -1, 0);
    CtrPerformance::Scope timing(CtrPerformance::Metric::Compose);
    CtrSceneComposition::Draw(scene, menuLayer, top, bottom, gameplayLayout);
    C2D_Flush();
    EndSegment();
    CtrPerformance::Count(CtrPerformance::Counter::SubmittedFrames);
    sceneComplete = false;
    CtrSceneComposition::AfterSubmit(gameplayLayout);
    // Defer the GPU wait until the vertex arena is reused.
}

void CtrRenderer::BeginMenuLayer(bool clear)
{
    if (!frameOpen)
        BeginFrame();
    if (!frameOpen)
        return;
    FlushVertices();
    SplitSegment();
    ++queuedCommands;
    std::copy(viewport, viewport + 4, savedViewport);
    menuLayer.Begin(clear);
    drawingMenuLayer = true;
    SetViewport(0, 0, 640, 480);
    ApplyState();
}
void CtrRenderer::EndMenuLayer()
{
    if (!frameOpen)
        return;
    drawingMenuLayer = false;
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
void CtrRenderer::SuspendForApplet()
{
    if (exiting || suspended || aptShouldClose())
        return;
    FlushVertices();
    if (frameOpen)
        EndSegment();
    C3D_FrameSync();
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
