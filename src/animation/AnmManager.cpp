#include "animation/AnmManager.hpp"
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
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/rendering/SpriteTransform.hpp"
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
#include <array>
#include <string>

#include <SDL2/SDL_image.h>
#include <SDL2/SDL_rwops.h>
#include <SDL2/SDL_surface.h>

#ifdef __3DS__
using CtrSpriteTransform::RoundPixel;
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
    if (!reuse)
    {
        this->ReleaseAnm(anmIdx);
        this->anmFiles[anmIdx] = (AnmRawEntry *)FileSystem::ReadFile(path, 0).data;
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
    const bool playfieldTextCanvas = playfieldText && !CtrLayout::Original();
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

void AnmManager::LoadSprite(u32 spriteIdx, const AnmLoadedSprite *sprite)
{
    this->sprites[spriteIdx] = *sprite;
    this->sprites[spriteIdx].spriteId = this->maybeLoadedSpriteCount++;

    // UVs span texel boundaries; rasterization samples the pixel centers inside them.
    this->sprites[spriteIdx].uvStart.x =
        this->sprites[spriteIdx].startPixelInclusive.x / this->sprites[spriteIdx].textureWidth;
    this->sprites[spriteIdx].uvEnd.x =
        this->sprites[spriteIdx].endPixelInclusive.x / this->sprites[spriteIdx].textureWidth;
    this->sprites[spriteIdx].uvStart.y =
        this->sprites[spriteIdx].startPixelInclusive.y / this->sprites[spriteIdx].textureHeight;
    this->sprites[spriteIdx].uvEnd.y =
        this->sprites[spriteIdx].endPixelInclusive.y / this->sprites[spriteIdx].textureHeight;

    this->sprites[spriteIdx].widthPx =
        this->sprites[spriteIdx].endPixelInclusive.x - this->sprites[spriteIdx].startPixelInclusive.x;
    this->sprites[spriteIdx].heightPx =
        this->sprites[spriteIdx].endPixelInclusive.y - this->sprites[spriteIdx].startPixelInclusive.y;
}

ZunResult AnmManager::SetActiveSprite(AnmVm *vm, u32 sprite_index)
{
    if (this->sprites[sprite_index].sourceFileIndex < 0)
    {
        return ZUN_ERROR;
    }

    vm->activeSpriteIndex = (i16)sprite_index;
    vm->sprite = this->sprites + sprite_index;
    vm->matrix.Identity();
    vm->matrix.m[0][0] = vm->sprite->widthPx / vm->sprite->textureWidth;
    vm->matrix.m[1][1] = vm->sprite->heightPx / vm->sprite->textureHeight;

    return ZUN_SUCCESS;
}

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

ZunResult AnmManager::DrawOrthographic(const AnmVm *vm, bool roundToPixel)
{
    float triangleX1, triangleX2, triangleY1, triangleY2;
    if (roundToPixel)
    {
        // Round to OpenGL pixel boundaries. See inverseViewportMatrix().

        g_PrimitivesToDrawVertexBuf[0].position.x = RoundPixel(g_PrimitivesToDrawVertexBuf[0].position.x);
        g_PrimitivesToDrawVertexBuf[2].position.x = g_PrimitivesToDrawVertexBuf[0].position.x;
        g_PrimitivesToDrawVertexBuf[1].position.x = RoundPixel(g_PrimitivesToDrawVertexBuf[1].position.x);
        g_PrimitivesToDrawVertexBuf[3].position.x = g_PrimitivesToDrawVertexBuf[1].position.x;
        g_PrimitivesToDrawVertexBuf[0].position.y = RoundPixel(g_PrimitivesToDrawVertexBuf[0].position.y);
        g_PrimitivesToDrawVertexBuf[1].position.y = g_PrimitivesToDrawVertexBuf[0].position.y;
        g_PrimitivesToDrawVertexBuf[2].position.y = RoundPixel(g_PrimitivesToDrawVertexBuf[2].position.y);
        g_PrimitivesToDrawVertexBuf[3].position.y = g_PrimitivesToDrawVertexBuf[2].position.y;
    }
    g_PrimitivesToDrawVertexBuf[0].position.z = g_PrimitivesToDrawVertexBuf[1].position.z =
        g_PrimitivesToDrawVertexBuf[2].position.z = g_PrimitivesToDrawVertexBuf[3].position.z = vm->pos.z;

    triangleX1 = ZUN_MAX(g_PrimitivesToDrawVertexBuf[0].position.x, g_PrimitivesToDrawVertexBuf[1].position.x);
    triangleX2 = ZUN_MIN(g_PrimitivesToDrawVertexBuf[0].position.x, g_PrimitivesToDrawVertexBuf[1].position.x);
    triangleY1 = ZUN_MAX(g_PrimitivesToDrawVertexBuf[0].position.y, g_PrimitivesToDrawVertexBuf[2].position.y);
    triangleY2 = ZUN_MIN(g_PrimitivesToDrawVertexBuf[0].position.y, g_PrimitivesToDrawVertexBuf[2].position.y);
    if (!roundToPixel)
    {
        triangleX1 = ZUN_MAX(g_PrimitivesToDrawVertexBuf[2].position.x, triangleX1);
        triangleX1 = ZUN_MAX(g_PrimitivesToDrawVertexBuf[3].position.x, triangleX1);

        triangleY1 = ZUN_MAX(g_PrimitivesToDrawVertexBuf[0].position.y, g_PrimitivesToDrawVertexBuf[1].position.y);
        triangleY1 = ZUN_MAX(g_PrimitivesToDrawVertexBuf[2].position.y, triangleY1);
        triangleY1 = ZUN_MAX(g_PrimitivesToDrawVertexBuf[3].position.y, triangleY1);

        triangleX2 = ZUN_MIN(g_PrimitivesToDrawVertexBuf[2].position.x, triangleX2);
        triangleX2 = ZUN_MIN(g_PrimitivesToDrawVertexBuf[3].position.x, triangleX2);

        triangleY2 = ZUN_MIN(g_PrimitivesToDrawVertexBuf[0].position.y, g_PrimitivesToDrawVertexBuf[1].position.y);
        triangleY2 = ZUN_MIN(g_PrimitivesToDrawVertexBuf[2].position.y, triangleY2);
        triangleY2 = ZUN_MIN(g_PrimitivesToDrawVertexBuf[3].position.y, triangleY2);
    }

    if (triangleX1 < g_Supervisor.viewport.x || triangleY1 < g_Supervisor.viewport.y ||
        triangleX2 > (g_Supervisor.viewport.x + g_Supervisor.viewport.width) ||
        triangleY2 > (g_Supervisor.viewport.y + g_Supervisor.viewport.height))
    {
        return ZUN_SUCCESS;
    }

    if (this->currentSprite != vm->sprite)
    {
        this->currentSprite = vm->sprite;
        g_PrimitivesToDrawVertexBuf[0].textureUV.x = g_PrimitivesToDrawVertexBuf[2].textureUV.x =
            vm->sprite->uvStart.x + vm->uvScrollPos.x;
        g_PrimitivesToDrawVertexBuf[1].textureUV.x = g_PrimitivesToDrawVertexBuf[3].textureUV.x =
            vm->sprite->uvEnd.x + vm->uvScrollPos.x;
        g_PrimitivesToDrawVertexBuf[0].textureUV.y = g_PrimitivesToDrawVertexBuf[1].textureUV.y =
            vm->sprite->uvStart.y + vm->uvScrollPos.y;
        g_PrimitivesToDrawVertexBuf[2].textureUV.y = g_PrimitivesToDrawVertexBuf[3].textureUV.y =
            vm->sprite->uvEnd.y + vm->uvScrollPos.y;

        this->SetCurrentTexture(this->textures[vm->sprite->sourceFileIndex].handle);
    }

    if (((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1) == 0)
    {
        this->SetVertexAttributes(VERTEX_ATTR_TEX_COORD);
    }
    else
    {
        this->SetVertexAttributes(VERTEX_ATTR_TEX_COORD | VERTEX_ATTR_DIFFUSE);
    }

    this->SetRenderStateForVm(vm);

    this->SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);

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

// Append a quad. Desktop backends expand its corners into two triangles.

ZunResult AnmManager::AddSpriteToDrawBuffer(VertexTex1Xyzrhw *vertices)
{
#ifdef __3DS__
    auto *allocation = static_cast<CtrRenderer *>(g_GfxBackend)->ReserveSpriteVertices(4);
    if (!allocation)
        return ZUN_ERROR;
    // Flush immediate-effect vertices before reserving a contiguous sprite batch.
    if (this->spritesToDraw && allocation != this->vertexBufferEndPtr)
        this->FlushVertexBuffer();
    if (!this->spritesToDraw)
        this->vertexBufferStartPtr = this->vertexBufferEndPtr = allocation;
    CtrGraphics::PackQuad(this->vertexBufferEndPtr, vertices, this->dirtytTextureFactor);
    this->vertexBufferEndPtr += 4;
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
#endif

    this->spritesToDraw++;

    return ZUN_SUCCESS;
}

ZunResult AnmManager::DrawNoRotation(const AnmVm *vm)
{
#ifdef __3DS__
    if (NeedsTextHeight(vm))
        return DrawSizedText(this, vm, &AnmManager::DrawNoRotation);
#endif
    float fVar2;
    float fVar3;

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
    fVar2 = (vm->sprite->widthPx * vm->scaleX) / 2.0f;
    fVar3 = (vm->sprite->heightPx * vm->scaleY) / 2.0f;
    if ((vm->flags.anchor & AnmVmAnchor_Left) == 0)
    {
        g_PrimitivesToDrawVertexBuf[0].position.x = g_PrimitivesToDrawVertexBuf[2].position.x = vm->pos.x - fVar2;
        g_PrimitivesToDrawVertexBuf[1].position.x = g_PrimitivesToDrawVertexBuf[3].position.x = fVar2 + vm->pos.x;
    }
    else
    {
        g_PrimitivesToDrawVertexBuf[0].position.x = g_PrimitivesToDrawVertexBuf[2].position.x = vm->pos.x;
        g_PrimitivesToDrawVertexBuf[1].position.x = g_PrimitivesToDrawVertexBuf[3].position.x =
            fVar2 + vm->pos.x + fVar2;
    }
    if ((vm->flags.anchor & AnmVmAnchor_Top) == 0)
    {
        g_PrimitivesToDrawVertexBuf[0].position.y = g_PrimitivesToDrawVertexBuf[1].position.y = vm->pos.y - fVar3;
        g_PrimitivesToDrawVertexBuf[2].position.y = g_PrimitivesToDrawVertexBuf[3].position.y = fVar3 + vm->pos.y;
    }
    else
    {
        g_PrimitivesToDrawVertexBuf[0].position.y = g_PrimitivesToDrawVertexBuf[1].position.y = vm->pos.y;
        g_PrimitivesToDrawVertexBuf[2].position.y = g_PrimitivesToDrawVertexBuf[3].position.y =
            fVar3 + vm->pos.y + fVar3;
    }
    return this->DrawOrthographic(vm, true);
}

void AnmManager::TranslateRotation(VertexTex1Xyzrhw *param_1, f32 x, f32 y, f32 sine, f32 cosine, f32 xOffset,
                                   f32 yOffset)
{
    param_1->position.x = x * cosine + y * sine + xOffset;
    param_1->position.y = -x * sine + y * cosine + yOffset;
    return;
}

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
    const auto rotation = CtrSpriteTransform::RotationFor(z);
    zSine = rotation.sine;
    zCosine = rotation.cosine;
#else
    fsincos_wrapper(&zSine, &zCosine, z);
#endif
    xOffset = RoundPixel(vm->pos.x);
    yOffset = RoundPixel(vm->pos.y);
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
    return this->DrawOrthographic(vm, false);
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
    return this->DrawOrthographic(vm, false);
}

ZunResult AnmManager::Draw3(const AnmVm *vm)
{
#ifdef __3DS__
    if (NeedsTextHeight(vm))
        return DrawSizedText(this, vm, &AnmManager::Draw3);
#endif
    ZunMatrix worldTransformMatrix;
    ZunMatrix rotationMatrix;
    ZunMatrix textureMatrix;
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

    ZunMatrix originalView = this->dirtyTransformMatrices[MATRIX_VIEW];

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

    ZunMatrix modelView;
    if ((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF & 1) != 0)
    {
        modelView = originalView * worldTransformMatrix;
        this->SetTransformMatrix(MATRIX_VIEW, modelView);
    }
    else
    {
#ifdef __3DS__
        CtrSpriteTransform::TransformQuad(worldTransformMatrix, this->vertexBufferContents[3].position,
                                          g_PrimitivesToDrawVertexBuf);
#else
        for (int i = 0; i < 4; i++)
            g_PrimitivesToDrawVertexBuf[i].position =
                ZunVec4(worldTransformMatrix * this->vertexBufferContents[i].position, 1.0f);
#endif

        g_PrimitivesToDrawVertexBuf[0].textureUV.x = g_PrimitivesToDrawVertexBuf[2].textureUV.x =
            vm->sprite->uvStart.x + vm->uvScrollPos.x;
        g_PrimitivesToDrawVertexBuf[1].textureUV.x = g_PrimitivesToDrawVertexBuf[3].textureUV.x =
            vm->sprite->uvEnd.x + vm->uvScrollPos.x;
        g_PrimitivesToDrawVertexBuf[0].textureUV.y = g_PrimitivesToDrawVertexBuf[1].textureUV.y =
            vm->sprite->uvStart.y + vm->uvScrollPos.y;
        g_PrimitivesToDrawVertexBuf[2].textureUV.y = g_PrimitivesToDrawVertexBuf[3].textureUV.y =
            vm->sprite->uvEnd.y + vm->uvScrollPos.y;
    }

    if (this->currentSprite != vm->sprite)
    {
        this->currentSprite = vm->sprite;
        if ((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF & 1) != 0)
        {
            textureMatrix = vm->matrix;
            textureMatrix.m[3][0] = vm->sprite->uvStart.x + vm->uvScrollPos.x;
            textureMatrix.m[3][1] = vm->sprite->uvStart.y + vm->uvScrollPos.y;

            this->SetTransformMatrix(MATRIX_TEXTURE, textureMatrix);
        }

        this->SetCurrentTexture(this->textures[vm->sprite->sourceFileIndex].handle);
    }

    if (((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1) == 0)
    {
        this->SetVertexAttributes(VERTEX_ATTR_TEX_COORD);
    }
    else
    {
        this->SetVertexAttributes(VERTEX_ATTR_TEX_COORD | VERTEX_ATTR_DIFFUSE);
    }

    this->SetRenderStateForVm(vm);

    if ((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF & 1) == 0)
    {

        this->AddSpriteToDrawBuffer(g_PrimitivesToDrawVertexBuf);
    }
    else
    {
        this->SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(*g_PrimitivesToDrawUnknown),
                                  &g_PrimitivesToDrawUnknown[0].position);
        this->SetAttributePointer(VERTEX_ARRAY_TEX_COORD, sizeof(*g_PrimitivesToDrawUnknown),
                                  &g_PrimitivesToDrawUnknown[0].textureUV);
        this->SetAttributePointer(VERTEX_ARRAY_DIFFUSE, sizeof(*g_PrimitivesToDrawUnknown),
                                  &g_PrimitivesToDrawUnknown[0].diffuse);

        this->BackendDrawCall();
        this->SetTransformMatrix(MATRIX_VIEW, originalView);
    }

    return ZUN_SUCCESS;
}

ZunResult AnmManager::Draw2(const AnmVm *vm)
{
#ifdef __3DS__
    if (NeedsTextHeight(vm))
        return DrawSizedText(this, vm, &AnmManager::Draw2);
#endif
    ZunMatrix worldTransformMatrix;
    ZunMatrix unusedMatrix;
    ZunMatrix textureMatrix;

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
    worldTransformMatrix.m[3][0] = RoundPixel(vm->pos.x);
    worldTransformMatrix.m[3][1] = -RoundPixel(vm->pos.y);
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

    ZunMatrix originalView = this->dirtyTransformMatrices[MATRIX_VIEW];
    ZunMatrix modelView;

    if ((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF & 1) != 0)
    {
        modelView = originalView * worldTransformMatrix;
        this->SetTransformMatrix(MATRIX_VIEW, modelView);
    }
    else
    {
#ifdef __3DS__
        CtrSpriteTransform::TransformQuad(worldTransformMatrix, this->vertexBufferContents[3].position,
                                          g_PrimitivesToDrawVertexBuf);
#else
        for (int i = 0; i < 4; i++)
            g_PrimitivesToDrawVertexBuf[i].position =
                ZunVec4(worldTransformMatrix * this->vertexBufferContents[i].position, 1.0f);
#endif

        g_PrimitivesToDrawVertexBuf[0].textureUV.x = g_PrimitivesToDrawVertexBuf[2].textureUV.x =
            vm->sprite->uvStart.x + vm->uvScrollPos.x;
        g_PrimitivesToDrawVertexBuf[1].textureUV.x = g_PrimitivesToDrawVertexBuf[3].textureUV.x =
            vm->sprite->uvEnd.x + vm->uvScrollPos.x;
        g_PrimitivesToDrawVertexBuf[0].textureUV.y = g_PrimitivesToDrawVertexBuf[1].textureUV.y =
            vm->sprite->uvStart.y + vm->uvScrollPos.y;
        g_PrimitivesToDrawVertexBuf[2].textureUV.y = g_PrimitivesToDrawVertexBuf[3].textureUV.y =
            vm->sprite->uvEnd.y + vm->uvScrollPos.y;
    }
    if (this->currentSprite != vm->sprite)
    {
        this->currentSprite = vm->sprite;
        if ((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF & 1) != 0)
        {
            textureMatrix = vm->matrix;
            textureMatrix.m[3][0] = vm->sprite->uvStart.x + vm->uvScrollPos.x;
            textureMatrix.m[3][1] = vm->sprite->uvStart.y + vm->uvScrollPos.y;

            this->SetTransformMatrix(MATRIX_TEXTURE, textureMatrix);
        }

        this->SetCurrentTexture(this->textures[vm->sprite->sourceFileIndex].handle);

        if (((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF) & 1) == 0)
        {
            this->SetVertexAttributes(VERTEX_ATTR_TEX_COORD);
        }
        else
        {
            this->SetVertexAttributes(VERTEX_ATTR_TEX_COORD | VERTEX_ATTR_DIFFUSE);
        }
    }

    this->SetRenderStateForVm(vm);

    if ((g_Supervisor.cfg.opts >> GCOS_DONT_USE_VERTEX_BUF & 1) == 0)
    {
        this->AddSpriteToDrawBuffer(g_PrimitivesToDrawVertexBuf);
    }
    else
    {
        this->SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(*g_PrimitivesToDrawUnknown),
                                  &g_PrimitivesToDrawUnknown[0].position);
        this->SetAttributePointer(VERTEX_ARRAY_TEX_COORD, sizeof(*g_PrimitivesToDrawUnknown),
                                  &g_PrimitivesToDrawUnknown[0].textureUV);
        this->SetAttributePointer(VERTEX_ARRAY_DIFFUSE, sizeof(*g_PrimitivesToDrawUnknown),
                                  &g_PrimitivesToDrawUnknown[0].diffuse);

        this->BackendDrawCall();

        this->SetTransformMatrix(MATRIX_VIEW, originalView);
    }

    return ZUN_SUCCESS;
}

#define AnmF32Arg(index) (*(LE<f32> *)&curInstr->args[index])
#define AnmI32Arg(index) (*(LE<i32> *)&curInstr->args[index])
#define AnmU32Arg(index) (*(LE<u32> *)&curInstr->args[index])
#define AnmI16Arg(index) (*(LE<i16> *)&curInstr->args[index])

i32 AnmManager::ExecuteScript(AnmVm *vm)
{
    const AnmRawInstr *curInstr;
    const AnmRawInstr *nextInstr;
    ZunColor local_28;
    ZunColor local_2c;
    f32 local_30;
    i32 local_34;
    i32 local_38;
    f32 local_3c;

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
    if (vm->angleVel.x != 0.0f)
    {
        vm->rotation.x =
            utils::AddNormalizeAngle(vm->rotation.x, g_Supervisor.effectiveFramerateMultiplier * vm->angleVel.x);
    }
    if (vm->angleVel.y != 0.0f)
    {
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
        local_2c = vm->alphaInterpInitial;
        local_28 = vm->alphaInterpFinal;
        local_30 = vm->alphaInterpTime.AsFramesFloat() / (f32)vm->alphaInterpEndTime;
        if (local_30 >= 1.0f)
        {
            local_30 = 1.0;
        }
        for (local_38 = 0; local_38 < 4; local_38++)
        {
            local_34 = ((f32)COLOR_GET_COMPONENT(local_28, local_38) - (f32)COLOR_GET_COMPONENT(local_2c, local_38)) *
                           local_30 +
                       COLOR_GET_COMPONENT(local_2c, local_38);
            if (local_34 < 0)
            {
                local_34 = 0;
            }
            COLOR_SET_COMPONENT(local_2c, local_38, local_34 >= 256 ? 255 : local_34);
        }
        vm->color = local_2c;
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
    return 0;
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
        // Full background copies use prepared artwork. Cropped copies need source pixels.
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
