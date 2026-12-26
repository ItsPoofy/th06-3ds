#pragma once
#include "graphics/GfxInterface.hpp"
#include "platform/3ds/rendering/MenuLayer.hpp"
#include "platform/3ds/rendering/SpriteVertex.hpp"
#include <touhou_ctr/FogTable.hpp>
#include <touhou_ctr/FrameLifecycle.hpp>
#include <touhou_ctr/SceneRaster.hpp>
#include <touhou_ctr/SpritePipeline.hpp>
#include "platform/3ds/rendering/SceneResolution.hpp"
#include <3ds.h>
#include <citro3d.h>
#include <memory>
#include <vector>

// PICA200 implementation of the portable engine's state-based renderer.
class CtrRenderer final : public GfxInterface
{
  public:
    // Framebuffer pixels per game pixel for the layer being drawn.
    float SceneScale() const { return sceneScale; }
    // Game pixels per framebuffer pixel: 1 / SceneScale().
    float ScenePixel() const { return scenePixel; }
    static GfxInterface *Init();
    ~CtrRenderer() override;
    void SetFogRange(f32 n, f32 f) override
    {
        fogDirty |= fogNear != n || fogFar != f;
        fogNear = n;
        fogFar = f;
    }
    void SetFogColor(ZunColor c) override { fogColor = c; }
    void ToggleVertexAttribute(u8 attr, bool on) override;
    void SetAttributePointer(VertexAttributeArrays attr, std::size_t stride, void *p) override;
    void SetColorOp(TextureOpComponent c, ColorOp op) override { colorOps[c] = op; }
    void SetTextureFactor(ZunColor c) override { factor = c; }
    void SetTransformMatrix(TransformMatrix t, const ZunMatrix &m) override
    {
        if (std::memcmp(&matrices[t], &m, sizeof(m)) == 0)
            return;
        if (t == MATRIX_PROJECTION)
            fogDirty = true;
        if (t == MATRIX_TEXTURE)
            textureMatrixDirty = true;
        else
        {
            if (t == MATRIX_MODEL || t == MATRIX_VIEW)
                modelViewDirty = true;
            clipProductDirty = true;
            clipMatrixDirty = true;
        }
        matrices[t] = m;
    }
    void SetTextureFilter() override;
    void GetViewport(u32 *v) override;
    void GetDepthRange(f32 *v) override
    {
        v[0] = depthNear;
        v[1] = depthFar;
    }
    void SetViewport(i32 x, i32 y, i32 w, i32 h) override;
    void SetDepthRange(f32 n, f32 f) override
    {
        fogDirty |= depthNear != n || depthFar != f;
        depthNear = n;
        depthFar = f;
    }
    void Enable(Capabilities c) override
    {
        if (c == CAPS_DEPTH_TEST)
            depthTest = true;
    }
    bool HasError() override
    {
        bool e = error;
        error = false;
        return e;
    }
    void SetBlendMode(BlendMode m) override { blend = m; }
    void SetDepthMask(bool e) override { depthMask = e; }
    void SetDepthFunc(DepthFunc f) override { depthFunc = f; }
    void SetClearDepth(f32 d) override { clearDepth = d; }
    void SetClearColor(f32 r, f32 g, f32 b, f32 a) override;
    void Clear(u32 bits) override;
    GfxTextureHandle CreateTexture() override;
    void BindTexture(GfxTextureHandle h) override;
    void DeleteTexture(GfxTextureHandle h) override;
    void SetTextureImage(u32 w, u32 h, PixelFormat f, PixelDataType t, const void *data) override;
    void SetTextureSubImage(i32 x, i32 y, i32 w, i32 h, const void *data) override;
    void ReadPixels(i32 x, i32 y, i32 w, i32 h, const void *p) override;
    void Draw(PrimitiveType t, i32 first, i32 count) override;
    void DrawSpriteQuads(i32 count);
    bool SpriteBatchEndsAtCursor(const CtrGraphics::SpriteVertex *end) const
    {
        return frames.IsOpen() && end == pipeline.Arena() + pipeline.Used();
    }
    CtrGraphics::SpriteVertex *ReserveSpriteVertices(u32 count)
    {
        if (!frames.IsOpen())
            BeginFrame();
        if (!frames.IsOpen())
            return nullptr;
        auto *allocation = pipeline.Reserve(count);
        if (!allocation)
            error = true;
        return allocation;
    }
    void SwapBuffers() override;
    GfxTextureHandle LoadPreparedTexture(const char *path, u32 &width, u32 &height);
    void UpdateTextRows(i32 y, i32 width, i32 height, const u8 *rgba);
    C3D_Tex *TextureImage(GfxTextureHandle handle);
    // Moves hot textures to VRAM at the next frame begin, when the GPU is idle.
    void RequestTexturePromotion() { promoteTextures = true; }
    void SetGameplayLayout(bool playing)
    {
        gameplayLayout = playing;
        RefreshSceneScale();
    }
    void BeginGameplayUi();
    void CompleteScene();
    void InvalidateScene() { sceneComplete = false; }
    void BeginMenuLayer(bool clear = true);
    // Drops this frame's lower-screen layer when its scene has ended.
    void DiscardMenuLayer() { menuLayer.Reset(); }
    void EndMenuLayer();
    void ShowLoadingScreen();
    bool SuspendForApplet() { return frames.PrepareForApplet(); }
    bool TakeResume() { return frames.TakeResume(); }
    void ResumeFromApplet();
    void PrepareForExit() { frames.PrepareForExit(); }
    void SynchronizeAssets();
    // Starts the GPU on the draws of the callback that just ended.
    void KickPassDraws();
    void RetireTexture(C3D_Tex &texture) { frames.Retire(texture); }
    void SetStageGeometry(bool enabled) { stageGeometry = enabled; }
    void SetStageDepthBias(float bias)
    {
        if (stageDepthBias != bias)
        {
            stageDepthBias = bias;
            clipMatrixDirty = true;
        }
    }

  private:
    struct Texture
    {
        C3D_Tex gpu{};
        bool ready = false;
        Texture() = default;
        Texture(const Texture &) = delete;
        Texture &operator=(const Texture &) = delete;
        ~Texture()
        {
            if (ready)
                C3D_TexDelete(&gpu);
        }
    };
    using Vertex = CtrGraphics::SpriteVertex;
    static_assert(sizeof(Vertex) == 24);
    bool Start();
    void BeginFrame();
    void ApplyState();
    void DrawVertices(PrimitiveType type, i32 first, i32 count, bool quads);
    void DrawClearRectangle(int x, int y, int width, int height, u32 color);
    void ApplyFog();
    void SplitSegment();
    void FinishTextureReads();
    bool SceneHoldsFill(u32 bits, u32 depth) const;
    void UploadPixel(Texture &tex, int x, int y, const u8 *p, PixelFormat f, PixelDataType t);
    CtrMenuLayer menuLayer;
    bool drawingMenuLayer = false;
    u32 savedViewport[4]{};
    C3D_Tex scene{};
    TouhouCtr::FogTables fogTables;
    bool fogDirty = true;
    C3D_RenderTarget *sceneTarget = nullptr, *top = nullptr, *bottom = nullptr;
    static constexpr u32 MaxVertices = 131072;
    TouhouCtr::SpritePipeline<Vertex> pipeline;
    TouhouCtr::FrameLifecycle frames;
    void KickRecorded();
    // The UI layer of the scene texture holds no pixels since its last clear.
    bool uiLayerBlank = false;
    bool error = false, started = false;
    bool gameplayLayout = false, sceneComplete = false;
    bool drawingGameplayUi = false;
    bool gameplayUiCleared = false;
    bool promoteTextures = false;
    TouhouCtr::Axis rasterX{}, rasterY{};
    float sceneScale = 1, scenePixel = 1;
    void RefreshSceneScale();
    std::vector<std::unique_ptr<Texture>> textures{1};
    Texture *bound = nullptr;
    ZunMatrix matrices[4];
    ZunMatrix modelView;
    ZunMatrix clipMatrix;
    bool modelViewDirty = true;
    bool clipProductDirty = true;
    float appliedSceneScale = 1;
    bool clipMatrixDirty = true;
    bool viewportDirty = true;
    bool stageGeometry = false;
    float stageDepthBias = 0;
    bool textureMatrixDirty = true;
    int clipUniform = -1, textureUniform = -1;
    void *pointers[3]{};
    std::size_t strides[3]{};
    bool attributes[2]{true, false}, depthTest = false, depthMask = true;
    ColorOp colorOps[2]{COLOR_OP_MODULATE, COLOR_OP_MODULATE};
    ZunColor factor = 0xffffffff, fogColor = 0;
    float fogNear = 0, fogFar = 1000, depthNear = 0, depthFar = 1, clearDepth = 1;
    u32 viewport[4]{0, 0, 640, 480}, clearColor = 0x000000ff;
    // Buffers whose last fill no scene geometry has covered this frame.
    struct SceneFill
    {
        u32 bits = 0, color = 0, depth = 0;
    } sceneFill;
    BlendMode blend = BLEND_INV_SRC_ALPHA;
    DepthFunc depthFunc = DEPTH_FUNC_LEQUAL;
};
