#include <touhou_ctr/Danmaku.hpp>
#include "animation/AnmManager.hpp"
#include <array>
#include "practice/Retry.hpp"
#include "core/FileSystem.hpp"
#include "core/GameErrorContext.hpp"
#include "core/Rng.hpp"
#include "core/Supervisor.hpp"
#include "graphics/TextHelper.hpp"
#include "core/ZunMath.hpp"
#include "core/i18n.hpp"
#include "core/utils.hpp"
#ifdef __3DS__
#include "graphics/AsciiManager.hpp"
#include "gameplay/Stage.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/rendering/BulletAtlas.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/rendering/SpriteTransform.hpp"
#include <touhou_ctr/Profiler.hpp>
#include "platform/3ds/gameplay/GameplayLayout.hpp"
namespace
{
// Translated text needs wider canvases than the PC's 256-pixel text sheets.
constexpr int WidenedTextCanvasWidth = 512;
} // namespace
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <algorithm>
#include <array>
#include <bit>
#include <string>

#include <SDL2/SDL_image.h>
#include <SDL2/SDL_rwops.h>
#include <SDL2/SDL_surface.h>

#ifdef __3DS__
using TouhouCtr::RoundPixel;
// Pixel snapping for the layer being drawn.
static CtrSpriteTransform::PixelGrid DrawGrid()
{
    const auto *renderer = static_cast<CtrRenderer *>(g_GfxBackend);
    return {renderer->SceneScale(), renderer->ScenePixel()};
}
#else
static float RoundPixel(float value)
{
    return std::rintf(value);
}
#endif

static VertexTex1Xyzrhw g_PrimitivesToDrawVertexBuf[4];
static VertexTex1DiffuseXyzrhw g_PrimitivesToDrawNoVertexBuf[4];
static VertexTex1DiffuseXyz g_PrimitivesToDrawUnknown[4];
AnmManager *g_AnmManager;
static std::array<std::string, 128> g_AnmPaths;

static const SDL_PixelFormatEnum g_TextureFormatSDLMapping[6] = {SDL_PIXELFORMAT_UNKNOWN,  SDL_PIXELFORMAT_RGBA32,
                                                                 SDL_PIXELFORMAT_RGBA5551, SDL_PIXELFORMAT_RGB565,
                                                                 SDL_PIXELFORMAT_RGB24,    SDL_PIXELFORMAT_RGBA4444};

static const PixelFormat g_TextureFormatTypeGfxMapping[6] = {
    static_cast<PixelFormat>(0), PIXEL_RGBA, PIXEL_RGBA, PIXEL_RGB, PIXEL_RGB, PIXEL_RGBA};

static const PixelDataType g_TextureFormatTypeMapping[6] = {static_cast<PixelDataType>(0), // ugh
                                                            PIXEL_UNSIGNED_BYTE,           PIXEL_UNSIGNED_SHORT_5_5_5_1,
                                                            PIXEL_UNSIGNED_SHORT_5_6_5,    PIXEL_UNSIGNED_BYTE,
                                                            PIXEL_UNSIGNED_SHORT_4_4_4_4};

static const u8 g_TextureFormatBytesPerPixel[6] = {0, 4, 2, 2, 3, 2};

void AnmManager::CreateTextureObject()
{
    this->currentTextureHandle = g_GfxBackend->CreateTexture();
    g_GfxBackend->BindTexture(this->currentTextureHandle);

    g_GfxBackend->SetTextureFilter();
}

SDL_Surface *AnmManager::LoadToSurfaceWithFormat(const char *filename, SDL_PixelFormatEnum format)
{
    u8 *data;
    SDL_Surface *imageSrcSurface;
    SDL_Surface *imageTargetSurface;
    SDL_RWops *rwData;

    const auto loadedTexture = FileSystem::ReadFile(filename, 0);
    data = loadedTexture.data;

    if (data == NULL)
    {
        return NULL;
    }

    rwData = SDL_RWFromConstMem(data, loadedTexture.size);

    if (rwData == NULL)
    {
        std::free(data);
        return NULL;
    }

    imageSrcSurface = IMG_Load_RW(rwData, 1);
    std::free(data);

    if (imageSrcSurface == NULL)
    {
        return NULL;
    }

    imageTargetSurface = SDL_ConvertSurfaceFormat(imageSrcSurface, format, 0);

    SDL_FreeSurface(imageSrcSurface);

    return imageTargetSurface;
}

u8 *AnmManager::ExtractSurfacePixels(SDL_Surface *src, u8 pixelDepth)
{
    SDL_LockSurface(src);

    const i32 dstPitch = src->w * pixelDepth;
    const i32 srcPitch = src->pitch;

    u8 *pixelData = new u8[dstPitch * src->h];
    u8 *dstPtr = pixelData;
    const u8 *srcPtr = (u8 *)src->pixels;

    for (int i = 0; i < src->h; i++)
    {
        std::memcpy(dstPtr, srcPtr, dstPitch);
        dstPtr += dstPitch;
        srcPtr += srcPitch;
    }

    SDL_UnlockSurface(src);

    return pixelData;
}

void AnmManager::FlipSurface(SDL_Surface *surface)
{
    u8 *copyBuf;
    u8 *highPtr;
    u32 lowIndex;

    if (surface->h < 2)
    {
        return;
    }

    SDL_LockSurface(surface);

    copyBuf = new u8[surface->h / 2 * surface->pitch];

    lowIndex = 0;
    highPtr = ((u8 *)surface->pixels) + (surface->h - 1) * surface->pitch;

    std::memcpy(copyBuf, surface->pixels, surface->h / 2 * surface->pitch);

    for (int i = 0; i < surface->h / 2; i++)
    {
        std::memcpy(((u8 *)surface->pixels) + lowIndex, highPtr, surface->pitch);
        std::memcpy(highPtr, copyBuf + lowIndex, surface->pitch);

        lowIndex += surface->pitch;
        highPtr -= surface->pitch;
    }

    SDL_UnlockSurface(surface);

    delete[] copyBuf;
}

void AnmManager::ReleaseSurfaces(void)
{
    for (i32 idx = 0; idx < ARRAY_SIZE_SIGNED(this->surfaces); idx++)
    {
        ReleaseSurface(idx);
    }
}

void AnmManager::TakeScreenshotIfRequested()
{
    if (this->screenshotTextureId >= 0)
    {
        this->TakeScreenshot(this->screenshotTextureId, this->screenshotLeft, this->screenshotTop,
                             this->screenshotWidth, this->screenshotHeight);
        this->screenshotTextureId = -1;
    }
    return;
}

AnmManager::~AnmManager()
{
    ReleaseSurfaces();
    IMG_Quit();
}

AnmManager::AnmManager()
{
    IMG_Init(IMG_INIT_JPG | IMG_INIT_PNG);

    this->maybeLoadedSpriteCount = 0;

    ClearVertexBuffer();

    for (i32 spriteIndex = 0; spriteIndex < ARRAY_SIZE_SIGNED(this->sprites); spriteIndex++)
    {
        this->sprites[spriteIndex].sourceFileIndex = -1;
    }

    g_PrimitivesToDrawVertexBuf[3].position.w = 1.0;
    g_PrimitivesToDrawVertexBuf[2].position.w = g_PrimitivesToDrawVertexBuf[3].position.w;
    g_PrimitivesToDrawVertexBuf[1].position.w = g_PrimitivesToDrawVertexBuf[2].position.w;
    g_PrimitivesToDrawVertexBuf[0].position.w = g_PrimitivesToDrawVertexBuf[1].position.w;
    g_PrimitivesToDrawVertexBuf[0].textureUV.x = 0.0;
    g_PrimitivesToDrawVertexBuf[0].textureUV.y = 0.0;
    g_PrimitivesToDrawVertexBuf[1].textureUV.x = 1.0;
    g_PrimitivesToDrawVertexBuf[1].textureUV.y = 0.0;
    g_PrimitivesToDrawVertexBuf[2].textureUV.x = 0.0;
    g_PrimitivesToDrawVertexBuf[2].textureUV.y = 1.0;
    g_PrimitivesToDrawVertexBuf[3].textureUV.x = 1.0;
    g_PrimitivesToDrawVertexBuf[3].textureUV.y = 1.0;

    g_PrimitivesToDrawNoVertexBuf[3].position.w = 1.0;
    g_PrimitivesToDrawNoVertexBuf[2].position.w = g_PrimitivesToDrawNoVertexBuf[3].position.w;
    g_PrimitivesToDrawNoVertexBuf[1].position.w = g_PrimitivesToDrawNoVertexBuf[2].position.w;
    g_PrimitivesToDrawNoVertexBuf[0].position.w = g_PrimitivesToDrawNoVertexBuf[1].position.w;
    g_PrimitivesToDrawNoVertexBuf[0].textureUV.x = 0.0;
    g_PrimitivesToDrawNoVertexBuf[0].textureUV.y = 0.0;
    g_PrimitivesToDrawNoVertexBuf[1].textureUV.x = 1.0;
    g_PrimitivesToDrawNoVertexBuf[1].textureUV.y = 0.0;
    g_PrimitivesToDrawNoVertexBuf[2].textureUV.x = 0.0;
    g_PrimitivesToDrawNoVertexBuf[2].textureUV.y = 1.0;
    g_PrimitivesToDrawNoVertexBuf[3].textureUV.x = 1.0;
    g_PrimitivesToDrawNoVertexBuf[3].textureUV.y = 1.0;

    this->currentBlendMode = 0;
    this->screenshotTextureId = -1;
    this->projectionMode = PROJECTION_MODE_PERSPECTIVE;

    this->dirtyFlags = 0;

    for (u32 i = 0; i < ARRAY_SIZE_SIGNED(this->transformMatrices); i++)
    {
        transformMatrices[i].Identity();
        dirtyTransformMatrices[i].Identity();
    }
}

void AnmManager::SetupVertexBuffer()
{
    this->vertexBufferContents[2].position.x = -128;
    this->vertexBufferContents[0].position.x = -128;
    this->vertexBufferContents[3].position.x = 128;
    this->vertexBufferContents[1].position.x = 128;

    this->vertexBufferContents[1].position.y = -128;
    this->vertexBufferContents[0].position.y = -128;
    this->vertexBufferContents[3].position.y = 128;
    this->vertexBufferContents[2].position.y = 128;

    this->vertexBufferContents[3].position.z = 0;
    this->vertexBufferContents[2].position.z = 0;
    this->vertexBufferContents[1].position.z = 0;
    this->vertexBufferContents[0].position.z = 0;

    this->vertexBufferContents[2].textureUV.x = 0;
    this->vertexBufferContents[0].textureUV.x = 0;
    this->vertexBufferContents[3].textureUV.x = 1;
    this->vertexBufferContents[1].textureUV.x = 1;
    this->vertexBufferContents[1].textureUV.y = 0;
    this->vertexBufferContents[0].textureUV.y = 0;
    this->vertexBufferContents[3].textureUV.y = 1;
    this->vertexBufferContents[2].textureUV.y = 1;

    g_PrimitivesToDrawUnknown[0].position = this->vertexBufferContents[0].position;
    g_PrimitivesToDrawUnknown[1].position = this->vertexBufferContents[1].position;
    g_PrimitivesToDrawUnknown[2].position = this->vertexBufferContents[2].position;
    g_PrimitivesToDrawUnknown[3].position = this->vertexBufferContents[3].position;

    g_PrimitivesToDrawUnknown[0].textureUV.x = this->vertexBufferContents[0].textureUV.x;
    g_PrimitivesToDrawUnknown[0].textureUV.y = this->vertexBufferContents[0].textureUV.y;
    g_PrimitivesToDrawUnknown[1].textureUV.x = this->vertexBufferContents[1].textureUV.x;
    g_PrimitivesToDrawUnknown[1].textureUV.y = this->vertexBufferContents[1].textureUV.y;
    g_PrimitivesToDrawUnknown[2].textureUV.x = this->vertexBufferContents[2].textureUV.x;
    g_PrimitivesToDrawUnknown[2].textureUV.y = this->vertexBufferContents[2].textureUV.y;
    g_PrimitivesToDrawUnknown[3].textureUV.x = this->vertexBufferContents[3].textureUV.x;
    g_PrimitivesToDrawUnknown[3].textureUV.y = this->vertexBufferContents[3].textureUV.y;

    if (((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1) == 0)
    {
        this->SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(*vertexBufferContents),
                                  &this->vertexBufferContents[0].position);
        this->SetAttributePointer(VERTEX_ARRAY_TEX_COORD, sizeof(*vertexBufferContents),
                                  &this->vertexBufferContents[0].textureUV);
    }
}

ZunResult AnmManager::LoadTexture(i32 textureIdx, const char *textureName, i32 textureFormat, ZunColor colorKey)
{
    u8 *rawTextureData;
    SDL_Surface *textureSurface;

    ReleaseTexture(textureIdx);

    if (((g_Supervisor.cfg.opts >> GCOS_FORCE_16BIT_COLOR_MODE) & 1) != 0)
    {
        if (g_TextureFormatSDLMapping[textureFormat] == SDL_PIXELFORMAT_RGBA32 ||
            g_TextureFormatSDLMapping[textureFormat] == SDL_PIXELFORMAT_UNKNOWN)
        {
            textureFormat = TEX_FMT_A4R4G4B4;
        }
        else if (g_TextureFormatSDLMapping[textureFormat] == SDL_PIXELFORMAT_RGB24)
        {
            textureFormat = TEX_FMT_R5G6B5;
        }
    }

    textureSurface = LoadToSurfaceWithFormat(textureName, g_TextureFormatSDLMapping[textureFormat]);

    if (!textureSurface)
        return ZUN_ERROR;

    // Some ANM headers report dimensions different from the loaded texture.
    const AnmRawEntry *entry = this->anmFiles[textureIdx];
    if (textureSurface->w != entry->width || textureSurface->h != entry->height)
    {
        SDL_Surface *textureSurface2 = SDL_CreateRGBSurfaceWithFormat(0, entry->width, entry->height,
                                                                      g_TextureFormatBytesPerPixel[textureFormat] * 8,
                                                                      g_TextureFormatSDLMapping[textureFormat]);
        SDL_Rect srcRect = {0, 0, textureSurface->w, textureSurface->h};
        SDL_Rect dstRect = {0, 0, entry->width, entry->height};
        SDL_BlitScaled(textureSurface, &srcRect, textureSurface2, &dstRect);
        SDL_FreeSurface(textureSurface);
        textureSurface = textureSurface2;
    }

    if (textureSurface == NULL)
    {
        return ZUN_ERROR;
    }

    CreateTextureObject();

    while (g_GfxBackend->HasError())
    {
    }

    rawTextureData = ExtractSurfacePixels(textureSurface, g_TextureFormatBytesPerPixel[textureFormat]);

    this->textures[textureIdx].handle = this->currentTextureHandle;
    this->textures[textureIdx].textureData = rawTextureData;
    this->textures[textureIdx].width = textureSurface->w;
    this->textures[textureIdx].height = textureSurface->h;
    this->textures[textureIdx].format = textureFormat;

    g_GfxBackend->SetTextureImage(textureSurface->w, textureSurface->h, g_TextureFormatTypeGfxMapping[textureFormat],
                                  g_TextureFormatTypeMapping[textureFormat], rawTextureData);

    SDL_FreeSurface(textureSurface);

    if (g_GfxBackend->HasError())
    {
        ReleaseTexture(textureIdx);

        return ZUN_ERROR;
    }

    return ZUN_SUCCESS;
}

ZunResult AnmManager::LoadTextureAlphaChannel(i32 textureIdx, const char *textureName, i32 textureFormat,
                                              ZunColor colorKey)
{
    SDL_Surface *alphaSurface;
    TextureData *textureDesc;

    u8 *dstData;
    const u8 *srcData;
    u8 *dstData8;
    const u8 *srcData8;
    u16 *dstData16;
    const u16 *srcData16;
    u32 x;
    u32 y;

    textureDesc = this->textures + textureIdx;

    if (textureDesc->format != TEX_FMT_A8R8G8B8 && textureDesc->format != TEX_FMT_A4R4G4B4 &&
        textureDesc->format != TEX_FMT_A1R5G5B5)
    {
        g_GameErrorContext.Fatal(TH_ERR_ANMMANAGER_UNK_TEX_FORMAT);
        return ZUN_ERROR;
    }

    alphaSurface = LoadToSurfaceWithFormat(textureName, g_TextureFormatSDLMapping[textureFormat]);

    if (alphaSurface == NULL)
    {
        return ZUN_ERROR;
    }

    SDL_LockSurface(alphaSurface);

    dstData = (u8 *)textureDesc->textureData;
    srcData = (u8 *)alphaSurface->pixels;

    switch (textureDesc->format)
    {
    case TEX_FMT_A8R8G8B8:
        dstData8 = dstData;
        for (y = 0; y < textureDesc->height; y++)
        {
            srcData8 = srcData + alphaSurface->pitch * y;

            for (x = 0; x < textureDesc->width; x++, srcData8 += 4, dstData8 += 4)
            {
                dstData8[3] = srcData8[0];
            }
        }
        break;

        // The dereferences here make the assumption that rows are 16-bit aligned. With SDL, this is guaranteed

    case TEX_FMT_A1R5G5B5:
        dstData16 = (u16 *)dstData;
        for (y = 0; y < textureDesc->height; y++)
        {
            srcData16 = (u16 *)(srcData + alphaSurface->pitch * y);

            for (x = 0; x < textureDesc->width; x++, srcData16++, dstData16++)
            {
                *dstData16 &= 0xfffe;
                *dstData16 |= (*srcData16 & 0x8000) >> 15;
            }
        }
        break;

    case TEX_FMT_A4R4G4B4:
        dstData16 = (u16 *)dstData;
        for (y = 0; y < textureDesc->height; y++)
        {
            srcData16 = (u16 *)(srcData + alphaSurface->pitch * y);

            for (x = 0; x < textureDesc->width; x++, srcData16++, dstData16++)
            {
                *dstData16 &= 0xfff0;
                *dstData16 |= (*srcData16 & 0xf000) >> 12;
            }
        }
        break;
    }

    SDL_UnlockSurface(alphaSurface);
    SDL_FreeSurface(alphaSurface);

    this->SetCurrentTexture(this->textures[textureIdx].handle);
    g_GfxBackend->SetTextureImage(textureDesc->width, textureDesc->height, PIXEL_RGBA,
                                  g_TextureFormatTypeMapping[textureFormat], textureDesc->textureData);

    return ZUN_SUCCESS;
}

ZunResult AnmManager::CreateEmptyTexture(i32 textureIdx, u32 width, u32 height, i32 textureFormat)
{
    CreateTextureObject();

    this->textures[textureIdx].handle = this->currentTextureHandle;
    this->textures[textureIdx].width = BitCeil(width);
    this->textures[textureIdx].height = BitCeil(height);
    this->textures[textureIdx].format = textureFormat;

    g_GfxBackend->SetTextureImage(textures[textureIdx].width, textures[textureIdx].height,
                                  g_TextureFormatTypeGfxMapping[textureFormat],
                                  g_TextureFormatTypeMapping[textureFormat], NULL);

    return ZUN_SUCCESS;
}

ZunResult AnmManager::LoadAnm(i32 anmIdx, const char *path, i32 spriteIdxOffset)
{
    const bool reuse = Practice::Retry::Restoring() && this->anmFiles[anmIdx] && g_AnmPaths[anmIdx] == path &&
                       this->anmFilesSpriteIndexOffsets[anmIdx] == u32(spriteIdxOffset);
#ifdef __3DS__
    PrefetchedAnm prefetched{};
#endif
    if (!reuse)
    {
        this->ReleaseAnm(anmIdx);
#ifdef __3DS__
        for (auto &entry : prefetchedAnms)
            if (entry.path && std::strcmp(entry.path, path) == 0)
            {
                prefetched = entry;
                entry = {};
            }
        this->anmFiles[anmIdx] = prefetched.file ? prefetched.file : (AnmRawEntry *)FileSystem::ReadFile(path, 0).data;
#else
        this->anmFiles[anmIdx] = (AnmRawEntry *)FileSystem::ReadFile(path, 0).data;
#endif
    }

    AnmRawEntry *anm = this->anmFiles[anmIdx];

    if (anm == NULL)
    {
        g_GameErrorContext.Fatal(TH_ERR_ANMMANAGER_SPRITE_CORRUPTED, path);
        return ZUN_ERROR;
    }

    anm->textureIdx = anmIdx;

    const char *anmName = (char *)((u8 *)anm + anm->nameOffset);

#ifdef __3DS__
    // Widen text canvases before fitting translated playfield text. OG mode keeps the PC
    // playfield canvas, whose layout the PC text code depends on.
    const bool playfieldText = *anmName == '@' && std::strcmp(path, "data/text.anm") == 0;
    const bool playfieldTextCanvas =
        playfieldText && (!CtrLayout::Original() || g_Supervisor.curState == SUPERVISOR_STATE_RESULTSCREEN);
    const bool musicTextCanvas =
        *anmName == '@' && (std::strcmp(path, "data/music01.anm") == 0 || std::strcmp(path, "data/music02.anm") == 0);
    if (playfieldText || musicTextCanvas)
        anm->format = TEX_FMT_A8R8G8B8;
    if (playfieldTextCanvas)
    {
        anm->width = WidenedTextCanvasWidth;
        anm->height = 1024;
    }
    else if (musicTextCanvas)
    {
        anm->width = WidenedTextCanvasWidth;
        anm->height = 512;
    }
#endif

    // Use ARGB when an ANM texture format is unspecified.
    if (anm->format == TEX_FMT_UNKNOWN)
    {
        anm->format = TEX_FMT_A8R8G8B8;
    }

    if (reuse && *anmName == '@')
        this->ReleaseTexture(anm->textureIdx);
    if (!reuse || *anmName == '@')
    {
        bool prepared = false;
#ifdef __3DS__
        if (*anmName != '@')
        {
            auto &texture = textures[anmIdx];
            if (prefetched.texture.id)
            {
                texture.handle = prefetched.texture;
                texture.width = prefetched.width;
                texture.height = prefetched.height;
            }
            else
                texture.handle =
                    static_cast<CtrRenderer *>(g_GfxBackend)->LoadPreparedTexture(path, texture.width, texture.height);
            prepared = texture.handle != 0;
            if (prepared)
                texture.format = anm->format;
        }
#endif
        if (prepared)
        {
        }
        else if (*anmName == '@')
        {
            this->CreateEmptyTexture(anm->textureIdx, anm->width, anm->height, anm->format);
        }
        else if (this->LoadTexture(anm->textureIdx, anmName, anm->format, anm->colorKey) != ZUN_SUCCESS)
        {
            g_GameErrorContext.Fatal(TH_ERR_ANMMANAGER_TEXTURE_CORRUPTED, anmName);
            return ZUN_ERROR;
        }

        if (!prepared && anm->alphaNameOffset != 0)
        {
            anmName = (char *)((u8 *)anm + anm->alphaNameOffset);
            if (this->LoadTextureAlphaChannel(anm->textureIdx, anmName, anm->format, anm->colorKey) != ZUN_SUCCESS)
            {
                g_GameErrorContext.Fatal(TH_ERR_ANMMANAGER_TEXTURE_CORRUPTED, anmName);
                return ZUN_ERROR;
            }
        }
    }

    anm->spriteIdxOffset = spriteIdxOffset;

    const LE<u32> *curSpriteOffset = anm->spriteOffsets;

    i32 index;
    const AnmRawSprite *rawSprite;

    for (index = 0; index < this->anmFiles[anmIdx]->numSprites; index++, curSpriteOffset++)
    {
        rawSprite = (AnmRawSprite *)((u8 *)anm + *curSpriteOffset);

        AnmLoadedSprite loadedSprite;
        loadedSprite.sourceFileIndex = this->anmFiles[anmIdx]->textureIdx;
        loadedSprite.startPixelInclusive.x = rawSprite->offset.x;
        loadedSprite.startPixelInclusive.y = rawSprite->offset.y;
        loadedSprite.endPixelInclusive.x = rawSprite->offset.x + rawSprite->size.x;
#ifdef __3DS__
        if (playfieldTextCanvas || musicTextCanvas)
            loadedSprite.endPixelInclusive.x = anm->width;
        // The English Point label fills the free space beside the original single-character cell.
        if (std::strcmp(path, "data/front.anm") == 0 && CtrSettings::English() && rawSprite->id == 20)
            loadedSprite.endPixelInclusive.x = loadedSprite.startPixelInclusive.x + 48;
#endif
        loadedSprite.endPixelInclusive.y = rawSprite->offset.y + rawSprite->size.y;
#ifdef __3DS__
        if (playfieldTextCanvas)
        {
            // Give aliased text sprites separate rows to prevent overwrites.
            const int id = rawSprite->id;
            int row = 0, height = 32;
            if (id == 0)
            {
                row = 0;
                height = 64;
            }
            else if (id <= 4)
            {
                row = 64 + (id - 1) * 24;
                height = 24;
            }
            else if (id == 5)
            {
                row = 160;
                height = 64;
            }
            else if (id <= 7)
            {
                row = 224 + (id - 6) * 96;
                height = 96;
            }
            else if (id <= 12)
            {
                row = 416 + (id - 8) * 48;
                height = 48;
            }
            else
            {
                row = 656 + (id - 13) * 32;
                height = 32;
            }
            loadedSprite.startPixelInclusive.y = row;
            loadedSprite.endPixelInclusive.y = row + height;
        }
        else if (musicTextCanvas)
        {
            loadedSprite.startPixelInclusive.y = rawSprite->id * 32;
            loadedSprite.endPixelInclusive.y = loadedSprite.startPixelInclusive.y + 32;
        }
#endif
        loadedSprite.textureWidth = (float)anm->width;
        loadedSprite.textureHeight = (float)anm->height;
        this->LoadSprite(rawSprite->id + spriteIdxOffset, &loadedSprite);
    }

#ifdef __3DS__
    if (anmIdx == ANM_FILE_BULLET3 || anmIdx == ANM_FILE_BULLET4)
    {
        auto *texture = static_cast<CtrRenderer *>(g_GfxBackend)->TextureImage(textures[anmIdx].handle);
        if (texture)
            CtrGraphics::PadBulletAtlas(*texture, *anm, sprites + spriteIdxOffset, reuse);
    }
    if (anmIdx == ANM_FILE_ASCII || anmIdx == ANM_FILE_STAGEBG || anmIdx == ANM_FILE_PLAYER ||
        anmIdx == ANM_FILE_BULLET3 || anmIdx == ANM_FILE_BULLET4)
        static_cast<CtrRenderer *>(g_GfxBackend)->RequestTexturePromotion();
#endif

    for (index = 0; index < anm->numScripts; index++, curSpriteOffset += 2)
    {
        this->scripts[curSpriteOffset[0] + spriteIdxOffset] = (AnmRawInstr *)((u8 *)anm + curSpriteOffset[1]);
        this->spriteIndices[curSpriteOffset[0] + spriteIdxOffset] = spriteIdxOffset;
    }

    this->anmFilesSpriteIndexOffsets[anmIdx] = spriteIdxOffset;
    g_AnmPaths[anmIdx] = path;

    return ZUN_SUCCESS;
}

void AnmManager::ReleaseAnm(i32 anmIdx)
{
    if (Practice::Retry::Releasing())
        return;
    if (this->anmFiles[anmIdx] != NULL)
    {
        const LE<i32> *spriteIdx;
        i32 i;
        i32 spriteIdxOffset = this->anmFilesSpriteIndexOffsets[anmIdx];
        const LE<u32> *byteOffset = this->anmFiles[anmIdx]->spriteOffsets;
        for (i = 0; i < this->anmFiles[anmIdx]->numSprites; i++, byteOffset++)
        {
            spriteIdx = (LE<i32> *)((u8 *)this->anmFiles[anmIdx] + *byteOffset);
            memset(&this->sprites[*spriteIdx + spriteIdxOffset], 0,
                   sizeof(this->sprites[*spriteIdx + spriteIdxOffset]));
            this->sprites[*spriteIdx + spriteIdxOffset].sourceFileIndex = -1;
        }

        for (i = 0; i < this->anmFiles[anmIdx]->numScripts; i++, byteOffset += 2)
        {
            this->scripts[*byteOffset + spriteIdxOffset] = NULL;
            this->spriteIndices[*byteOffset + spriteIdxOffset] = 0;
        }
        this->anmFilesSpriteIndexOffsets[anmIdx] = 0;
        const AnmRawEntry *entry = this->anmFiles[anmIdx];
        this->ReleaseTexture(entry->textureIdx);
        AnmRawEntry *anmFilePtr = this->anmFiles[anmIdx];
        free(anmFilePtr);
        this->anmFiles[anmIdx] = 0;
        g_AnmPaths[anmIdx].clear();
        this->currentBlendMode = 0xff;
        this->currentTextureHandle = 0;
    }
}

#ifdef __3DS__
void AnmManager::PrefetchAnm(const char *path)
{
    PrefetchedAnm *slot = nullptr;
    for (auto &entry : prefetchedAnms)
    {
        if (entry.path && std::strcmp(entry.path, path) == 0)
            return;
        if (!entry.path && !slot)
            slot = &entry;
    }
    if (!slot)
        return;
    auto *file = (AnmRawEntry *)FileSystem::ReadFile(path, 0).data;
    if (!file)
        return;
    // Text canvases start empty, so they have no prepared texture.
    if (*((const char *)file + file->nameOffset) == '@')
    {
        free(file);
        return;
    }
    u32 width, height;
    const auto texture = static_cast<CtrRenderer *>(g_GfxBackend)->LoadPreparedTexture(path, width, height);
    if (!texture.id)
    {
        free(file);
        return;
    }
    *slot = {path, file, texture, width, height};
}

void AnmManager::ReleasePrefetchedAnms()
{
    for (auto &entry : prefetchedAnms)
    {
        if (!entry.path)
            continue;
        g_GfxBackend->DeleteTexture(entry.texture);
        free(entry.file);
        entry = {};
    }
}
#endif

void AnmManager::ReleaseTexture(i32 textureIdx)
{
    if (this->textures[textureIdx].handle != 0)
    {
        if (this->currentTextureHandle == this->textures[textureIdx].handle)
        {
            this->currentTextureHandle = 0;
        }

        g_GfxBackend->DeleteTexture(this->textures[textureIdx].handle);

        this->textures[textureIdx].handle = 0;
    }

    delete[] this->textures[textureIdx].textureData;
    this->textures[textureIdx].textureData = NULL;
}

static float SpriteInset(const AnmLoadedSprite &frame)
{
#ifdef __3DS__
    // Linear filtering at a cell boundary mixes in the adjacent animation
    // frame. Keep moving sprites inside their first and last texel centers.
    // Stage tiles, text and scrolling backgrounds need their full UV span.
    switch (frame.sourceFileIndex)
    {
    case ANM_FILE_PLAYER:
    case ANM_FILE_BULLET3:
    case ANM_FILE_BULLET4:
    case ANM_FILE_ENEMY:
    case ANM_FILE_ENEMY2:
        return 0.5f;
    }
#endif
    return 0.0f;
}

void AnmManager::LoadSprite(u32 spriteIdx, const AnmLoadedSprite *sprite)
{
    this->sprites[spriteIdx] = *sprite;
    this->sprites[spriteIdx].spriteId = this->maybeLoadedSpriteCount++;

    auto &frame = sprites[spriteIdx];
    const float inset = SpriteInset(frame);
    frame.uvStart.x = (frame.startPixelInclusive.x + inset) / frame.textureWidth;
    frame.uvEnd.x = (frame.endPixelInclusive.x - inset) / frame.textureWidth;
    frame.uvStart.y = (frame.startPixelInclusive.y + inset) / frame.textureHeight;
    frame.uvEnd.y = (frame.endPixelInclusive.y - inset) / frame.textureHeight;

    frame.widthPx = frame.endPixelInclusive.x - frame.startPixelInclusive.x;
    frame.heightPx = frame.endPixelInclusive.y - frame.startPixelInclusive.y;
}

static inline void SelectSprite(AnmVm &vm, const AnmLoadedSprite &sprite, u32 index)
{
    vm.activeSpriteIndex = (i16)index;
    vm.sprite = &sprite;
    vm.matrix.m[0][0] = sprite.widthPx / sprite.textureWidth;
    vm.matrix.m[1][1] = sprite.heightPx / sprite.textureHeight;
}

ZunResult AnmManager::SetActiveSprite(AnmVm *vm, u32 sprite_index)
{
    if (sprites[sprite_index].sourceFileIndex < 0)
        return ZUN_ERROR;
    vm->matrix.Identity();
    SelectSprite(*vm, sprites[sprite_index], sprite_index);
    return ZUN_SUCCESS;
}

#ifdef __3DS__
// Static pickup scripts select a frame, optionally set opacity, then finish
// immediately. Initialize already supplied the identity matrix and clock.
static bool StartStaticSprite(AnmManager &manager, AnmVm &vm, const AnmRawInstr *script)
{
    if (script->opcode != AnmOpcode_SetActiveSprite || script->argsCount != 4 || script->time != 0)
        return false;
    const auto *next = reinterpret_cast<const AnmRawInstr *>(script->args + 1);
    const bool hasAlpha = next->opcode == AnmOpcode_SetAlpha && next->argsCount == 4 && next->time == 0;
    const auto *end = hasAlpha ? reinterpret_cast<const AnmRawInstr *>(next->args + 1) : next;
    if (end->opcode != AnmOpcode_ExitHide || end->time != 0)
        return false;
    const u32 index = manager.spriteIndices[vm.anmFileIndex] + script->args[0];
    if (index >= std::size(manager.sprites) || manager.sprites[index].sourceFileIndex < 0)
        return false;
    SelectSprite(vm, manager.sprites[index], index);
    vm.flags.isVisible = 1;
    vm.timeOfLastSpriteSet = 0;
    if (hasAlpha)
        COLOR_SET_COMPONENT(vm.color, COLOR_ALPHA_BYTE_IDX, next->args[0] & 0xff);
    vm.currentInstruction = nullptr;
    return true;
}

void AnmManager::PrepareStaticSprite(AnmVm &vm, i32 scriptIndex)
{
    vm.Initialize();
    vm.anmFileIndex = scriptIndex;
    vm.beginingOfScript = scripts[scriptIndex];
    if (!vm.beginingOfScript || !StartStaticSprite(*this, vm, vm.beginingOfScript))
        vm.sprite = nullptr;
}
#endif

void AnmManager::SetAndExecuteScript(AnmVm *vm, const AnmRawInstr *beginingOfScript)
{
    ZunTimer *timer;

    vm->flags.flip = 0;
    vm->Initialize();
    vm->beginingOfScript = beginingOfScript;
    vm->currentInstruction = vm->beginingOfScript;

    timer = &(vm->currentTimeInScript);
    timer->current = 0;
    timer->subFrame = 0.0;
    timer->previous = -999;

    vm->flags.isVisible = 0;
    if (beginingOfScript)
    {
#ifdef __3DS__
        if (StartStaticSprite(*this, *vm, beginingOfScript))
            return;
#endif
        this->ExecuteScript(vm);
    }
}

void AnmManager::SetRenderStateForVm(const AnmVm *vm)
{
    if (this->currentBlendMode != vm->flags.blendMode)
    {
        this->FlushVertexBuffer();
        this->currentBlendMode = vm->flags.blendMode;
        if (this->currentBlendMode == AnmVmBlendMode_InvSrcAlpha)
        {
            g_GfxBackend->SetBlendMode(BLEND_INV_SRC_ALPHA);
        }
        else
        {
            g_GfxBackend->SetBlendMode(BLEND_ONE);
        }
    }

    if (((g_Supervisor.cfg.opts >> GCOS_USE_D3D_HW_TEXTURE_BLENDING) & 1) == 0)
    {
        this->SetColorOp(COMPONENT_RGB, (ColorOp)vm->flags.colorOp);
    }

    if (((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1) == 0)
    {
        this->SetTextureFactor(vm->color);
    }
    else
    {
        g_PrimitivesToDrawNoVertexBuf[0].diffuse = vm->color;
        g_PrimitivesToDrawNoVertexBuf[1].diffuse = vm->color;
        g_PrimitivesToDrawNoVertexBuf[2].diffuse = vm->color;
        g_PrimitivesToDrawNoVertexBuf[3].diffuse = vm->color;
        g_PrimitivesToDrawUnknown[0].diffuse = vm->color;
        g_PrimitivesToDrawUnknown[1].diffuse = vm->color;
        g_PrimitivesToDrawUnknown[2].diffuse = vm->color;
        g_PrimitivesToDrawUnknown[3].diffuse = vm->color;
    }

    this->SetDepthMask(!vm->flags.zWriteDisable);

    return;
}

void AnmManager::UpdateDirtyStates()
{
    while (this->dirtyFlags != 0)
    {
        u32 currFlagIndex = CountrZero(this->dirtyFlags);
        this->dirtyFlags &= ~(1 << currFlagIndex);

        switch (currFlagIndex)
        {
        case DIRTY_FOG:
            if (this->dirtyFogNear != this->fogNear || this->dirtyFogFar != this->fogFar)
            {
                this->fogNear = this->dirtyFogNear;
                this->fogFar = this->dirtyFogFar;
                g_GfxBackend->SetFogRange(this->fogNear, this->fogFar);
            }

            if (this->dirtyFogColor != this->fogColor)
            {
                this->fogColor = this->dirtyFogColor;
                g_GfxBackend->SetFogColor(this->fogColor);
            }

            break;
        case DIRTY_DEPTH_CONFIG:
            if (this->dirtyDepthMask != this->depthMask)
            {
                this->depthMask = this->dirtyDepthMask;
                g_GfxBackend->SetDepthMask(this->depthMask);
            }

            if (this->dirtyDepthFunc != this->depthFunc)
            {
                this->depthFunc = this->dirtyDepthFunc;

                g_GfxBackend->SetDepthFunc(this->depthFunc);
            }

            break;
        case DIRTY_VERTEX_ATTRIBUTE_ENABLE: {
            u8 changedAttributes = this->dirtyEnabledVertexAttributes ^ this->enabledVertexAttributes;
            this->enabledVertexAttributes = this->dirtyEnabledVertexAttributes;

            while (changedAttributes != 0)
            {
                u8 currBit = CountrZero(changedAttributes);
                g_GfxBackend->ToggleVertexAttribute(changedAttributes & (1 << currBit),
                                                    this->enabledVertexAttributes & (1 << currBit));
                changedAttributes &= ~(1 << currBit);
            }

            break;
        }
        case DIRTY_VERTEX_ATTRIBUTE_ARRAY:
            for (u32 i = 0; i < 3; i++)
            {
                if (attribArrays[i] == dirtyAttribArrays[i])
                {
                    continue;
                }

                this->attribArrays[i] = this->dirtyAttribArrays[i];

                g_GfxBackend->SetAttributePointer((VertexAttributeArrays)i, this->attribArrays[i].stride,
                                                  this->attribArrays[i].ptr);
            }

            break;
        case DIRTY_COLOR_OP:
            for (u32 i = 0; i < 2; i++)
            {
                if (this->colorOps[i] == this->dirtyColorOps[i])
                {
                    continue;
                }

                this->colorOps[i] = this->dirtyColorOps[i];

                g_GfxBackend->SetColorOp((TextureOpComponent)i, this->colorOps[i]);
            }

            break;
        case DIRTY_TEXTURE_FACTOR:
            this->textureFactor = this->dirtytTextureFactor;
            g_GfxBackend->SetTextureFactor(this->textureFactor);
            break;
        case DIRTY_MODEL_MATRIX:
        case DIRTY_VIEW_MATRIX:
        case DIRTY_PROJECTION_MATRIX:
        case DIRTY_TEXTURE_MATRIX:
            std::memcpy(&this->transformMatrices[currFlagIndex - DIRTY_MODEL_MATRIX],
                        &this->dirtyTransformMatrices[currFlagIndex - DIRTY_MODEL_MATRIX],
                        sizeof(*this->transformMatrices));
            g_GfxBackend->SetTransformMatrix((TransformMatrix)(currFlagIndex - DIRTY_MODEL_MATRIX),
                                             this->transformMatrices[currFlagIndex - DIRTY_MODEL_MATRIX]);
        }
    }
}

#ifdef __3DS__
namespace
{
// Widened canvases give each text sprite a tall row; draw only the rendered text height.
bool NeedsTextHeight(const AnmVm *vm)
{
    return vm->ctrTextHeight > 0 && vm->sprite && vm->sprite->textureWidth == WidenedTextCanvasWidth &&
           vm->sprite->heightPx != vm->ctrTextHeight;
}
ZunResult DrawSizedText(AnmManager *manager, const AnmVm *source, ZunResult (AnmManager::*draw)(const AnmVm *))
{
    auto vm = *source;
    auto sprite = *source->sprite;
    sprite.heightPx = source->ctrTextHeight;
    sprite.uvEnd.y = (sprite.startPixelInclusive.y + sprite.heightPx) / sprite.textureHeight;
    vm.sprite = &sprite;
    const auto result = (manager->*draw)(&vm);
    manager->SetCurrentSprite(nullptr);
    return result;
}
} // namespace
#endif

template <class Point>
static inline bool OutsideViewport(const Point &a, const Point &b, const Point &c, const Point &d)
{
    return TouhouCtr::OutsideViewport(g_Supervisor.viewport, a, b, c, d);
}

ZunResult AnmManager::DrawUnroundedQuad(const AnmVm *vm)
{
    const auto &vertices = g_PrimitivesToDrawVertexBuf;
    const auto &a = vertices[0].position;
    const auto &b = vertices[1].position;
    const auto &c = vertices[2].position;
    const auto &d = vertices[3].position;
    if (OutsideViewport(a, b, c, d))
        return ZUN_SUCCESS;

    for (auto &vertex : g_PrimitivesToDrawVertexBuf)
        vertex.position.z = vm->pos.z;
    return SubmitOrthographic(vm);
}

static inline void UpdateSpriteUV(const AnmVm *vm)
{
    const auto start = vm->sprite->uvStart + vm->uvScrollPos;
    const auto end = vm->sprite->uvEnd + vm->uvScrollPos;
    g_PrimitivesToDrawVertexBuf[0].textureUV = start;
    g_PrimitivesToDrawVertexBuf[1].textureUV = {end.x, start.y};
    g_PrimitivesToDrawVertexBuf[2].textureUV = {start.x, end.y};
    g_PrimitivesToDrawVertexBuf[3].textureUV = end;
}

inline void AnmManager::PrepareSpriteState(const AnmVm *vm, bool setAttributes)
{
    const auto options = g_Supervisor.cfg.opts;
    const bool buffered = !(options & (1u << GCOS_DONT_USE_VERTEX_BUF));
    if (setAttributes)
    {
        const u8 attributes = buffered ? VERTEX_ATTR_TEX_COORD : VERTEX_ATTR_TEX_COORD | VERTEX_ATTR_DIFFUSE;
        if (dirtyEnabledVertexAttributes != attributes)
            SetVertexAttributes(attributes);
    }

#ifdef __3DS__
    // A queued depth change already applies to the entire batch, even
    // before the backend receives it at flush time.
    if (buffered && (options & (1u << GCOS_USE_D3D_HW_TEXTURE_BLENDING)) &&
        currentBlendMode == vm->flags.blendMode && dirtyDepthMask == !vm->flags.zWriteDisable &&
        (dirtyDepthMask == depthMask || (dirtyFlags & (1u << DIRTY_DEPTH_CONFIG))))
    {
        if (dirtytTextureFactor != vm->color)
            SetTextureFactor(vm->color);
        return;
    }
#endif
    SetRenderStateForVm(vm);
}

void AnmManager::PrepareOrthographic(const AnmVm *vm)
{
    if (this->currentSprite != vm->sprite)
    {
        this->currentSprite = vm->sprite;
        UpdateSpriteUV(vm);
        this->SetCurrentTexture(this->textures[vm->sprite->sourceFileIndex].handle);
    }

    PrepareSpriteState(vm, true);
    this->SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);
}

ZunResult AnmManager::SubmitOrthographic(const AnmVm *vm)
{
    PrepareOrthographic(vm);

    if (((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1) == 0)
    {
        this->AddSpriteToDrawBuffer(g_PrimitivesToDrawVertexBuf);
    }
    else
    {
        g_PrimitivesToDrawNoVertexBuf[0].position.x = g_PrimitivesToDrawVertexBuf[0].position.x;
        g_PrimitivesToDrawNoVertexBuf[0].position.y = g_PrimitivesToDrawVertexBuf[0].position.y;
        g_PrimitivesToDrawNoVertexBuf[0].position.z = g_PrimitivesToDrawVertexBuf[0].position.z;
        g_PrimitivesToDrawNoVertexBuf[1].position.x = g_PrimitivesToDrawVertexBuf[1].position.x;
        g_PrimitivesToDrawNoVertexBuf[1].position.y = g_PrimitivesToDrawVertexBuf[1].position.y;
        g_PrimitivesToDrawNoVertexBuf[1].position.z = g_PrimitivesToDrawVertexBuf[1].position.z;
        g_PrimitivesToDrawNoVertexBuf[2].position.x = g_PrimitivesToDrawVertexBuf[2].position.x;
        g_PrimitivesToDrawNoVertexBuf[2].position.y = g_PrimitivesToDrawVertexBuf[2].position.y;
        g_PrimitivesToDrawNoVertexBuf[2].position.z = g_PrimitivesToDrawVertexBuf[2].position.z;
        g_PrimitivesToDrawNoVertexBuf[3].position.x = g_PrimitivesToDrawVertexBuf[3].position.x;
        g_PrimitivesToDrawNoVertexBuf[3].position.y = g_PrimitivesToDrawVertexBuf[3].position.y;
        g_PrimitivesToDrawNoVertexBuf[3].position.z = g_PrimitivesToDrawVertexBuf[3].position.z;
        g_PrimitivesToDrawNoVertexBuf[0].textureUV.x = g_PrimitivesToDrawNoVertexBuf[2].textureUV.x =
            vm->sprite->uvStart.x + vm->uvScrollPos.x;
        g_PrimitivesToDrawNoVertexBuf[1].textureUV.x = g_PrimitivesToDrawNoVertexBuf[3].textureUV.x =
            vm->sprite->uvEnd.x + vm->uvScrollPos.x;
        g_PrimitivesToDrawNoVertexBuf[0].textureUV.y = g_PrimitivesToDrawNoVertexBuf[1].textureUV.y =
            vm->sprite->uvStart.y + vm->uvScrollPos.y;
        g_PrimitivesToDrawNoVertexBuf[2].textureUV.y = g_PrimitivesToDrawNoVertexBuf[3].textureUV.y =
            vm->sprite->uvEnd.y + vm->uvScrollPos.y;

        this->SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(*g_PrimitivesToDrawNoVertexBuf),
                                  &g_PrimitivesToDrawNoVertexBuf[0].position);
        this->SetAttributePointer(VERTEX_ARRAY_TEX_COORD, sizeof(*g_PrimitivesToDrawNoVertexBuf),
                                  &g_PrimitivesToDrawNoVertexBuf[0].textureUV);
        this->SetAttributePointer(VERTEX_ARRAY_DIFFUSE, sizeof(*g_PrimitivesToDrawNoVertexBuf),
                                  &g_PrimitivesToDrawNoVertexBuf[0].diffuse);
        this->BackendDrawCall();
    }

    return ZUN_SUCCESS;
}

void AnmManager::ClearVertexBuffer()
{
    if (((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1) != 0)
    {
        return;
    }
    this->spritesToDraw = 0;
#ifdef __3DS__
    this->vertexBufferStartPtr = this->vertexBufferEndPtr = nullptr;
#else
    this->vertexBufferStartPtr = this->vertexBufferEndPtr = this->vertexBuffer;
#endif
}

void AnmManager::FlushVertexBuffer()
{
    if (((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1) != 0)
        return;
    if (spritesToDraw == 0)
        return;

#ifdef __3DS__
    this->SetVertexAttributes(VERTEX_ATTR_TEX_COORD | VERTEX_ATTR_DIFFUSE);
    this->SetAttributePointer(VERTEX_ARRAY_DIFFUSE, sizeof(BatchedVertex), &vertexBufferStartPtr->diffuse);
#else
    this->SetVertexAttributes(VERTEX_ATTR_TEX_COORD);
#endif
    this->SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(BatchedVertex), &vertexBufferStartPtr->position);
    this->SetAttributePointer(VERTEX_ARRAY_TEX_COORD, sizeof(BatchedVertex), &vertexBufferStartPtr->textureUV);
    this->UpdateDirtyStates();

#ifdef __3DS__
    static_cast<CtrRenderer *>(g_GfxBackend)->DrawSpriteQuads(spritesToDraw);
#else
    g_GfxBackend->Draw(PRIM_TRIANGLES, 0, spritesToDraw * 6);
#endif

    this->ClearVertexBuffer();
    flushesThisFrame++;
}

#ifdef __3DS__
inline AnmManager::BatchedVertex *AnmManager::ReserveSpriteQuads(unsigned count)
{
    auto *renderer = static_cast<CtrRenderer *>(g_GfxBackend);
    // Flushing can start the GPU and mark the entire reserved range clean.
    // Finish a discontinuous batch before reserving vertices we have yet to write.
    if (spritesToDraw && !renderer->SpriteBatchEndsAtCursor(vertexBufferEndPtr))
        FlushVertexBuffer();
    auto *allocation = renderer->ReserveSpriteVertices(count * 4);
    if (!allocation)
        return nullptr;
    if (!this->spritesToDraw)
        this->vertexBufferStartPtr = this->vertexBufferEndPtr = allocation;
    this->vertexBufferEndPtr += count * 4;
    spritesToDraw += count;
    return allocation;
}

const AsciiManagerPopup *AnmManager::DrawScoreRun(AnmVm &vm, const AsciiManagerPopup *first,
                                                   const AsciiManagerPopup *end)
{
    // Consecutive scores share projection, depth, blend mode and ASCII sheet.
    // A wide bonus glyph needs its own draw and ends the run.
    unsigned total = 0;
    const auto *stop = first;
    bool refreshAttributes = false;
    while (stop != end && stop->inUse && stop->characterCount && stop->digits[0] < 10)
    {
        if (!stop->color || (!(stop->color >> 24) && dirtyColorOps[COMPONENT_ALPHA] == COLOR_OP_MODULATE))
            break;
        // Draw2 refreshes the vertex attributes on a sprite change. Within
        // a run the last digit of one number precedes the first of the next.
        if (stop != first && stop[-1].digits[0] != stop->digits[stop->characterCount - 1])
            refreshAttributes = true;
        total += stop->characterCount;
        ++stop;
    }
    if (!total)
        return first;

    vm.color = first->color;
    vm.sprite = &sprites[first->digits[first->characterCount - 1]];
    SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
    PreparePerspective(&vm, refreshAttributes);
    auto *quad = ReserveSpriteQuads(total);
    if (!quad)
    {
        // Preserve the original prefix when the remaining arena cannot
        // accommodate the whole run. Avoid rescanning it for every popup.
        for (auto *popup = first; popup != stop; ++popup)
        {
            unsigned count = popup->characterCount;
            vm.pos.x = popup->position.x - count * 4;
            vm.pos.y = popup->position.y;
            vm.color = popup->color;
            while (count)
            {
                vm.sprite = &sprites[popup->digits[--count]];
                Draw2(&vm);
                vm.pos.x += 8.0f;
            }
        }
        return stop;
    }

    const float z = vm.pos.z;
    const auto grid = DrawGrid();
    for (auto *popup = first; popup != stop; ++popup)
    {
        unsigned count = popup->characterCount;
        float position = popup->position.x - count * 4;
        float top, bottom;
        if (grid.Unit())
        {
            const float y = -RoundPixel(popup->position.y);
            top = y + 4;
            bottom = y - 4;
        }
        else
        {
            grid.Span(popup->position.y - 4, 8, top, bottom);
            top = -top;
            bottom = -bottom;
        }
        const u32 color = CtrGraphics::SpriteColor(popup->color);
        while (count)
        {
            const auto &glyph = sprites[popup->digits[--count]];
            float left, right;
            if (grid.Unit())
            {
                const float x = RoundPixel(position);
                left = x - 4;
                right = x + 4;
            }
            else
                grid.Span(position - 4, 8, left, right);
            CtrGraphics::WriteRectangle(quad, left, right, top, bottom, z, glyph.uvStart, glyph.uvEnd, color);
            quad += 4;
            position += 8.0f;
        }
        vm.pos.x = position;
    }
    const auto &last = stop[-1];
    vm.pos.y = last.position.y;
    vm.color = last.color;
    if (dirtytTextureFactor != vm.color)
        SetTextureFactor(vm.color);
    vm.sprite = &sprites[last.digits[0]];
    currentSprite = vm.sprite;
    UpdateSpriteUV(&vm);
    return stop;
}
#endif

ZunResult AnmManager::AddSpriteToDrawBuffer(VertexTex1Xyzrhw *vertices)
{
#ifdef __3DS__
    auto *quad = ReserveSpriteQuads(1);
    if (!quad)
        return ZUN_ERROR;
    CtrGraphics::PackQuad(quad, vertices, dirtytTextureFactor);
#else
    if (this->vertexBufferEndPtr + 6 > this->vertexBuffer + 0x18000)
        this->FlushVertexBuffer();
    this->vertexBufferEndPtr[0] = vertices[0];
    this->vertexBufferEndPtr[1] = vertices[1];
    this->vertexBufferEndPtr[2] = vertices[2];
    this->vertexBufferEndPtr[3] = vertices[1];
    this->vertexBufferEndPtr[4] = vertices[2];
    this->vertexBufferEndPtr[5] = vertices[3];
    this->vertexBufferEndPtr += 6;
    this->spritesToDraw++;
#endif

    return ZUN_SUCCESS;
}

ZunResult AnmManager::DrawNoRotation(const AnmVm *vm)
{
#ifdef __3DS__
    if (NeedsTextHeight(vm))
        return DrawSizedText(this, vm, &AnmManager::DrawNoRotation);
#endif
    if (!vm->flags.isVisible || !vm->flags.flag1 || IsSpriteTransparent(vm))
        return ZUN_ERROR;

    const float halfWidth = (vm->sprite->widthPx * vm->scaleX) / 2.0f;
    const float halfHeight = (vm->sprite->heightPx * vm->scaleY) / 2.0f;
    float x0, x1, y0, y1;
#ifdef __3DS__
    // A quad centered inside the viewport with nonnegative edges needs neither the
    // signed rounding path nor four separate edge rejection tests.
    const auto &bounds = g_Supervisor.viewport;
    const auto grid = DrawGrid();
    if (!grid.Unit())
    {
        const bool left = vm->flags.anchor & AnmVmAnchor_Left;
        const bool top = vm->flags.anchor & AnmVmAnchor_Top;
        grid.Span(left ? vm->pos.x : vm->pos.x - halfWidth, halfWidth * 2, x0, x1);
        grid.Span(top ? vm->pos.y : vm->pos.y - halfHeight, halfHeight * 2, y0, y1);
        if ((x0 < bounds.x && x1 < bounds.x) || (y0 < bounds.y && y1 < bounds.y) ||
            (x0 > bounds.x + bounds.width && x1 > bounds.x + bounds.width) ||
            (y0 > bounds.y + bounds.height && y1 > bounds.y + bounds.height))
            return ZUN_SUCCESS;
    }
    else if (!vm->flags.anchor && vm->pos.x >= std::abs(halfWidth) && vm->pos.y >= std::abs(halfHeight) &&
        vm->pos.x <= bounds.x + bounds.width && vm->pos.y <= bounds.y + bounds.height &&
        vm->pos.x >= bounds.x && vm->pos.y >= bounds.y)
    {
        CtrSpriteTransform::RoundPositiveEdges(vm->pos, halfWidth, halfHeight, x0, x1, y0, y1);
    }
    else
#endif
    {
        const bool left = vm->flags.anchor & AnmVmAnchor_Left;
        const bool top = vm->flags.anchor & AnmVmAnchor_Top;
        x0 = RoundPixel(left ? vm->pos.x : vm->pos.x - halfWidth);
        x1 = RoundPixel(left ? halfWidth + vm->pos.x + halfWidth : halfWidth + vm->pos.x);
        y0 = RoundPixel(top ? vm->pos.y : vm->pos.y - halfHeight);
        y1 = RoundPixel(top ? halfHeight + vm->pos.y + halfHeight : halfHeight + vm->pos.y);
        // Negative scales reverse the two edges. Keep that order for texture mapping.
        const auto &viewport = g_Supervisor.viewport;
        if ((x0 < viewport.x && x1 < viewport.x) || (y0 < viewport.y && y1 < viewport.y) ||
            (x0 > viewport.x + viewport.width && x1 > viewport.x + viewport.width) ||
            (y0 > viewport.y + viewport.height && y1 > viewport.y + viewport.height))
            return ZUN_SUCCESS;
    }

    const float z = vm->pos.z;
#ifdef __3DS__
    if (((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1) == 0)
    {
        PrepareOrthographic(vm);
        auto *quad = ReserveSpriteQuads(1);
        if (!quad)
            return ZUN_SUCCESS;

        // Write straight to the linear arena, retaining the shared sprite UV cache.
        const u32 color = CtrGraphics::SpriteColor(dirtytTextureFactor);
        CtrGraphics::WriteRectangle(quad, x0, x1, y0, y1, z, g_PrimitivesToDrawVertexBuf[0].textureUV,
                                    g_PrimitivesToDrawVertexBuf[3].textureUV, color);
        return ZUN_SUCCESS;
    }
#endif
    g_PrimitivesToDrawVertexBuf[0].position = {x0, y0, z, 1};
    g_PrimitivesToDrawVertexBuf[1].position = {x1, y0, z, 1};
    g_PrimitivesToDrawVertexBuf[2].position = {x0, y1, z, 1};
    g_PrimitivesToDrawVertexBuf[3].position = {x1, y1, z, 1};
    return SubmitOrthographic(vm);
}

void AnmManager::TranslateRotation(VertexTex1Xyzrhw *param_1, f32 x, f32 y, f32 sine, f32 cosine, f32 xOffset,
                                   f32 yOffset)
{
    param_1->position.x = x * cosine + y * sine + xOffset;
    param_1->position.y = -x * sine + y * cosine + yOffset;
    return;
}

#ifdef __3DS__
// The caller groups identical centered sprites whose centers are inside
// the viewport. Reserve once per run, preserving the original item order.
void AnmManager::DrawRepeatedSprite(const AnmVm *vm, const ZunVec3 *positions, unsigned count)
{
    PrepareOrthographic(vm);
    const float halfWidth = vm->sprite->widthPx * vm->scaleX * 0.5f;
    const float halfHeight = vm->sprite->heightPx * vm->scaleY * 0.5f;
    const u32 color = CtrGraphics::SpriteColor(vm->color);
    TouhouCtr::Profiler::SectionScope timing(TouhouCtr::Profiler::FrameSection::Geometry);
    TouhouCtr::WriteRepeatedSprites(positions, count, halfWidth, halfHeight, DrawGrid(),
                                    g_PrimitivesToDrawVertexBuf[0].textureUV,
                                    g_PrimitivesToDrawVertexBuf[3].textureUV, color,
                                    [this](unsigned n) { return ReserveSpriteQuads(n); });
}

void AnmManager::DrawRotatedRun(const RotatedBullet *bullets, unsigned count)
{
    PrepareOrthographic(bullets->vm);
    TouhouCtr::Profiler::SectionScope timing(TouhouCtr::Profiler::FrameSection::Geometry);
    TouhouCtr::WriteRotatedSprites<ZunVec2>(
        bullets, count, DrawGrid(), CtrGraphics::SpriteColor(dirtytTextureFactor),
        [this](unsigned n) { return ReserveSpriteQuads(n); },
        [this](const RotatedBullet &bullet) {
            const auto *vm = bullet.vm;
            if (currentSprite != vm->sprite)
            {
                currentSprite = vm->sprite;
                UpdateSpriteUV(vm);
            }
            return g_PrimitivesToDrawVertexBuf;
        },
        [](const RotatedBullet &bullet, auto &shape) -> const ZunVec3 & {
            const auto *vm = bullet.vm;
            shape.Update(vm->rotation.z, vm->sprite->widthPx * vm->scaleX, vm->sprite->heightPx * vm->scaleY);
            return vm->pos;
        });
}

void AnmManager::DrawRotatedBullet(const AnmVm *vm, CtrSpriteTransform::BulletShape &shape)
{
    if (vm->flags.anchor || (g_Supervisor.cfg.opts & (1u << GCOS_DONT_USE_VERTEX_BUF)))
    {
        Draw(vm);
        return;
    }
    if (!vm->flags.isVisible || !vm->flags.flag1 || IsSpriteTransparent(vm))
        return;

    shape.Update(vm->rotation.z, vm->sprite->widthPx * vm->scaleX, vm->sprite->heightPx * vm->scaleY);
    const auto grid = DrawGrid();
    const ZunVec2 center(grid.Point(vm->pos.x), grid.Point(vm->pos.y));
    const auto a = shape.corners[0] + center;
    const auto b = shape.corners[1] + center;
    const auto c = shape.corners[2] + center;
    const auto d = shape.corners[3] + center;
    if (OutsideViewport(a, b, c, d))
        return;
    PrepareOrthographic(vm);
    auto *quad = ReserveSpriteQuads(1);
    if (!quad)
        return;
    const u32 color = CtrGraphics::SpriteColor(dirtytTextureFactor);
    const float depth = vm->pos.z;
    quad[0] = {{a.x, a.y, depth}, g_PrimitivesToDrawVertexBuf[0].textureUV, color};
    quad[1] = {{b.x, b.y, depth}, g_PrimitivesToDrawVertexBuf[1].textureUV, color};
    quad[2] = {{c.x, c.y, depth}, g_PrimitivesToDrawVertexBuf[2].textureUV, color};
    quad[3] = {{d.x, d.y, depth}, g_PrimitivesToDrawVertexBuf[3].textureUV, color};
}
#endif

ZunResult AnmManager::Draw(const AnmVm *vm)
{
    if (vm->rotation.z == 0.0f)
    {
        return this->DrawNoRotation(vm);
    }
#ifdef __3DS__
    if (NeedsTextHeight(vm))
        return DrawSizedText(this, vm, &AnmManager::Draw);
#endif
    f32 zSine;
    f32 zCosine;
    f32 spriteXCenter;
    f32 spriteYCenter;
    f32 xOffset;
    f32 yOffset;
    f32 z;

    if (vm->flags.isVisible == 0)
    {
        return ZUN_ERROR;
    }
    if (vm->flags.flag1 == 0)
    {
        return ZUN_ERROR;
    }
    if (IsSpriteTransparent(vm))
    {
        return ZUN_ERROR;
    }
    z = vm->rotation.z;
#ifdef __3DS__
    const auto rotation = TouhouCtr::RotationFor(z);
    zSine = rotation.sine;
    zCosine = rotation.cosine;
#else
    fsincos_wrapper(&zSine, &zCosine, z);
#endif
#ifdef __3DS__
    const auto grid = DrawGrid();
    xOffset = grid.Point(vm->pos.x);
    yOffset = grid.Point(vm->pos.y);
#else
    xOffset = RoundPixel(vm->pos.x);
    yOffset = RoundPixel(vm->pos.y);
#endif
    spriteXCenter = RoundPixel((vm->sprite->widthPx * vm->scaleX) / 2.0f);
    spriteYCenter = RoundPixel((vm->sprite->heightPx * vm->scaleY) / 2.0f);
    this->TranslateRotation(&g_PrimitivesToDrawVertexBuf[0], -spriteXCenter - 0.5f, -spriteYCenter - 0.5f, zSine,
                            zCosine, xOffset, yOffset);
    this->TranslateRotation(&g_PrimitivesToDrawVertexBuf[1], spriteXCenter - 0.5f, -spriteYCenter - 0.5f, zSine,
                            zCosine, xOffset, yOffset);
    this->TranslateRotation(&g_PrimitivesToDrawVertexBuf[2], -spriteXCenter - 0.5f, spriteYCenter - 0.5f, zSine,
                            zCosine, xOffset, yOffset);
    this->TranslateRotation(&g_PrimitivesToDrawVertexBuf[3], spriteXCenter - 0.5f, spriteYCenter - 0.5f, zSine, zCosine,
                            xOffset, yOffset);
    g_PrimitivesToDrawVertexBuf[0].position.z = g_PrimitivesToDrawVertexBuf[1].position.z =
        g_PrimitivesToDrawVertexBuf[2].position.z = g_PrimitivesToDrawVertexBuf[3].position.z = vm->pos.z;
    if ((vm->flags.anchor & AnmVmAnchor_Left) != 0)
    {
        g_PrimitivesToDrawVertexBuf[0].position.x += spriteXCenter;
        g_PrimitivesToDrawVertexBuf[1].position.x += spriteXCenter;
        g_PrimitivesToDrawVertexBuf[2].position.x += spriteXCenter;
        g_PrimitivesToDrawVertexBuf[3].position.x += spriteXCenter;
    }
    if ((vm->flags.anchor & AnmVmAnchor_Top) != 0)
    {
        g_PrimitivesToDrawVertexBuf[0].position.y += spriteYCenter;
        g_PrimitivesToDrawVertexBuf[1].position.y += spriteYCenter;
        g_PrimitivesToDrawVertexBuf[2].position.y += spriteYCenter;
        g_PrimitivesToDrawVertexBuf[3].position.y += spriteYCenter;
    }
    return DrawUnroundedQuad(vm);
}

ZunResult AnmManager::DrawFacingCamera(const AnmVm *vm)
{
    f32 centerX;
    f32 centerY;

    if (!vm->flags.isVisible)
    {
        return ZUN_ERROR;
    }
    if (!vm->flags.flag1)
    {
        return ZUN_ERROR;
    }
    if (IsSpriteTransparent(vm))
    {
        return ZUN_ERROR;
    }

    centerX = vm->sprite->widthPx * vm->scaleX / 2.0f;
    centerY = vm->sprite->heightPx * vm->scaleY / 2.0f;
    if ((vm->flags.anchor & AnmVmAnchor_Left) == 0)
    {
        g_PrimitivesToDrawVertexBuf[0].position.x = g_PrimitivesToDrawVertexBuf[2].position.x = vm->pos.x - centerX;
        g_PrimitivesToDrawVertexBuf[1].position.x = g_PrimitivesToDrawVertexBuf[3].position.x = vm->pos.x + centerX;
    }
    else
    {
        g_PrimitivesToDrawVertexBuf[0].position.x = g_PrimitivesToDrawVertexBuf[2].position.x = vm->pos.x;
        g_PrimitivesToDrawVertexBuf[1].position.x = g_PrimitivesToDrawVertexBuf[3].position.x =
            vm->pos.x + centerX + centerX;
    }
    if ((vm->flags.anchor & AnmVmAnchor_Top) == 0)
    {
        g_PrimitivesToDrawVertexBuf[0].position.y = g_PrimitivesToDrawVertexBuf[1].position.y = vm->pos.y - centerY;
        g_PrimitivesToDrawVertexBuf[2].position.y = g_PrimitivesToDrawVertexBuf[3].position.y = vm->pos.y + centerY;
    }
    else
    {
        g_PrimitivesToDrawVertexBuf[0].position.y = g_PrimitivesToDrawVertexBuf[1].position.y = vm->pos.y;
        g_PrimitivesToDrawVertexBuf[2].position.y = g_PrimitivesToDrawVertexBuf[3].position.y =
            vm->pos.y + centerY + centerY;
    }
    return DrawUnroundedQuad(vm);
}

inline void AnmManager::PreparePerspective(const AnmVm *vm, bool refreshAttributes)
{
    const bool spriteChanged = currentSprite != vm->sprite;
    // Perspective sprites can scroll within a shared texture. Keep the UVs
    // current for subsequent orthographic draws of the same sprite.
    UpdateSpriteUV(vm);
    if (spriteChanged)
    {
        currentSprite = vm->sprite;
        SetCurrentTexture(textures[vm->sprite->sourceFileIndex].handle);
    }
    PrepareSpriteState(vm, refreshAttributes || spriteChanged);
}

// Combine zero tests before branching to avoid serial VFP comparisons on ARM11.
// Ignore the sign bit so negative zero behaves like positive zero.
template <typename... Values>
static inline bool AllZero(Values... values)
{
    return ((std::bit_cast<u32>(values) | ...) & 0x7fffffffu) == 0;
}

static void BuildSpriteAxes(ZunMatrix &worldTransformMatrix, const AnmVm *vm)
{
    worldTransformMatrix = vm->matrix;
    worldTransformMatrix.m[0][0] *= vm->scaleX;
    worldTransformMatrix.m[1][1] *= -vm->scaleY;

    if (vm->rotation.x != 0.0)
    {

        worldTransformMatrix.Rotate(vm->rotation.x, 1.0f, 0.0f, 0.0f);
    }

    if (vm->rotation.y != 0.0)
    {

        worldTransformMatrix.Rotate(vm->rotation.y, 0.0f, 1.0f, 0.0f);
    }

    if (vm->rotation.z != 0.0)
    {

#ifdef __3DS__
        CtrSpriteTransform::RotateZ(worldTransformMatrix, vm->rotation.z);
#else
        worldTransformMatrix.Rotate(vm->rotation.z, 0.0f, 0.0f, 1.0f);
#endif
    }
}

#ifdef __3DS__
void AnmManager::DrawEffectRun(const AnmVm *const *effects, unsigned count)
{
    SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
    PreparePerspective(effects[0], true);
    const auto emit = [&](unsigned i, BatchedVertex *quad) {
        const auto *vm = effects[i];
        const auto start = vm->sprite->uvStart + vm->uvScrollPos;
        const auto end = vm->sprite->uvEnd + vm->uvScrollPos;
        const auto &halfSize = vertexBufferContents[3].position;
        const auto &m = vm->matrix.m;
        const u32 color = CtrGraphics::SpriteColor(vm->color);
        if (AllZero(vm->rotation.x, vm->rotation.y, vm->rotation.z, m[0][1], m[1][0], m[0][2], m[1][2]))
        {
            const float x = m[0][0] * vm->scaleX * halfSize.x;
            const float y = m[1][1] * -vm->scaleY * halfSize.y;
            // Preserve the general transform's signed zeros on collapsed edges.
            if (x != 0 && y != 0 && (vm->pos.z != 0 || !std::signbit(vm->pos.z)))
            {
                CtrGraphics::WriteRectangle(quad, vm->pos.x - x, vm->pos.x + x, -vm->pos.y - y, -vm->pos.y + y,
                                            vm->pos.z, start, end, color);
                return;
            }
        }
        ZunMatrix world;
        BuildSpriteAxes(world, vm);
        world.m[3][0] = vm->pos.x;
        world.m[3][1] = -vm->pos.y;
        world.m[3][2] = vm->pos.z;
        CtrSpriteTransform::TransformQuad(world, halfSize, quad);
        quad[0].textureUV = start;
        quad[1].textureUV = {end.x, start.y};
        quad[2].textureUV = {start.x, end.y};
        quad[3].textureUV = end;
        for (unsigned corner = 0; corner < 4; ++corner)
            quad[corner].diffuse = color;
    };
    TouhouCtr::SubmitDanmaku(count, [this](unsigned n) { return ReserveSpriteQuads(n); }, emit);
    // Later orthographic draws may reuse the final particle's cached UVs.
    currentSprite = effects[count - 1]->sprite;
    UpdateSpriteUV(effects[count - 1]);
    if (dirtytTextureFactor != effects[count - 1]->color)
        SetTextureFactor(effects[count - 1]->color);
}

const RawStageQuadBasic *AnmManager::DrawStageRun(const RawStageQuadBasic *first, AnmVm *vm, StageQuad *shapes,
                                                  unsigned capacity, const ZunVec3Raw &instance, const ZunVec3 &camera)
{
    // Completed STD scripts keep their local geometry until the next
    // stage load. Stage::UpdateObjects invalidates animated objects.
    if ((g_Supervisor.cfg.opts & (1u << GCOS_DONT_USE_VERTEX_BUF)) || IsSpriteTransparent(vm))
        return nullptr;
    unsigned count = shapes->count;
    if (!count)
    {
        const auto *quad = first;
        while (count < capacity && quad->type == 0)
        {
            auto &tile = vm[count];
            if (tile.autoRotate == 2 || !tile.flags.isVisible || !tile.flags.flag1 || IsSpriteTransparent(&tile) ||
                NeedsTextHeight(&tile) || tile.sprite != vm->sprite || tile.color != vm->color ||
                !tile.flags.SameDrawState(vm->flags) || tile.uvScrollPos.x != vm->uvScrollPos.x ||
                tile.uvScrollPos.y != vm->uvScrollPos.y)
                break;

            if (quad->size.x != 0)
                tile.scaleX = quad->size.x / tile.sprite->widthPx;
            if (quad->size.y != 0)
                tile.scaleY = quad->size.y / tile.sprite->heightPx;

            auto &shape = shapes[count++];
            shape.quad = quad;
            ZunMatrix world;
            BuildSpriteAxes(world, &tile);
            CtrSpriteTransform::QuadCorners(world, vertexBufferContents[3].position, shape.corners);
            shape.anchorX = std::abs(tile.sprite->widthPx * tile.scaleX * 0.5f);
            shape.anchorY = std::abs(tile.sprite->heightPx * tile.scaleY * 0.5f);
            quad = reinterpret_cast<const RawStageQuadBasic *>(reinterpret_cast<const u8 *>(quad) + quad->byteSize);
        }
        if (!count)
            return nullptr;
        shapes->count = count;
        shapes->next = quad;
    }

    SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
    PreparePerspective(vm, true);
    auto *vertices = ReserveSpriteQuads(count);
    const u32 color = CtrGraphics::SpriteColor(dirtytTextureFactor);
    for (unsigned i = 0; i < count; ++i)
    {
        auto &tile = vm[i];
        const auto &shape = shapes[i];
        const auto &pos = shape.quad->position;
        tile.pos = ZunVec3(pos.x + instance.x - camera.x, pos.y + instance.y - camera.y, pos.z + instance.z - camera.z);
        auto *out = vertices ? vertices + i * 4 : ReserveSpriteQuads(1);
        if (!out)
            continue;
        ZunVec3 origin(tile.pos.x, -tile.pos.y, tile.pos.z);
        if (tile.flags.anchor & AnmVmAnchor_Left)
            origin.x += shape.anchorX;
        if (tile.flags.anchor & AnmVmAnchor_Top)
            origin.y -= shape.anchorY;
        for (unsigned corner = 0; corner < 4; ++corner)
            out[corner] = {shape.corners[corner] + origin, g_PrimitivesToDrawVertexBuf[corner].textureUV, color};
    }
    return shapes->next;
}
#endif

ZunResult AnmManager::Draw3(const AnmVm *vm)
{
#ifdef __3DS__
    if (NeedsTextHeight(vm))
        return DrawSizedText(this, vm, &AnmManager::Draw3);
#endif
    ZunMatrix worldTransformMatrix;
    f32 scaledXCenter;
    f32 scaledYCenter;

    if (!vm->flags.isVisible)
    {
        return ZUN_ERROR;
    }
    if (!vm->flags.flag1)
    {
        return ZUN_ERROR;
    }
    if (IsSpriteTransparent(vm))
    {
        return ZUN_ERROR;
    }

    this->SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);

    BuildSpriteAxes(worldTransformMatrix, vm);

    if ((vm->flags.anchor & AnmVmAnchor_Left) == 0)
    {
        worldTransformMatrix.m[3][0] = vm->pos.x;
    }
    else
    {
        scaledXCenter = vm->sprite->widthPx * vm->scaleX / 2.0f;
        worldTransformMatrix.m[3][0] = ZUN_FABSF(scaledXCenter) + vm->pos.x;
    }

    if ((vm->flags.anchor & AnmVmAnchor_Top) == 0)
    {
        worldTransformMatrix.m[3][1] = -vm->pos.y;
    }
    else
    {
        scaledYCenter = vm->sprite->heightPx * vm->scaleY / 2.0f;
        worldTransformMatrix.m[3][1] = -vm->pos.y - ZUN_FABSF(scaledYCenter);
    }

    worldTransformMatrix.m[3][2] = vm->pos.z;

    return SubmitPerspective(vm, worldTransformMatrix, true);
}

ZunResult AnmManager::Draw2(const AnmVm *vm)
{
#ifdef __3DS__
    if (NeedsTextHeight(vm))
        return DrawSizedText(this, vm, &AnmManager::Draw2);
#endif
    ZunMatrix worldTransformMatrix;

    if (!vm->flags.isVisible)
    {
        return ZUN_ERROR;
    }
    if (!vm->flags.flag1)
    {
        return ZUN_ERROR;
    }

    if (vm->rotation.x != 0 || vm->rotation.y != 0 || vm->rotation.z != 0)
    {
        return this->Draw3(vm);
    }

    if (IsSpriteTransparent(vm))
    {
        return ZUN_ERROR;
    }

    SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);

    worldTransformMatrix = vm->matrix;
    // Integer quad edges align texel centers with the renderer's half-integer pixel centers.
#ifdef __3DS__
    const auto grid = DrawGrid();
    worldTransformMatrix.m[3][0] = grid.Point(vm->pos.x);
    worldTransformMatrix.m[3][1] = -grid.Point(vm->pos.y);
#else
    worldTransformMatrix.m[3][0] = RoundPixel(vm->pos.x);
    worldTransformMatrix.m[3][1] = -RoundPixel(vm->pos.y);
#endif
    if ((vm->flags.anchor & AnmVmAnchor_Left) != 0)
    {
        worldTransformMatrix.m[3][0] += (vm->sprite->widthPx * vm->scaleX) / 2.0f;
    }
    if ((vm->flags.anchor & AnmVmAnchor_Top) != 0)
    {
        worldTransformMatrix.m[3][1] -= (vm->sprite->heightPx * vm->scaleY) / 2.0f;
    }
    worldTransformMatrix.m[3][2] = vm->pos.z;
    worldTransformMatrix.m[0][0] *= vm->scaleX;
    worldTransformMatrix.m[1][1] *= -vm->scaleY;

    return SubmitPerspective(vm, worldTransformMatrix, false);
}

ZunResult AnmManager::SubmitPerspective(const AnmVm *vm, const ZunMatrix &world, bool refreshAttributes)
{
    const bool spriteChanged = currentSprite != vm->sprite;
    if (!(g_Supervisor.cfg.opts & (1u << GCOS_DONT_USE_VERTEX_BUF)))
    {
        PreparePerspective(vm, refreshAttributes);
#ifdef __3DS__
        auto *quad = ReserveSpriteQuads(1);
        if (!quad)
            return ZUN_SUCCESS;

        CtrSpriteTransform::TransformQuad(world, vertexBufferContents[3].position, quad);
        const u32 color = CtrGraphics::SpriteColor(dirtytTextureFactor);
        for (unsigned i = 0; i < 4; ++i)
        {
            quad[i].textureUV = g_PrimitivesToDrawVertexBuf[i].textureUV;
            quad[i].diffuse = color;
        }
#else
        for (int i = 0; i < 4; ++i)
            g_PrimitivesToDrawVertexBuf[i].position = ZunVec4(world * vertexBufferContents[i].position, 1.0f);
        AddSpriteToDrawBuffer(g_PrimitivesToDrawVertexBuf);
#endif
        return ZUN_SUCCESS;
    }

    const ZunMatrix originalView = dirtyTransformMatrices[MATRIX_VIEW];
    SetTransformMatrix(MATRIX_VIEW, originalView * world);
    if (spriteChanged)
    {
        currentSprite = vm->sprite;
        ZunMatrix textureMatrix = vm->matrix;
        // Unbuffered quads use unit UVs. Apply the inset to their texture
        // span as well, leaving the world transform at full size.
        if (SpriteInset(*vm->sprite) != 0.0f)
        {
            textureMatrix.m[0][0] = vm->sprite->uvEnd.x - vm->sprite->uvStart.x;
            textureMatrix.m[1][1] = vm->sprite->uvEnd.y - vm->sprite->uvStart.y;
        }
        textureMatrix.m[3][0] = vm->sprite->uvStart.x + vm->uvScrollPos.x;
        textureMatrix.m[3][1] = vm->sprite->uvStart.y + vm->uvScrollPos.y;
        SetTransformMatrix(MATRIX_TEXTURE, textureMatrix);
        SetCurrentTexture(textures[vm->sprite->sourceFileIndex].handle);
    }
    PrepareSpriteState(vm, refreshAttributes || spriteChanged);
    SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(*g_PrimitivesToDrawUnknown),
                        &g_PrimitivesToDrawUnknown[0].position);
    SetAttributePointer(VERTEX_ARRAY_TEX_COORD, sizeof(*g_PrimitivesToDrawUnknown),
                        &g_PrimitivesToDrawUnknown[0].textureUV);
    SetAttributePointer(VERTEX_ARRAY_DIFFUSE, sizeof(*g_PrimitivesToDrawUnknown),
                        &g_PrimitivesToDrawUnknown[0].diffuse);
    BackendDrawCall();
    SetTransformMatrix(MATRIX_VIEW, originalView);
    return ZUN_SUCCESS;
}

#define AnmF32Arg(index) (*(LE<f32> *)&curInstr->args[index])
#define AnmI32Arg(index) (*(LE<i32> *)&curInstr->args[index])
#define AnmU32Arg(index) (*(LE<u32> *)&curInstr->args[index])
#define AnmI16Arg(index) (*(LE<i16> *)&curInstr->args[index])

namespace
{
constexpr int FadeAlpha(float start, float end, float elapsed, int duration)
{
    const float progress = std::min(elapsed / duration, 1.0f);
    return static_cast<int>((end - start) * progress + start);
}

// All three etama3 cancellation scripts fade from opaque to transparent in 12 ticks.
constexpr int CancelFadeTicks = 12;
constexpr auto CancelAlpha = [] {
    std::array<u8, CancelFadeTicks + 1> alpha{};
    for (int tick = 0; tick <= CancelFadeTicks; ++tick)
        alpha[tick] = FadeAlpha(255, 0, tick, CancelFadeTicks);
    return alpha;
}();
}

i32 AnmManager::ExecuteScript(AnmVm *vm)
{
    const AnmRawInstr *curInstr;
    const AnmRawInstr *nextInstr;

    if (vm->currentInstruction == NULL)
    {
        return 1;
    }

    if (vm->pendingInterrupt != 0)
    {
        goto yolo;
    }

    while (curInstr = vm->currentInstruction, curInstr->time <= vm->currentTimeInScript.AsFrames())
    {
        switch (curInstr->opcode)
        {
        case AnmOpcode_Exit:
            vm->flags.isVisible = 0;
        case AnmOpcode_ExitHide:
            vm->currentInstruction = NULL;
            return 1;
        case AnmOpcode_SetActiveSprite:
            vm->flags.isVisible = 1;
            this->SetActiveSprite(vm, AnmI32Arg(0) + this->spriteIndices[vm->anmFileIndex]);
            vm->timeOfLastSpriteSet = vm->currentTimeInScript.AsFrames();
            break;
        case AnmOpcode_SetRandomSprite:
            vm->flags.isVisible = 1;
            this->SetActiveSprite(vm, AnmI32Arg(0) + g_Rng.GetRandomU16InRange(AnmI32Arg(1)) +
                                          this->spriteIndices[vm->anmFileIndex]);
            vm->timeOfLastSpriteSet = vm->currentTimeInScript.AsFrames();
            break;
        case AnmOpcode_SetScale:
            vm->scaleX = AnmF32Arg(0);
            vm->scaleY = AnmF32Arg(1);
            break;
        case AnmOpcode_SetAlpha:
            COLOR_SET_COMPONENT(vm->color, COLOR_ALPHA_BYTE_IDX, AnmI32Arg(0) & 0xff);
            break;
        case AnmOpcode_SetColor:
            vm->color = COLOR_COMBINE_ALPHA(AnmI32Arg(0), vm->color);
            break;
        case AnmOpcode_Jump:
            vm->currentInstruction = (AnmRawInstr *)(((u8 *)vm->beginingOfScript->args) + AnmI32Arg(0) - 4);
            vm->currentTimeInScript.current = vm->currentInstruction->time;
            continue;
        case AnmOpcode_FlipX:
            vm->flags.flip ^= 1;
            vm->scaleX *= -1.f;
            break;
        case AnmOpcode_UsePosOffset:
            vm->flags.usePosOffset = AnmI32Arg(0);
            break;
        case AnmOpcode_FlipY:
            vm->flags.flip ^= 2;
            vm->scaleY *= -1.f;
            break;
        case AnmOpcode_SetRotation:
            vm->rotation.x = AnmF32Arg(0);
            vm->rotation.y = AnmF32Arg(1);
            vm->rotation.z = AnmF32Arg(2);
            break;
        case AnmOpcode_SetAngleVel:
            vm->angleVel.x = AnmF32Arg(0);
            vm->angleVel.y = AnmF32Arg(1);
            vm->angleVel.z = AnmF32Arg(2);
            break;
        case AnmOpcode_SetScaleSpeed:
            vm->scaleInterpFinalX = AnmF32Arg(0);
            vm->scaleInterpFinalY = AnmF32Arg(1);
            vm->scaleInterpEndTime = 0;
            break;
        case AnmOpcode_ScaleTime:
            vm->scaleInterpFinalX = AnmF32Arg(0);
            vm->scaleInterpFinalY = AnmF32Arg(1);

            vm->scaleInterpEndTime = AnmI16Arg(2);
            vm->scaleInterpTime.InitializeForPopup();

            vm->scaleInterpInitialX = vm->scaleX;
            vm->scaleInterpInitialY = vm->scaleY;
            break;
        case AnmOpcode_Fade:
            vm->alphaInterpInitial = vm->color;
            vm->alphaInterpFinal = COLOR_SET_ALPHA2(vm->color, AnmU32Arg(0));
            vm->alphaInterpEndTime = AnmU32Arg(1);
            vm->alphaInterpTime.InitializeForPopup();
            break;
        case AnmOpcode_SetBlendAdditive:
            vm->flags.blendMode = AnmVmBlendMode_One;
            break;
        case AnmOpcode_SetBlendDefault:
            vm->flags.blendMode = AnmVmBlendMode_InvSrcAlpha;
            break;
        case AnmOpcode_SetPosition:
            if (vm->flags.usePosOffset == 0)
            {
                vm->pos = ZunVec3(AnmF32Arg(0), AnmF32Arg(1), AnmF32Arg(2));
            }
            else
            {
                vm->posOffset = ZunVec3(AnmF32Arg(0), AnmF32Arg(1), AnmF32Arg(2));
            }
            break;
        case AnmOpcode_PosTimeAccel:
            vm->flags.posTime = 2;
            goto PosTimeDoStuff;
        case AnmOpcode_PosTimeDecel:
            vm->flags.posTime = 1;
            goto PosTimeDoStuff;
        case AnmOpcode_PosTimeLinear:
            vm->flags.posTime = 0;
        PosTimeDoStuff:
            if (vm->flags.usePosOffset == 0)
            {
                vm->posInterpInitial = vm->pos;
            }
            else
            {
                vm->posInterpInitial = vm->posOffset;
            }
            vm->posInterpFinal = ZunVec3(AnmF32Arg(0), AnmF32Arg(1), AnmF32Arg(2));
            vm->posInterpEndTime = AnmI32Arg(3);
            vm->posInterpTime.InitializeForPopup();
            break;
        case AnmOpcode_StopHide:
            vm->flags.isVisible = 0;
        case AnmOpcode_Stop:
            if (vm->pendingInterrupt == 0)
            {
                vm->flags.isStopped = 1;
                vm->currentTimeInScript.Decrement(1);
                goto stop;
            }
        yolo:
            nextInstr = NULL;
            curInstr = vm->beginingOfScript;
            while ((curInstr->opcode != AnmOpcode_InterruptLabel || vm->pendingInterrupt != AnmI32Arg(0)) &&
                   curInstr->opcode != AnmOpcode_Exit && curInstr->opcode != AnmOpcode_ExitHide)
            {
                if (curInstr->opcode == AnmOpcode_InterruptLabel && AnmI32Arg(0) == -1)
                {
                    nextInstr = curInstr;
                }
                curInstr = (AnmRawInstr *)(((u8 *)curInstr->args) + curInstr->argsCount);
            }

            vm->pendingInterrupt = 0;
            vm->flags.isStopped = 0;
            if (curInstr->opcode != AnmOpcode_InterruptLabel)
            {
                if (nextInstr == NULL)
                {
                    vm->currentTimeInScript.Decrement(1);
                    goto stop;
                }
                curInstr = nextInstr;
            }

            curInstr = (AnmRawInstr *)(((u8 *)curInstr->args) + curInstr->argsCount);
            vm->currentInstruction = curInstr;
            vm->currentTimeInScript.SetCurrent(vm->currentInstruction->time);
            vm->flags.isVisible = 1;
            continue;
        case AnmOpcode_SetVisibility:
            vm->flags.isVisible = AnmI32Arg(0);
            break;
        case AnmOpcode_AnchorTopLeft:
            vm->flags.anchor = AnmVmAnchor_TopLeft;
            break;
        case AnmOpcode_SetAutoRotate:
            vm->autoRotate = AnmI32Arg(0);
            break;
        case AnmOpcode_UVScrollX:
            vm->uvScrollPos.x += AnmF32Arg(0);
            if (vm->uvScrollPos.x >= 1.0f)
            {
                vm->uvScrollPos.x -= 1.0f;
            }
            else if (vm->uvScrollPos.x < 0.0f)
            {
                vm->uvScrollPos.x += 1.0f;
            }
            break;
        case AnmOpcode_UVScrollY:
            vm->uvScrollPos.y += AnmF32Arg(0);
            if (vm->uvScrollPos.y >= 1.0f)
            {
                vm->uvScrollPos.y -= 1.0f;
            }
            else if (vm->uvScrollPos.y < 0.0f)
            {
                vm->uvScrollPos.y += 1.0f;
            }
            break;
        case AnmOpcode_SetZWriteDisable:
            vm->flags.zWriteDisable = AnmI32Arg(0);
            break;
        case AnmOpcode_Nop:
        case AnmOpcode_InterruptLabel:
        default:
            break;
        }
        vm->currentInstruction = (AnmRawInstr *)(((u8 *)curInstr->args) + curInstr->argsCount);
    }

stop:
    AdvanceChannels(vm);
    return 0;
}

void AnmManager::AdvanceChannels(AnmVm *vm)
{
    f32 local_3c;
    if (!AllZero(vm->angleVel.x, vm->angleVel.y))
    {
        if (vm->angleVel.x != 0.0f)
            vm->rotation.x =
                utils::AddNormalizeAngle(vm->rotation.x, g_Supervisor.effectiveFramerateMultiplier * vm->angleVel.x);
        if (vm->angleVel.y != 0.0f)
            vm->rotation.y =
                utils::AddNormalizeAngle(vm->rotation.y, g_Supervisor.effectiveFramerateMultiplier * vm->angleVel.y);
    }
    if (vm->angleVel.z != 0.0f)
    {
        vm->rotation.z =
            utils::AddNormalizeAngle(vm->rotation.z, g_Supervisor.effectiveFramerateMultiplier * vm->angleVel.z);
    }
    if (vm->scaleInterpEndTime > 0)
    {
        vm->scaleInterpTime.Tick();
        if (vm->scaleInterpTime.AsFrames() >= vm->scaleInterpEndTime)
        {
            vm->scaleY = vm->scaleInterpFinalY;
            vm->scaleX = vm->scaleInterpFinalX;
            vm->scaleInterpEndTime = 0;
            vm->scaleInterpFinalY = 0.0;
            vm->scaleInterpFinalX = 0.0;
        }
        else
        {
            vm->scaleX = (vm->scaleInterpFinalX - vm->scaleInterpInitialX) * vm->scaleInterpTime.AsFramesFloat() /
                             vm->scaleInterpEndTime +
                         vm->scaleInterpInitialX;
            vm->scaleY = (vm->scaleInterpFinalY - vm->scaleInterpInitialY) * vm->scaleInterpTime.AsFramesFloat() /
                             vm->scaleInterpEndTime +
                         vm->scaleInterpInitialY;
        }
        if ((vm->flags.flip & 1) != 0)
        {
            vm->scaleX = vm->scaleX * -1.f;
        }
        if ((vm->flags.flip & 2) != 0)
        {
            vm->scaleY = vm->scaleY * -1.f;
        }
    }
    else
    {
        vm->scaleY = g_Supervisor.effectiveFramerateMultiplier * vm->scaleInterpFinalY + vm->scaleY;
        vm->scaleX = g_Supervisor.effectiveFramerateMultiplier * vm->scaleInterpFinalX + vm->scaleX;
    }
    if (0 < vm->alphaInterpEndTime)
    {
        vm->alphaInterpTime.Tick();
        // AnmOpcode_Fade changes only alpha. Restore the original RGB even
        // if a later instruction changed the sprite color during the fade.
        const unsigned start = COLOR_ALPHA(vm->alphaInterpInitial);
        const unsigned end = COLOR_ALPHA(vm->alphaInterpFinal);
        const unsigned tick = vm->alphaInterpTime.AsFrames();
        int alpha;
        if (vm->alphaInterpEndTime == CancelFadeTicks && start == 255 && end == 0 &&
            tick <= CancelFadeTicks && vm->alphaInterpTime.subFrame == 0.0f)
            alpha = CancelAlpha[tick];
        else
            alpha = FadeAlpha(start, end, vm->alphaInterpTime.AsFramesFloat(), vm->alphaInterpEndTime);
        vm->color = COLOR_SET_ALPHA(vm->alphaInterpInitial, static_cast<u32>(std::clamp(alpha, 0, 255)));
        if (vm->alphaInterpTime.AsFrames() >= vm->alphaInterpEndTime)
        {
            vm->alphaInterpEndTime = 0;
        }
    }
    if (vm->posInterpEndTime != 0)
    {
        local_3c = vm->posInterpTime.AsFramesFloat() / (f32)vm->posInterpEndTime;
        if (local_3c >= 1.0f)
        {
            local_3c = 1.0;
        }
        switch (vm->flags.posTime)
        {
        case 1:
            local_3c = 1.0f - local_3c;
            local_3c *= local_3c;
            local_3c = 1.0f - local_3c;
            break;
        case 2:
            local_3c = 1.0f - local_3c;
            local_3c = local_3c * local_3c * local_3c * local_3c;
            local_3c = 1.0f - local_3c;
            break;
        }
        if (vm->flags.usePosOffset == 0)
        {
            vm->pos.x = local_3c * vm->posInterpFinal.x + (1.0f - local_3c) * vm->posInterpInitial.x;
            vm->pos.y = local_3c * vm->posInterpFinal.y + (1.0f - local_3c) * vm->posInterpInitial.y;
            vm->pos.z = local_3c * vm->posInterpFinal.z + (1.0f - local_3c) * vm->posInterpInitial.z;
        }
        else
        {
            vm->posOffset.x = local_3c * vm->posInterpFinal.x + (1.0f - local_3c) * vm->posInterpInitial.x;
            vm->posOffset.y = local_3c * vm->posInterpFinal.y + (1.0f - local_3c) * vm->posInterpInitial.y;
            vm->posOffset.z = local_3c * vm->posInterpFinal.z + (1.0f - local_3c) * vm->posInterpInitial.z;
        }

        if (vm->posInterpTime.AsFrames() >= vm->posInterpEndTime)
        {
            vm->posInterpEndTime = 0;
        }
        vm->posInterpTime.Tick();
    }
    vm->currentTimeInScript.Tick();
}

#undef AnmI32Arg
#undef AnmF32Arg
#undef AnmU32Arg
#undef AnmI16Arg

int AnmManager::DrawTextToSprite(u32 textureDstIdx, i32 xPos, i32 yPos, i32 spriteWidth, i32 spriteHeight,
                                 i32 fontWidth, i32 fontHeight, ZunColor textColor, ZunColor shadowColor,
                                 const char *strToPrint)
{
    if (fontWidth <= 0)
    {
        fontWidth = 15;
    }
    if (fontHeight <= 0)
    {
        fontHeight = 15;
    }

    int height = 0;
    TextHelper::RenderTextToTexture(xPos, yPos, spriteWidth, spriteHeight, fontWidth, fontHeight, textColor,
                                    shadowColor, strToPrint, &this->textures[textureDstIdx], false, &height);

    return height;
}

void AnmManager::DrawVmTextFmt(AnmVm *vm, ZunColor textColor, ZunColor shadowColor, const char *fmt, ...)
{
    u32 fontWidth;
    char buffer[1024];
    va_list argptr;

    fontWidth = vm->fontWidth;
    va_start(argptr, fmt);
    vsnprintf(buffer, sizeof(buffer), fmt, argptr);
    va_end(argptr);
    const int renderedHeight = this->DrawTextToSprite(
        vm->sprite->sourceFileIndex, vm->sprite->startPixelInclusive.x, vm->sprite->startPixelInclusive.y,
        vm->sprite->textureWidth, vm->sprite->textureHeight, fontWidth, vm->fontHeight, textColor, shadowColor, buffer);
#ifdef __3DS__
    vm->ctrTextStart = 0;
    vm->ctrTextWidth = TextHelper::Measure(buffer, fontWidth <= 0 ? 15 : fontWidth);
    vm->ctrTextHeight = renderedHeight;
#endif
    vm->flags.isVisible = true;
    return;
}

void AnmManager::DrawStringFormat(AnmVm *vm, ZunColor textColor, ZunColor shadowColor, const char *fmt, ...)
{
    char buf[1024];
    va_list args;
    i32 fontWidth;
    i32 secondPartStartX;

    fontWidth = vm->fontWidth <= 0 ? 15 : vm->fontWidth;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
#ifndef __3DS__
    this->DrawTextToSprite(vm->sprite->sourceFileIndex, vm->sprite->startPixelInclusive.x,
                           vm->sprite->startPixelInclusive.y, vm->sprite->textureWidth, vm->sprite->textureHeight,
                           fontWidth, vm->fontHeight, textColor, shadowColor, " ");
#endif
#ifdef __3DS__
    secondPartStartX = std::max(0.f, vm->sprite->startPixelInclusive.x + vm->sprite->textureWidth -
                                         TextHelper::Measure(buf, fontWidth));
#else
    secondPartStartX =
        vm->sprite->startPixelInclusive.x + vm->sprite->textureWidth - ((f32)strlen(buf) * (f32)(fontWidth + 1) / 2.0f);
#endif
    const int renderedHeight = this->DrawTextToSprite(
        vm->sprite->sourceFileIndex, secondPartStartX, vm->sprite->startPixelInclusive.y, vm->sprite->textureWidth,
        vm->sprite->textureHeight, fontWidth, vm->fontHeight, textColor, shadowColor, buf);
#ifdef __3DS__
    vm->ctrTextStart = std::max(0.f, float(secondPartStartX - vm->sprite->startPixelInclusive.x));
    vm->ctrTextWidth = TextHelper::Measure(buf, fontWidth);
    vm->ctrTextHeight = renderedHeight;
#endif
    vm->flags.isVisible = true;
    return;
}

void AnmManager::DrawStringFormat2(AnmVm *vm, ZunColor textColor, ZunColor shadowColor, const char *fmt, ...)
{
    char buf[1024];
    va_list args;
    i32 fontWidth;
    i32 secondPartStartX;

    fontWidth = vm->fontWidth <= 0 ? 15 : vm->fontWidth;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
#ifndef __3DS__
    this->DrawTextToSprite(vm->sprite->sourceFileIndex, vm->sprite->startPixelInclusive.x,
                           vm->sprite->startPixelInclusive.y, vm->sprite->textureWidth, vm->sprite->textureHeight,
                           fontWidth, vm->fontHeight, textColor, shadowColor, " ");
#endif
#ifdef __3DS__
    secondPartStartX = std::max(0.f, vm->sprite->startPixelInclusive.x + vm->sprite->textureWidth * .5f -
                                         TextHelper::Measure(buf, fontWidth) * .5f);
#else
    secondPartStartX = vm->sprite->startPixelInclusive.x + vm->sprite->textureWidth / 2.0f -
                       ((f32)strlen(buf) * (f32)(fontWidth + 1) / 4.0f);
#endif
    const int renderedHeight = this->DrawTextToSprite(
        vm->sprite->sourceFileIndex, secondPartStartX, vm->sprite->startPixelInclusive.y, vm->sprite->textureWidth,
        vm->sprite->textureHeight, fontWidth, vm->fontHeight, textColor, shadowColor, buf);
#ifdef __3DS__
    vm->ctrTextStart = std::max(0.f, float(secondPartStartX - vm->sprite->startPixelInclusive.x));
    vm->ctrTextWidth = TextHelper::Measure(buf, fontWidth);
    vm->ctrTextHeight = renderedHeight;
#endif
    vm->flags.isVisible = true;
    return;
}

ZunResult AnmManager::LoadSurface(i32 surfaceIdx, const char *path)
{
    if (this->surfaces[surfaceIdx] != NULL)
    {
        this->FreeSurface(surfaceIdx);
    }

#ifdef __3DS__
    static_cast<CtrRenderer *>(g_GfxBackend)->SynchronizeAssets();
    CtrPresentation::LoadSurface(surfaceIdx, path);
    if (CtrPresentation::ReplacesSurface(surfaceIdx))
    {
        // These menus only copy the full screen. Keep the dimensions for the
        // copy call without decoding a second background behind the artwork.
        for (const char *image : {"data/title/title00.jpg", "data/title/select00.jpg", "data/result/result.jpg"})
        {
            if (std::strcmp(path, image) != 0)
                continue;
            surfaces[surfaceIdx] = SDL_CreateRGBSurfaceWithFormatFrom(
                nullptr, GAME_WINDOW_WIDTH, GAME_WINDOW_HEIGHT, 24, GAME_WINDOW_WIDTH * 3, SDL_PIXELFORMAT_RGB24);
            if (surfaces[surfaceIdx])
            {
                deferredMenuImages[surfaceIdx] = image;
                return ZUN_SUCCESS;
            }
            break;
        }
        // Scrolling endings need the original pixels for cropped copies.
        surfaces[surfaceIdx] = LoadToSurfaceWithFormat(path, SDL_PIXELFORMAT_RGB24);
        return surfaces[surfaceIdx] ? ZUN_SUCCESS : ZUN_ERROR;
    }
    u32 width, height;
    surfaceTextures[surfaceIdx] = static_cast<CtrRenderer *>(g_GfxBackend)->LoadPreparedTexture(path, width, height);
    if (surfaceTextures[surfaceIdx])
    {
        surfaces[surfaceIdx] =
            SDL_CreateRGBSurfaceWithFormatFrom(nullptr, width, height, 24, width * 3, SDL_PIXELFORMAT_RGB24);
        if (surfaces[surfaceIdx])
            return ZUN_SUCCESS;
        g_GfxBackend->DeleteTexture(surfaceTextures[surfaceIdx]);
        surfaceTextures[surfaceIdx] = 0;
    }
#endif
    this->surfaces[surfaceIdx] = LoadToSurfaceWithFormat(path, SDL_PIXELFORMAT_RGB24);

    if (this->surfaces[surfaceIdx] == NULL)
    {
        return ZUN_ERROR;
    }

    return ZUN_SUCCESS;
}

void AnmManager::ReleaseSurface(i32 surfaceIdx)
{
    this->FreeSurface(surfaceIdx);
#ifdef __3DS__
    // ReleaseSurface ends the scene. LoadSurface crossfades its replacement.
    CtrPresentation::ReleaseSurface(surfaceIdx);
#endif
}

void AnmManager::FreeSurface(i32 surfaceIdx)
{
#ifdef __3DS__
    deferredMenuImages[surfaceIdx] = nullptr;
    if (surfaceTextures[surfaceIdx])
    {
        g_GfxBackend->DeleteTexture(surfaceTextures[surfaceIdx]);
        surfaceTextures[surfaceIdx] = 0;
    }
#endif
    if (this->surfaces[surfaceIdx] != NULL)
    {
        SDL_FreeSurface(this->surfaces[surfaceIdx]);
        this->surfaces[surfaceIdx] = NULL;
    }
}

void AnmManager::CopySurfaceToBackBuffer(i32 surfaceIdx, i32 srcX, i32 srcY, i32 dstX, i32 dstY)
{
    SDL_Surface *srcSurface = this->surfaces[surfaceIdx];

    if (srcSurface == NULL)
    {
        return;
    }

    CopySurfaceRectToBackBuffer(surfaceIdx, dstX, dstY, srcX, srcY, srcSurface->w - srcX, srcSurface->h - srcY);
}

void AnmManager::CopySurfaceRectToBackBuffer(i32 surfaceIdx, i32 dstX, i32 dstY, i32 rectLeft, i32 rectTop,
                                             i32 rectWidth, i32 rectHeight)
{
    SDL_Surface *srcSurface = this->surfaces[surfaceIdx];

    if (srcSurface == NULL)
    {
        return;
    }

#ifdef __3DS__
    CtrPresentation::MarkScene();
    if (CtrPresentation::ReplacesSurface(surfaceIdx) && dstX == 0 && dstY == 0 && rectLeft == 0 && rectTop == 0 &&
        rectWidth == srcSurface->w && rectHeight == srcSurface->h)
    {
        // Compose fitted artwork once across the physical screen.
        g_GfxBackend->SetClearColor(0, 0, 0, 0);
        g_GfxBackend->Clear(CLEAR_COLOR_BUFFER);
        return;
    }
    // A crop or a discarded replacement needs real pixels before upload.
    if (const char *image = deferredMenuImages[surfaceIdx])
    {
        SDL_Surface *decoded = LoadToSurfaceWithFormat(image, SDL_PIXELFORMAT_RGB24);
        if (!decoded)
            return;
        SDL_FreeSurface(srcSurface);
        surfaces[surfaceIdx] = srcSurface = decoded;
        deferredMenuImages[surfaceIdx] = nullptr;
    }
#endif
    ApplySurfaceToColorBuffer(srcSurface, (SDL_Rect){.x = rectLeft, .y = rectTop, .w = rectWidth, .h = rectHeight},
                              (SDL_Rect){.x = dstX, .y = dstY, .w = rectWidth, .h = rectHeight});
}

void AnmManager::TakeScreenshot(i32 textureId, i32 left, i32 top, i32 width, i32 height)
{
    u8 *backBufferPixels = NULL;
    u8 *dstFormatPixels = NULL;
    SDL_Surface *dstFormatSurface = NULL;
    SDL_Rect stretchDstRect;
    SDL_Rect stretchSrcRect;
    SDL_Surface *stretchedSurface = NULL;
    SDL_Surface *unstretchedSurface = NULL;

    // OpenGL throws an error specifically for negative W / H and pixels are undefined for 0 inputs.
    if (this->textures[textureId].handle == 0 || width <= 0 || height <= 0)
    {
        return;
    }

    this->SetCurrentTexture(this->textures[textureId].handle);

    backBufferPixels =
        new u8[((u32)(width * WIDTH_RESOLUTION_SCALE + 1)) * ((u32)(height * HEIGHT_RESOLUTION_SCALE + 1)) * 4];

    g_GfxBackend->ReadPixels(left * WIDTH_RESOLUTION_SCALE + VIEWPORT_OFF_X,
                             GAME_WINDOW_HEIGHT_REAL - ((top + height) * HEIGHT_RESOLUTION_SCALE) - VIEWPORT_OFF_Y,
                             width * WIDTH_RESOLUTION_SCALE, height * HEIGHT_RESOLUTION_SCALE, backBufferPixels);

    unstretchedSurface = SDL_CreateRGBSurfaceWithFormatFrom(backBufferPixels, width * WIDTH_RESOLUTION_SCALE,
                                                            height * HEIGHT_RESOLUTION_SCALE, 32,
                                                            width * WIDTH_RESOLUTION_SCALE * 4, SDL_PIXELFORMAT_RGBA32);
    stretchedSurface = SDL_CreateRGBSurfaceWithFormat(0, this->textures[textureId].width,
                                                      this->textures[textureId].height, 32, SDL_PIXELFORMAT_RGBA32);

    if (unstretchedSurface == NULL || stretchedSurface == NULL)
    {
        goto cleanup;
    }

    // Flip texture coordinates from D3D to OpenGL orientation.
    FlipSurface(unstretchedSurface);

    stretchSrcRect.x = 0;
    stretchSrcRect.y = 0;
    stretchSrcRect.h = height * HEIGHT_RESOLUTION_SCALE;
    stretchSrcRect.w = width * WIDTH_RESOLUTION_SCALE;

    stretchDstRect.x = 0;
    stretchDstRect.y = 0;
    stretchDstRect.h = this->textures[textureId].height;
    stretchDstRect.w = this->textures[textureId].width;

    if (SDL_SoftStretchLinear(unstretchedSurface, &stretchSrcRect, stretchedSurface, &stretchDstRect) < 0)
    {
        goto cleanup;
    }

    dstFormatSurface =
        SDL_ConvertSurfaceFormat(stretchedSurface, g_TextureFormatSDLMapping[this->textures[textureId].format], 0);

    if (dstFormatSurface == NULL)
    {
        goto cleanup;
    }

    dstFormatPixels =
        ExtractSurfacePixels(dstFormatSurface, g_TextureFormatBytesPerPixel[this->textures[textureId].format]);

    g_GfxBackend->SetTextureImage(this->textures[textureId].width, this->textures[textureId].height,
                                  g_TextureFormatTypeGfxMapping[this->textures[textureId].format],
                                  g_TextureFormatTypeMapping[this->textures[textureId].format], dstFormatPixels);

cleanup:
    SDL_FreeSurface(unstretchedSurface);
    SDL_FreeSurface(stretchedSurface);
    SDL_FreeSurface(dstFormatSurface);
    delete[] backBufferPixels;
    delete[] dstFormatPixels;
}

void AnmManager::ApplySurfaceToColorBuffer(SDL_Surface *src, const SDL_Rect &srcRect, const SDL_Rect &dstRect)
{
    ZunViewport originalViewport;
    ZunViewport fullscreenViewport;

    if (srcRect.w <= 0 || srcRect.h <= 0)
    {
        return;
    }

    originalViewport.Get();

    fullscreenViewport.x = 0;
    fullscreenViewport.y = 0;
    fullscreenViewport.height = GAME_WINDOW_HEIGHT;
    fullscreenViewport.width = GAME_WINDOW_WIDTH;
    fullscreenViewport.minZ = 0.0f;
    fullscreenViewport.maxZ = 1.0f;

    fullscreenViewport.Set();

    this->SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);

    u32 textureWidth = BitCeil((u32)src->w);
    u32 textureHeight = BitCeil((u32)src->h);
    bool temporaryTexture = true;
#ifdef __3DS__
    GfxTextureHandle *cachedTexture = nullptr;
    for (u32 i = 0; i < ARRAY_SIZE(surfaces); ++i)
        if (surfaces[i] == src)
        {
            cachedTexture = &surfaceTextures[i];
            break;
        }
    if (cachedTexture && *cachedTexture)
    {
        SetCurrentTexture(*cachedTexture);
        temporaryTexture = false;
    }
    else
#endif
    {
        // Cache immutable surfaces until ReleaseSurface.
        FlushVertexBuffer();
        CreateTextureObject();
        g_GfxBackend->SetTextureImage(textureWidth, textureHeight, PIXEL_RGB, PIXEL_UNSIGNED_BYTE, NULL);
        u8 *surfaceData = ExtractSurfacePixels(src, 3);
        g_GfxBackend->SetTextureSubImage(0, 0, src->w, src->h, surfaceData);
        delete[] surfaceData;
#ifdef __3DS__
        if (cachedTexture)
        {
            *cachedTexture = currentTextureHandle;
            temporaryTexture = false;
        }
#endif
    }

    VertexTex1DiffuseXyz verts[4];

    verts[0].position = ZunVec3(dstRect.x, dstRect.y, 0.0f);
    verts[1].position = ZunVec3(dstRect.x + dstRect.w, dstRect.y, 0.0f);
    verts[2].position = ZunVec3(dstRect.x, dstRect.y + dstRect.h, 0.0f);
    verts[3].position = ZunVec3(dstRect.x + dstRect.w, dstRect.y + dstRect.h, 0.0f);

    const f32 u0 = (f32)srcRect.x / textureWidth;
    const f32 v0 = (f32)srcRect.y / textureHeight;
    const f32 u1 = (f32)(srcRect.x + srcRect.w) / textureWidth;
    const f32 v1 = (f32)(srcRect.y + srcRect.h) / textureHeight;
    verts[0].textureUV = ZunVec2(u0, v0);
    verts[1].textureUV = ZunVec2(u1, v0);
    verts[2].textureUV = ZunVec2(u0, v1);
    verts[3].textureUV = ZunVec2(u1, v1);

    this->SetVertexAttributes(VERTEX_ATTR_TEX_COORD);

    this->SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(*verts), &verts[0].position);
    this->SetAttributePointer(VERTEX_ARRAY_TEX_COORD, sizeof(*verts), &verts[0].textureUV);

    this->SetColorOp(COMPONENT_ALPHA, COLOR_OP_REPLACE);
    this->SetColorOp(COMPONENT_RGB, COLOR_OP_REPLACE);

    this->SetDepthMask(false);
    this->SetDepthFunc(DEPTH_FUNC_ALWAYS);

    this->BackendDrawCall();

    this->SetColorOp(COMPONENT_ALPHA, COLOR_OP_MODULATE);
    this->SetColorOp(COMPONENT_RGB, COLOR_OP_MODULATE);

    if (temporaryTexture)
        g_GfxBackend->DeleteTexture(this->currentTextureHandle);

    this->SetCurrentSprite(NULL);
    this->SetCurrentTexture(0);
    this->SetCurrentBlendMode(0xff);

    originalViewport.Set();
}
