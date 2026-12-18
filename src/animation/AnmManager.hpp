#pragma once

#include <touhou_ctr/Animation.hpp>

// #include <d3d8.h>
// #include <d3dx8math.h>

#include <SDL2/SDL_video.h>

#include "animation/AnmIdx.hpp"
#include "animation/AnmVm.hpp"
#include "gameplay/GameManager.hpp"
#include "core/GameWindow.hpp"
#include "core/ZunEndian.hpp"
#include "core/ZunResult.hpp"
#include "core/ZunTimer.hpp"
#include "core/inttypes.hpp"
#ifdef __3DS__
#include "platform/3ds/rendering/SpriteVertex.hpp"
namespace CtrSpriteTransform
{
struct BulletShape;
}
#endif

#define TEX_FMT_UNKNOWN 0u
#define TEX_FMT_A8R8G8B8 1u
#define TEX_FMT_A1R5G5B5 2u
#define TEX_FMT_R5G6B5 3u
#define TEX_FMT_R8G8B8 4u
#define TEX_FMT_A4R4G4B4 5u

struct AsciiManagerPopup;
struct RawStageQuadBasic;

struct TextureData
{
    GfxTextureHandle handle;

    // Fields needed to compensate for inability to read back texture for alpha loading
    u8 *textureData;
    u32 width;
    u32 height;
    i32 format;
};

// Endian-neutral version of ZunColor, for use with OpenGL
struct ColorData
{
    u8 r;
    u8 g;
    u8 b;
    u8 a;

    ColorData() {}

    ColorData(ZunColor color)
    {
        a = (color >> 24);
        r = (color >> 16) & 0xFF;
        g = (color >> 8) & 0xFF;
        b = color & 0xFF;
    };
};
static_assert(sizeof(ColorData) == 0x04, "ColorData has additional padding between struct members");

// NOTE: Every usage of a position with RHW in EoSD simply sets RHW to 1.0f
// D3D8 interprets vertices with D3DFVF_XYZRHW as having already been transformed, so Zun
// uses RHW simply to draw polygons in an orthographic manner
// This has to be worked around, since OpenGL does transform vertices with vec4 positions
// With the workaround done, all uses of XYZRHW vertices should be replaceable with XYZ vertices

// structure of a vertex with SetVertexShade FVF set to D3DFVF_DIFFUSE | D3DFVF_XYZRHW
struct VertexDiffuseXyzrhw
{
    ZunVec4 position;
    ColorData diffuse;
};

// Structure of a vertex with SetVertexShade FVF set to D3DFVF_TEX1 | D3DFVF_XYZRHW
struct VertexTex1Xyzrhw
{
    ZunVec4 position;
    ZunVec2 textureUV;
};

// Structure of a vertex with SetVertexShade FVF set to D3DFVF_TEX1 | D3DFVF_DIFFUSE | D3DFVF_XYZRHW
struct VertexTex1DiffuseXyzrhw
{
    ZunVec4 position;
    ColorData diffuse;
    ZunVec2 textureUV;
};

// Structure of a vertex with SetVertexShade FVF set to D3DFVF_TEX1 | D3DFVF_DIFFUSE | D3DFVF_XYZ
struct VertexTex1DiffuseXyz
{
    ZunVec3 position;
    ColorData diffuse;
    ZunVec2 textureUV;
};

enum ProjectionMode
{
    PROJECTION_MODE_PERSPECTIVE,
    PROJECTION_MODE_ORTHOGRAPHIC
};

struct VertexAttribArrayState
{
    void *ptr;
    std::size_t stride;

    bool operator==(const VertexAttribArrayState &) const = default;
};

enum DirtyRenderStateBitShifts
{
    DIRTY_FOG = 0,
    DIRTY_DEPTH_CONFIG = 1,
    DIRTY_VERTEX_ATTRIBUTE_ENABLE = 2,
    DIRTY_VERTEX_ATTRIBUTE_ARRAY = 3,
    DIRTY_COLOR_OP = 4,
    DIRTY_TEXTURE_FACTOR = 5,
    DIRTY_MODEL_MATRIX = 6,
    DIRTY_VIEW_MATRIX = 7,
    DIRTY_PROJECTION_MATRIX = 8,
    DIRTY_TEXTURE_MATRIX = 9,
};

struct AnmRawSprite
{
    LE<u32> id;
    ZunVec2Raw offset;
    ZunVec2Raw size;
};

struct AnmRawScript
{
    LE<u32> id;
    LE<u32> firstInstruction;
};

struct AnmRawEntry
{
    LE<i32> numSprites;
    LE<i32> numScripts;
    u32 textureIdx;
    LE<i32> width;
    LE<i32> height;
    LE<u32> format;
    LE<u32> colorKey;
    LE<u32> nameOffset;
    u32 spriteIdxOffset;
    LE<u32> alphaNameOffset;
    LE<u32> version;
    LE<u32> unk1;
    LE<u32> textureOffset;
    LE<u32> hasData;
    LE<u32> nextOffset;
    LE<u32> unk2;
    // These last two are actually flexible sizes based off the first 2 variables
    LE<u32> spriteOffsets[10];
    AnmRawScript scripts[10];
};

struct RenderVertexInfo
{
    ZunVec3 position{0, 0, 0};
    ZunVec2 textureUV{0, 0};
};

struct AnmManager
{
    AnmManager();
    ~AnmManager();

    //    void ReleaseVertexBuffer();
    void SetupVertexBuffer();
    void FlushVertexBuffer();
    void ClearVertexBuffer();

    u32 spritesToDraw{};
#ifdef __3DS__
    using BatchedVertex = CtrGraphics::SpriteVertex;
#else
    using BatchedVertex = VertexTex1Xyzrhw;
#endif
    BatchedVertex *vertexBufferStartPtr{};
    BatchedVertex *vertexBufferEndPtr{};
#ifndef __3DS__
    BatchedVertex vertexBuffer[0x18000]{};
#endif

    u32 renderStateChangesThisFrame{};
    u32 flushesThisFrame{};
    ZunResult AddSpriteToDrawBuffer(VertexTex1Xyzrhw *vertices);

    ZunResult CreateEmptyTexture(i32 textureIdx, u32 width, u32 height, i32 textureFormat);
    ZunResult LoadTexture(i32 textureIdx, const char *textureName, i32 textureFormat, ZunColor colorKey);
    ZunResult LoadTextureAlphaChannel(i32 textureIdx, const char *textureName, i32 textureFormat, ZunColor colorKey);
    void ReleaseTexture(i32 textureIdx);
    void TakeScreenshotIfRequested();
    void TakeScreenshot(i32 textureId, i32 left, i32 top, i32 width, i32 height);

#ifdef __3DS__
    void PrepareStaticSprite(AnmVm &vm, i32 scriptIndex);
#endif
    void SetAndExecuteScript(AnmVm *vm, const AnmRawInstr *beginingOfScript);
    void SetAndExecuteScriptIdx(AnmVm *vm, i32 anmFileIdx)
    {
        vm->anmFileIndex = anmFileIdx;
        this->SetAndExecuteScript(vm, this->scripts[anmFileIdx]);
    }

    void InitializeAndSetSprite(AnmVm *vm, i32 spriteIdx)
    {
        vm->Initialize();
        this->SetActiveSprite(vm, spriteIdx);
    }

    void BackendDrawCall()
    {
        if (this->dirtyFlags != 0)
        {
            this->UpdateDirtyStates();
        }

        g_GfxBackend->Draw(PRIM_TRIANGLE_STRIP, 0, 4);
    }

    // We need to do checks in these because they're called nearly every ANM draw call and otherwise
    //   we'd be constantly setting the dirty flag. The other global state sets are done less often
    //   and so they don't need the checks until UpdateDirtyStates.

    void SetVertexAttributes(u8 vertexShader)
    {
        this->dirtyEnabledVertexAttributes = vertexShader;

        if (this->dirtyEnabledVertexAttributes == this->enabledVertexAttributes)
        {
            this->dirtyFlags &= ~(1 << DIRTY_VERTEX_ATTRIBUTE_ENABLE);
            return;
        }

        this->dirtyFlags |= (1 << DIRTY_VERTEX_ATTRIBUTE_ENABLE);
    }

    void SetColorOp(TextureOpComponent component, ColorOp op)
    {
        this->dirtyColorOps[component] = op;

        if ((g_Supervisor.cfg.opts >> GCOS_NO_COLOR_COMP) & 1 ||
            this->dirtyColorOps[component] == this->colorOps[component])
        {
            dirtyFlags &= ~(1 << DIRTY_COLOR_OP);
            return;
        }

        dirtyFlags |= (1 << DIRTY_COLOR_OP);
    }

    void SetCurrentBlendMode(u8 blendMode) { this->currentBlendMode = blendMode; }

    void SetDepthMask(bool depthEnable)
    {
        if (this->dirtyDepthMask != depthEnable)
            this->FlushVertexBuffer();
        this->dirtyDepthMask = depthEnable;

        if ((g_Supervisor.cfg.opts >> GCOS_TURN_OFF_DEPTH_TEST) & 1 || this->dirtyDepthMask == this->depthMask)
        {
            return;
        }

        this->dirtyFlags |= (1 << DIRTY_DEPTH_CONFIG);
    }

    void SetDepthFunc(DepthFunc func)
    {
        if ((g_Supervisor.cfg.opts >> GCOS_TURN_OFF_DEPTH_TEST) & 1)
        {
            return;
        }

        this->dirtyDepthFunc = func;
        this->dirtyFlags |= (1 << DIRTY_DEPTH_CONFIG);
    }

    void SetCurrentTexture(GfxTextureHandle textureHandle)
    {
        if (this->currentTextureHandle != textureHandle)
        {
            this->FlushVertexBuffer();
            this->currentTextureHandle = textureHandle;
            g_GfxBackend->BindTexture(textureHandle);
        }
    }
    void SetCurrentSprite(const AnmLoadedSprite *sprite) { this->currentSprite = sprite; }

    void SetProjectionMode(ProjectionMode projectionMode)
    {
        if (this->projectionMode == projectionMode)
        {
            return;
        }

        this->FlushVertexBuffer();

        this->projectionMode = projectionMode;

        if (projectionMode == PROJECTION_MODE_ORTHOGRAPHIC)
        {
            ZunMatrix identityMatrix;

            memcpy(this->perspectiveMatrixBackup, this->dirtyTransformMatrices, sizeof(this->perspectiveMatrixBackup));

            identityMatrix.Identity();

            this->SetTransformMatrix(MATRIX_VIEW, identityMatrix);
            this->SetTransformMatrix(MATRIX_TEXTURE, identityMatrix);

            ZunMatrix inverseMatrix = inverseViewportMatrix();

            this->SetTransformMatrix(MATRIX_PROJECTION, inverseMatrix);

            return;
        }

        g_Supervisor.viewport.Set();

        this->SetTransformMatrix(MATRIX_VIEW, this->perspectiveMatrixBackup[MATRIX_VIEW]);
        this->SetTransformMatrix(MATRIX_PROJECTION, this->perspectiveMatrixBackup[MATRIX_PROJECTION]);
    }

    void SetFogRange(f32 nearPlane, f32 farPlane)
    {
        this->FlushVertexBuffer();
        this->dirtyFogNear = nearPlane;
        this->dirtyFogFar = farPlane;
        this->dirtyFlags |= (1 << DIRTY_FOG);
    }

    void SetFogColor(ZunColor color)
    {
        this->dirtyFogColor = color;
        this->dirtyFlags |= (1 << DIRTY_FOG);
    }

    void SetAttributePointer(VertexAttributeArrays attr, std::size_t stride, void *ptr)
    {
        this->dirtyAttribArrays[attr].ptr = ptr;
        this->dirtyAttribArrays[attr].stride = stride;

        if (dirtyAttribArrays[attr] == attribArrays[attr])
        {
            return;
        }

        this->dirtyFlags |= (1 << DIRTY_VERTEX_ATTRIBUTE_ARRAY);
    }

    void SetTextureFactor(ZunColor factor)
    {
#ifndef __3DS__
        if (this->dirtytTextureFactor != factor)
            this->FlushVertexBuffer();
#else
        // Buffered sprites carry their own color, so fades do not split batches.
        if ((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1)
            if (this->dirtytTextureFactor != factor)
                this->FlushVertexBuffer();
#endif
        this->dirtytTextureFactor = factor;

        if (this->dirtytTextureFactor == this->textureFactor)
        {
            this->dirtyFlags &= ~(1 << DIRTY_TEXTURE_FACTOR);
            return;
        }

        this->dirtyFlags |= 1 << DIRTY_TEXTURE_FACTOR;
    }

    void SetTransformMatrix(TransformMatrix type, const ZunMatrix &matrix)
    {
        std::memcpy(&this->dirtyTransformMatrices[type], &matrix, sizeof(matrix));

        if (!std::memcmp(&this->transformMatrices[type], &matrix, sizeof(matrix)))
        {
            this->dirtyFlags &= ~(1 << (DIRTY_MODEL_MATRIX + (DirtyRenderStateBitShifts)type));
            return;
        }

        this->dirtyFlags |= 1 << (DIRTY_MODEL_MATRIX + (DirtyRenderStateBitShifts)type);
    }

    i32 ExecuteScript(AnmVm *vm);
    void AdvanceChannels(AnmVm *vm);
    i32 TickParticle(AnmVm *vm)
    {
        return TouhouCtr::TickAnimation<AnmOpcode_Stop, AnmOpcode_StopHide>(
            vm->currentInstruction, vm->currentTimeInScript.AsFrames(), vm->pendingInterrupt != 0,
            false, [&] { return ExecuteScript(vm); },
            [&](bool hide) {
                if (hide)
                    vm->flags.isVisible = 0;
                vm->flags.isStopped = 1;
                vm->currentTimeInScript.Decrement(1);
            },
            [&] { AdvanceChannels(vm); });
    }
    ZunResult Draw(const AnmVm *vm);
    int DrawTextToSprite(u32 spriteDstIndex, i32 xPos, i32 yPos, i32 spriteWidth, i32 spriteHeight, i32 fontWidth,
                         i32 fontHeight, ZunColor textColor, ZunColor shadowColor, const char *strToPrint);
    void DrawStringFormat(AnmVm *vm, ZunColor textColor, ZunColor shadowColor, const char *fmt, ...);
    void DrawStringFormat2(AnmVm *vm, ZunColor textColor, ZunColor shadowColor, const char *fmt, ...);
    void DrawVmTextFmt(AnmVm *vm, ZunColor textColor, ZunColor shadowColor, const char *fmt, ...);
    ZunResult DrawNoRotation(const AnmVm *vm);
    ZunResult DrawFacingCamera(const AnmVm *vm);
    ZunResult Draw2(const AnmVm *vm);
#ifdef __3DS__
    const AsciiManagerPopup *DrawScoreRun(AnmVm &vm, const AsciiManagerPopup *first, const AsciiManagerPopup *end);
#endif
    ZunResult Draw3(const AnmVm *vm);
#ifdef __3DS__
    struct StageQuad
    {
        const RawStageQuadBasic *quad;
        const RawStageQuadBasic *next;
        unsigned count;
        ZunVec3 corners[4];
        float anchorX, anchorY;
    };
    struct RotatedBullet
    {
        const AnmVm *vm;
        CtrSpriteTransform::BulletShape *shape;
    };
    void DrawRepeatedSprite(const AnmVm *vm, const ZunVec3 *positions, unsigned count);
    void DrawEffectRun(const AnmVm *const *effects, unsigned count);
    void DrawRotatedRun(const RotatedBullet *bullets, unsigned count);
    void DrawRotatedBullet(const AnmVm *vm, CtrSpriteTransform::BulletShape &shape);
    const RawStageQuadBasic *DrawStageRun(const RawStageQuadBasic *first, AnmVm *vm, StageQuad *shapes,
                                         unsigned capacity, const ZunVec3Raw &instance, const ZunVec3 &camera);
#endif

    void LoadSprite(u32 spriteIdx, const AnmLoadedSprite *sprite);
    ZunResult SetActiveSprite(AnmVm *vm, u32 spriteIdx);

    void ReleaseSurfaces(void);
    ZunResult LoadSurface(i32 surfaceIdx, const char *path);
    void ReleaseSurface(i32 surfaceIdx);
    void FreeSurface(i32 surfaceIdx);
    void CopySurfaceToBackBuffer(i32 surfaceIdx, i32 left, i32 top, i32 x, i32 y);
    void CopySurfaceRectToBackBuffer(i32 surfaceIdx, i32 rectX, i32 rectY, i32 rectLeft, i32 rectTop, i32 width,
                                     i32 height);

    void TranslateRotation(VertexTex1Xyzrhw *param_1, float x, float y, float sine, float cosine, float xOffset,
                           float yOffset);

    void ReleaseAnm(i32 anmIdx);
    ZunResult LoadAnm(i32 anmIdx, const char *path, i32 spriteIdxOffset);
#ifdef __3DS__
    // Boss dialogue replaces ANM files mid-stage. Reading them during stage loading
    // lets LoadAnm adopt the file and texture without SD access or a GPU wait.
    void PrefetchAnm(const char *path);
    void ReleasePrefetchedAnms();
#endif
    void ExecuteAnmIdx(AnmVm *vm, i32 anmFileIdx)
    {
        vm->anmFileIndex = anmFileIdx;
        vm->pos = ZunVec3(0, 0, 0);
        vm->posOffset = ZunVec3(0, 0, 0);
        vm->fontHeight = 15;
        vm->fontWidth = 15;

        this->SetAndExecuteScript(vm, this->scripts[anmFileIdx]);
    }

    void SetRenderStateForVm(const AnmVm *vm);

    void RequestScreenshot()
    {
        this->screenshotTextureId = 3;
        this->screenshotLeft = GAME_REGION_LEFT;
        this->screenshotTop = GAME_REGION_TOP;
        this->screenshotWidth = GAME_REGION_WIDTH;
        this->screenshotHeight = GAME_REGION_HEIGHT;
    }

    static SDL_Surface *LoadToSurfaceWithFormat(const char *filename, SDL_PixelFormatEnum format);
    static u8 *ExtractSurfacePixels(SDL_Surface *src, u8 pixelDepth);
    static void FlipSurface(SDL_Surface *surface);
    void ApplySurfaceToColorBuffer(SDL_Surface *src, const SDL_Rect &srcRect, const SDL_Rect &dstRect);
    // Creates, binds, and set parameters for a new texture
    void CreateTextureObject();
    void UpdateDirtyStates();

    AnmLoadedSprite sprites[2048]{};
    AnmVm virtualMachine{};
    //    GLuint textures[264];
    //    void *imageDataArray[256];
    TextureData textures[264]{};
    i32 maybeLoadedSpriteCount{};
    const AnmRawInstr *scripts[2048]{};
    i32 spriteIndices[2048]{};
    AnmRawEntry *anmFiles[128]{};
    u32 anmFilesSpriteIndexOffsets[128]{};
    SDL_Surface *surfaces[32]{};
#ifdef __3DS__
    GfxTextureHandle surfaceTextures[32]{};
    const char *deferredMenuImages[32]{};
    // Each entry holds a heap ANM file and a renderer texture until LoadAnm takes
    // both or ReleasePrefetchedAnms frees them. Extra prefetches two files.
    struct PrefetchedAnm
    {
        const char *path;
        AnmRawEntry *file;
        GfxTextureHandle texture;
        u32 width, height;
    };
    PrefetchedAnm prefetchedAnms[2]{};
#endif
    //    SDL_Surface *surfacesBis[32];
    //    D3DXIMAGE_INFO surfaceSourceInfo[32];
    // GLuint currentTextureHandle;
    GfxTextureHandle currentTextureHandle{};
    u8 currentBlendMode{};
    ProjectionMode projectionMode{};
    const AnmLoadedSprite *currentSprite{};
    //    IDirect3DVertexBuffer8 *vertexBuffer;
    RenderVertexInfo vertexBufferContents[4]{};
    i32 screenshotTextureId{};
    i32 screenshotLeft{};
    i32 screenshotTop{};
    i32 screenshotWidth{};
    i32 screenshotHeight{};

    // GfxInterface *gfxBackend;

  private:
    ZunResult DrawUnroundedQuad(const AnmVm *vm);
    void PrepareOrthographic(const AnmVm *vm);
    void PrepareSpriteState(const AnmVm *vm, bool setAttributes);
    void PreparePerspective(const AnmVm *vm, bool refreshAttributes);
    ZunResult SubmitPerspective(const AnmVm *vm, const ZunMatrix &world, bool refreshAttributes);
    ZunResult SubmitOrthographic(const AnmVm *vm);
#ifdef __3DS__
    BatchedVertex *ReserveSpriteQuads(unsigned count);
#endif

    bool IsSpriteTransparent(const AnmVm *vm) const
    {
#ifdef __3DS__
        if ((vm->color >> 24) == 0 && dirtyColorOps[COMPONENT_ALPHA] == COLOR_OP_MODULATE)
            return true;
#endif
        return vm->color == 0;
    }
    u32 dirtyFlags{};
    f32 fogNear{};
    f32 fogFar{};
    ZunColor fogColor{};
    bool depthMask{};
    DepthFunc depthFunc{};
    u8 enabledVertexAttributes{};
    VertexAttribArrayState attribArrays[3]{};
    ColorOp colorOps[2]{};
    ZunColor textureFactor{};
    ZunMatrix transformMatrices[4]{};

    f32 dirtyFogNear{};
    f32 dirtyFogFar{};
    ZunColor dirtyFogColor{};
    bool dirtyDepthMask{};
    DepthFunc dirtyDepthFunc{};
    u8 dirtyEnabledVertexAttributes{};
    VertexAttribArrayState dirtyAttribArrays[3]{};
    ColorOp dirtyColorOps[2]{};
    ZunColor dirtytTextureFactor{};
    ZunMatrix dirtyTransformMatrices[4]{};

    ZunMatrix perspectiveMatrixBackup[4]{}; // Replaces matrix stack use for orthographic mode
};

extern AnmManager *g_AnmManager;
