#include <string>
#include "graphics/TextHelper.hpp"
#include "graphics/LinearStretch.hpp"
#include "graphics/StageCaptionSurface.hpp"
#include "core/GameErrorContext.hpp"
#include "core/GameWindow.hpp"
#include "core/Supervisor.hpp"
#include "gameplay/Gui.hpp"
#include "core/i18n.hpp"

#include "thirdparty/sjis_converter.h"

#include <SDL2/SDL_ttf.h>
#include <algorithm>
#include <cstring>
#include <vector>
#include <array>
#include <map>
#include <new>
#include "core/FileSystem.hpp"
#ifdef __3DS__
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/system/ContentAssets.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#endif

static TTF_Font *g_Font;
// The part of g_TextBufferSurface the previous text render may have left non-transparent.
static SDL_Rect g_TextBufferWritten;
// Narrows a rendered line that is wider than its destination instead of letting it clip.
static SDL_Surface *CondenseToWidth(SDL_Surface *source, int width)
{
    if (!source || source->w <= width)
        return source;
    auto *fitted = SDL_CreateRGBSurfaceWithFormat(0, width, source->h, 32, source->format->format);
    if (!fitted)
        return source;
    if (LinearStretch(source, nullptr, fitted, nullptr) < 0)
    {
        SDL_FreeSurface(fitted);
        return source;
    }
    SDL_FreeSurface(source);
    return fitted;
}
static std::array<std::vector<u8>, 3> fontData;
static std::map<std::pair<int, int>, TTF_Font *> fonts;
#ifdef __3DS__
// The port sets translated text in an enlarged face with fitted lines. OG mode keeps the PC's
// MS Gothic metrics while a game or replay runs (the Gui exists), so every string fits the PC
// text canvas as on PC.
static bool TranslatedTypography()
{
    return CtrSettings::English() && !fontData[1].empty() && !(CtrLayout::Original() && g_Gui.impl);
}
#endif
static TTF_Font *FontAtSize(int size, TextHelper::FontRole role = TextHelper::FontRole::Standard)
{
#ifdef __3DS__
    const bool english = TranslatedTypography();
#else
    const bool english = false;
#endif
    const bool scaled = role == TextHelper::FontRole::SpellTitle || role == TextHelper::FontRole::MusicTitle;
    const int face = english ? (scaled && !fontData[2].empty() ? 2 : 1) : 0;
    const auto key = std::make_pair(face, size);
    if (auto found = fonts.find(key); found != fonts.end())
        return found->second;
    const auto &data = fontData[face];
    // Match visible MS Gothic letter height; Biolinum has smaller ink at equal point sizes.
    const int rasterSize = english ? (size * 22 + 7) / 15 : size;
    auto *font = TTF_OpenFontRW(SDL_RWFromConstMem(data.data(), data.size()), 1, rasterSize);
    if (font)
        fonts[key] = font;
    return font;
}
static void ReadFont(const char *path, std::vector<u8> &data)
{
    if (FILE *file = FileSystem::FopenUTF8(path, "rb"))
    {
        fseek(file, 0, SEEK_END);
        data.resize(ftell(file));
        rewind(file);
        if (fread(data.data(), 1, data.size(), file) != data.size())
            data.clear();
        fclose(file);
    }
}

TextHelper::TextHelper()
{
    //    this->format = (D3DFORMAT)-1;
    //    this->width = 0;
    //    this->height = 0;
    //    this->hdc = 0;
    //    this->gdiObj2 = 0;
    //    this->gdiObj = 0;
    //    this->buffer = NULL;
}

TextHelper::~TextHelper()
{
    TTF_Quit();
}

#define TEXT_BUFFER_HEIGHT 64

// Extended to initialize all globals for text helper
ZunResult TextHelper::CreateTextBuffer()
{
    TTF_Init();

    ReadFont(TH_PRIMARY_FONT_FILENAME, fontData[0]);
    if (fontData[0].empty())
        ReadFont(TH_FALLBACK_FONT_FILENAME, fontData[0]);
#ifdef __3DS__
    ReadFont(TH_ENGLISH_FONT_FILENAME, fontData[1]);
    ReadFont(TH_ENGLISH_SPELL_FONT_FILENAME, fontData[2]);
#endif
    g_Font = fontData[0].empty() ? nullptr : FontAtSize(10);
    if (!g_Font)
    {
        std::printf("%s\n", TTF_GetError());

        g_GameErrorContext.Fatal(TH_ERR_FONTS_NOT_FOUND);
        return ZUN_ERROR;
    }

    g_TextBufferSurface =
        SDL_CreateRGBSurfaceWithFormat(0, GAME_WINDOW_WIDTH, TEXT_BUFFER_HEIGHT, 32, SDL_PIXELFORMAT_RGBA32);
    g_TextBufferWritten = {0, 0, GAME_WINDOW_WIDTH, TEXT_BUFFER_HEIGHT};

    if (!g_TextBufferSurface)
        return ZUN_ERROR;
    SDL_SetSurfaceBlendMode(g_TextBufferSurface, SDL_BLENDMODE_NONE);

    return ZUN_SUCCESS;
}

bool TextHelper::InvertAlpha(i32 x, i32 y, i32 spriteWidth, i32 fontHeight)
{
    if (!g_TextBufferSurface || spriteWidth <= 0 || fontHeight <= 0)
        return false;
    SDL_LockSurface(g_TextBufferSurface);
    // The shared scratch surface can be wider than this label after rendering
    // a music title. Use its actual pitch, so the gradient never wraps across
    // unrelated rows or changes with the previously rendered label's width.
    // RGBA32 pixels read as little-endian words: red in the low byte, alpha in the high byte.
    const int left = std::max<i32>(0, x), right = std::min<i32>(x + spriteWidth, g_TextBufferSurface->w);
    for (int row = std::max<i32>(0, y); row < std::min<i32>(y + fontHeight, g_TextBufferSurface->h); row++)
    {
        auto *pixels =
            reinterpret_cast<u32 *>(static_cast<u8 *>(g_TextBufferSurface->pixels) + row * g_TextBufferSurface->pitch);
        const u32 rg = 256 - (row - y) * 128 / fontHeight, b = 256 - (row - y) * 64 / fontHeight;
        for (int col = left; col < right; col++)
        {
            const u32 pixel = pixels[col];
            if (!(pixel >> 24))
                continue;
            const u32 red = (pixel & 0xff) * rg >> 8, green = (pixel >> 8 & 0xff) * rg >> 8;
            const u32 blue = (pixel >> 16 & 0xff) * b >> 8;
            pixels[col] = (pixel & 0xff000000u) | blue << 16 | green << 8 | red;
        }
    }
    SDL_UnlockSurface(g_TextBufferSurface);

    return true;
}

// Text strings in asset files are encoded using Shift_JIS. This allows RenderTextToTexture to handle both UTF-8 and
// Shift_JIS. This also does not check for overlong encoding, but that shouldn't matter
bool isUTF8Encoded(const char *string)
{
#define UTF8_1BYTE_MASK 0x80
#define UTF8_2BYTE_MASK 0xE0
#define UTF8_3BYTE_MASK 0xF0
#define UTF8_4BYTE_MASK 0xF8

#define UTF8_2NDBYTE_MASK 0xC0

// 0xxx xxxx
#define UTF8_1BYTE_PREFIX 0x00
// 110x xxxx
#define UTF8_2BYTE_PREFIX 0xC0
// 1110 xxxx
#define UTF8_3BYTE_PREFIX 0xE0
// 1111 0xxx
#define UTF8_4BYTE_PREFIX 0xF0

// 10xx xxxx
#define UTF8_2NDBYTE_PREFIX 0x80

    bool isMultiByteParse = false;
    int codepointLen = 0;

    while (*string != '\0')
    {
        unsigned char c = *(unsigned char *)string;

        if (!isMultiByteParse)
        {
            if ((c & UTF8_1BYTE_MASK) != UTF8_1BYTE_PREFIX)
            {
                isMultiByteParse = true;

                if ((c & UTF8_2BYTE_MASK) == UTF8_2BYTE_PREFIX)
                    codepointLen = 1;
                else if ((c & UTF8_3BYTE_MASK) == UTF8_3BYTE_PREFIX)
                    codepointLen = 2;
                else if ((c & UTF8_4BYTE_MASK) == UTF8_4BYTE_PREFIX)
                    codepointLen = 3;
                else
                    return false;
            }
        }
        else
        {
            if ((c & UTF8_2NDBYTE_MASK) != UTF8_2NDBYTE_PREFIX)
                return false;

            if (--codepointLen == 0)
                isMultiByteParse = false;
        }

        string++;
    }

    return true;

#undef UTF8_1BYTE_MASK
#undef UTF8_2BYTE_MASK
#undef UTF8_3BYTE_MASK
#undef UTF8_4BYTE_MASK

#undef UTF8_2NDBYTE_MASK

#undef UTF8_1BYTE_PREFIX
#undef UTF8_2BYTE_PREFIX
#undef UTF8_3BYTE_PREFIX
#undef UTF8_4BYTE_PREFIX

#undef UTF8_2NDBYTE_PREFIX
}

static void DrawBlackShadow(const SDL_Surface &title, SDL_Surface &scratch, int x, int y)
{
    // The scratch buffer was cleared to transparent black. Only coverage changes.
    const int left = std::max(0, -x);
    const int right = std::min(title.w, scratch.w - x);
    const int rows = std::min(title.h, scratch.h - y);
    for (int row = 0; row < rows; row++)
    {
        const auto *source = static_cast<const u8 *>(title.pixels) + row * title.pitch;
        auto *destination = static_cast<u8 *>(scratch.pixels) + (row + y) * scratch.pitch;
        for (int column = left; column < right; column++)
            destination[(column + x) * 4 + 3] = source[column * 4 + 3];
    }
}

void SurfaceOverwriteBlend(SDL_Surface *srcSurface, SDL_Surface *dstSurface, i32 x)
{
    // Source surface is A8R8G8B8
    // Dest surface is RGBA32
    // We want to overwrite dest unless source has alpha 0

    SDL_LockSurface(srcSurface);
    SDL_LockSurface(dstSurface);

    u32 *srcData = (u32 *)srcSurface->pixels;
    const int left = std::max<i32>(0, -x), right = std::min<i32>(srcSurface->w, dstSurface->w - x);

    for (int i = 0; i < std::min(srcSurface->h, dstSurface->h); i++)
    {
        // Little-endian RGBA32 words hold red in the low byte, so only red and blue swap.
        auto *dstRow = reinterpret_cast<u32 *>(static_cast<u8 *>(dstSurface->pixels) + i * dstSurface->pitch);
        for (int j = left; j < right; j++)
        {
            const u32 pixel = srcData[j];
            if (pixel & 0xFF00'0000)
                dstRow[x + j] = (pixel & 0xFF00'FF00) | (pixel >> 16 & 0xFF) | (pixel & 0xFF) << 16;
        }

        srcData += srcSurface->pitch / 4;
    }

    SDL_UnlockSurface(dstSurface);
    SDL_UnlockSurface(srcSurface);
}

void TextHelper::RenderTextToTexture(i32 xPos, i32 yPos, i32 spriteWidth, i32 spriteHeight, i32 fontHeight,
                                     i32 fontWidth, ZunColor textColor, ZunColor shadowColor, const char *string,
                                     TextureData *outTexture, bool balanceSeparator, int *renderedHeight, int wrapWidth,
                                     bool forceWrap, bool centered, bool rightAligned, bool outlined, FontRole role)
{
    char convertedText[1024];
    SDL_Rect finalCopyDst;
    SDL_Rect finalCopySrc;
    SDL_Rect shadowRect;
    SDL_Rect textRect;

    if (!isUTF8Encoded(string))
    {
        char *utf8 = sjis2utf8(string);
        if (!utf8)
            return;
        std::snprintf(convertedText, sizeof(convertedText), "%s", utf8);
        free(utf8);
    }
    else
    {
        std::snprintf(convertedText, sizeof(convertedText), "%s", string);
    }

#ifdef __3DS__
    const std::string translated = CtrContent::Translate(convertedText);
    std::snprintf(convertedText, sizeof(convertedText), "%s", translated.c_str());
#endif
    g_Font = FontAtSize(fontHeight * 2, role);
    if (!g_Font)
        return;
    const bool singleLineTitle = role == FontRole::SpellTitle || role == FontRole::RecordTitle;
#ifdef __3DS__
    const bool english = TranslatedTypography();
    const bool twoRows = balanceSeparator && (CtrSettings::English() || forceWrap) && !singleLineTitle &&
                         !(english && role == FontRole::MusicTitle);
#else
    const bool english = false;
    const bool twoRows = balanceSeparator;
#endif
    const bool fittedLine = english;
    const int lineHeight = english ? (fontHeight * 8 + 2) / 3 : fontHeight * 2 - 2;
    SDL_Color sdlTextColor{Uint8(textColor & 0xff), Uint8((textColor >> 8) & 0xff), Uint8((textColor >> 16) & 0xff),
                           255};
    // Fit at the largest caption draw scale, preserving the same font in both layouts.
    const int captionWidth = 2 * wrapWidth - (outlined ? 8 : 0);
    SDL_Surface *regularText =
        balanceSeparator ? StageCaptionSurface::Render(g_Font, convertedText, sdlTextColor, twoRows, captionWidth,
                                                       centered, rightAligned)
                         : (fittedLine ? StageCaptionSurface::RenderLine(g_Font, convertedText, sdlTextColor,
                                                                         lineHeight, role == FontRole::Dialogue)
                                       : TTF_RenderUTF8_Blended(g_Font, convertedText, sdlTextColor));
    // Plain lines are drawn at xPos and, with the shadow, must end inside the sprite.
    const bool plainLine = !balanceSeparator && !fittedLine;
    const int plainWidth = (spriteWidth - xPos) * 2 - 3;
    if (singleLineTitle)
        regularText = CondenseToWidth(regularText, captionWidth);
    else if (plainLine)
        regularText = CondenseToWidth(regularText, plainWidth);
    if (outlined && regularText)
    {
        auto *outline = StageCaptionSurface::WhiteOutlined(regularText, 4);
        if (outline)
        {
            SDL_FreeSurface(regularText);
            regularText = outline;
        }
    }
    const int captionHeight = regularText ? regularText->h : 32;
    const int copyHeight = balanceSeparator || fittedLine ? (captionHeight + 1) / 2 : 16;
    if (renderedHeight)
        *renderedHeight = copyHeight;
    const int scratchWidth = std::max<i32>(2 * spriteWidth, GAME_WINDOW_WIDTH);
    const int scratchHeight =
        std::max<i32>(balanceSeparator || fittedLine ? captionHeight + 6 : 2 * fontHeight + 6, TEXT_BUFFER_HEIGHT);
    if (!g_TextBufferSurface || g_TextBufferSurface->w < scratchWidth || g_TextBufferSurface->h < scratchHeight)
    {
        SDL_FreeSurface(g_TextBufferSurface);
        g_TextBufferSurface =
            SDL_CreateRGBSurfaceWithFormat(0, scratchWidth, scratchHeight, 32, SDL_PIXELFORMAT_RGBA32);
        g_TextBufferWritten = {0, 0, scratchWidth, scratchHeight};
    }
    if (!g_TextBufferSurface)
    {
        SDL_FreeSurface(regularText);
        return;
    }

    finalCopySrc.x = 0;
    finalCopySrc.y = 0;
    finalCopySrc.w = spriteWidth * 2 - 2;
    finalCopySrc.h = fontHeight * 2 - 2;
    if (balanceSeparator || fittedLine)
    {
        finalCopySrc.w = spriteWidth * 2;
        finalCopySrc.h = captionHeight;
    }

    // Pixels outside the last call's text stayed clear, so only that text and the area this call reads need clearing.
    SDL_Rect cleared;
    SDL_UnionRect(&g_TextBufferWritten, &finalCopySrc, &cleared);
    SDL_FillRect(g_TextBufferSurface, &cleared, 0);
    // The cleared buffer is transparent right of and below the drawn text and its shadow.
    int inkRight = 0, inkBottom = 0;

    // A black dialogue shadow uses the same coverage as the foreground.
    // Avoid a second layout, rasterization and surface conversion.
    if (!outlined && (singleLineTitle || role == FontRole::Dialogue) && !(shadowColor & 0xffffff) && regularText &&
        regularText->format->BytesPerPixel == 4 && regularText->format->Amask == 0xff000000 &&
        !SDL_MUSTLOCK(regularText) && !SDL_MUSTLOCK(g_TextBufferSurface))
    {
        DrawBlackShadow(*regularText, *g_TextBufferSurface, xPos * 2 + 3, 2);
        inkRight = xPos * 2 + 3 + regularText->w;
        inkBottom = regularText->h + 2;
    }
    else if (!outlined && shadowColor != COLOR_WHITE)
    {
        SDL_Surface *shadowText;

        // Render shadow.
        SDL_Color sdlShadowColor;
        sdlShadowColor.a = 0xFF;
        sdlShadowColor.b = (shadowColor >> 16) & 0xFF;
        sdlShadowColor.g = (shadowColor >> 8) & 0xFF;
        sdlShadowColor.r = shadowColor & 0xFF;

        shadowText = balanceSeparator
                         ? StageCaptionSurface::Render(g_Font, convertedText, sdlShadowColor, twoRows, captionWidth,
                                                       centered, rightAligned)
                         : (fittedLine ? StageCaptionSurface::RenderLine(g_Font, convertedText, sdlShadowColor,
                                                                         lineHeight, role == FontRole::Dialogue)
                                       : TTF_RenderUTF8_Blended(g_Font, convertedText, sdlShadowColor));

        if (singleLineTitle)
            shadowText = CondenseToWidth(shadowText, captionWidth);
        else if (plainLine)
            shadowText = CondenseToWidth(shadowText, plainWidth);
        if (shadowText != NULL)
        {
            shadowRect.x = xPos * 2 + 3;
            shadowRect.y = 2;
            shadowRect.w = shadowText->w;
            shadowRect.h = shadowText->h;

            SDL_SetSurfaceBlendMode(shadowText, SDL_BLENDMODE_NONE);
            SDL_BlitSurface(shadowText, NULL, g_TextBufferSurface, &shadowRect);
            inkRight = xPos * 2 + 3 + shadowText->w;
            inkBottom = shadowText->h + 2;

            SDL_FreeSurface(shadowText);
        }
    }

    if (regularText != NULL)
    {
        textRect.x = xPos * 2;
        textRect.y = 0;
        textRect.w = regularText->w;
        textRect.h = regularText->h;

        SurfaceOverwriteBlend(regularText, g_TextBufferSurface, xPos * 2);
        inkRight = std::max<i32>(inkRight, xPos * 2 + regularText->w);
        inkBottom = std::max(inkBottom, regularText->h);

        SDL_FreeSurface(regularText);
    }
    g_TextBufferWritten = {0, 0, inkRight, inkBottom};

    // Once we get an API abstraction layer for surface operations, this needs to change
    //   We really shouldn't be clobbering the texture format
    if (!outTexture->textureData || outTexture->format != TEX_FMT_A8R8G8B8)
    {
        delete[] outTexture->textureData;
        outTexture->textureData = new (std::nothrow) u8[outTexture->width * outTexture->height * 4];
        if (!outTexture->textureData)
            return;
        memset(outTexture->textureData, 0, outTexture->width * outTexture->height * 4);
    }

    outTexture->format = TEX_FMT_A8R8G8B8;
    SDL_Surface *textureSurface = SDL_CreateRGBSurfaceWithFormatFrom(
        outTexture->textureData, outTexture->width, outTexture->height, SDL_BITSPERPIXEL(SDL_PIXELFORMAT_RGBA32),
        outTexture->width * SDL_BYTESPERPIXEL(SDL_PIXELFORMAT_RGBA32), SDL_PIXELFORMAT_RGBA32);

    if (!textureSurface)
        return;
    // Shading only changes inked pixels, so it can skip the transparent columns.
    const int inkLeft = std::max<i32>(0, xPos * 2);
    const int inkWidth = std::min<i32>(inkRight, spriteWidth * 2) - inkLeft;
    if (twoRows)
    {
        for (int row = 0; row < captionHeight; row += english ? 48 : StageCaptionSurface::RowStep)
            InvertAlpha(inkLeft, row, inkWidth, english ? 44 : StageCaptionSurface::RowHeight + 4);
    }
    else
        InvertAlpha(inkLeft, 0, inkWidth, captionHeight + 6);

    finalCopyDst.x = 0;
    finalCopyDst.y = yPos;
    finalCopyDst.w = spriteWidth;
    finalCopyDst.h = copyHeight;

    if (LinearStretch(g_TextBufferSurface, &finalCopySrc, textureSurface, &finalCopyDst) < 0)
    {
        SDL_Log("SDL_BlitScaled failed! Error: %s", SDL_GetError());
    }

    g_AnmManager->SetCurrentTexture(outTexture->handle);

#ifdef __3DS__
    static_cast<CtrRenderer *>(g_GfxBackend)
        ->UpdateTextRows(finalCopyDst.y, finalCopyDst.w, finalCopyDst.h,
                         outTexture->textureData + finalCopyDst.y * outTexture->width * 4);
#else
    g_GfxBackend->SetTextureImage(outTexture->width, outTexture->height, PIXEL_RGBA, PIXEL_UNSIGNED_BYTE,
                                  outTexture->textureData);
#endif

    SDL_FreeSurface(textureSurface);

    return;
}

// Extended to free all globals for text helper
void TextHelper::ReleaseTextBuffer()
{
    for (auto [size, font] : fonts)
        TTF_CloseFont(font);
    fonts.clear();
    for (auto &data : fontData)
        data.clear();
    g_Font = nullptr;

    if (g_TextBufferSurface != NULL)
    {
        SDL_FreeSurface(g_TextBufferSurface);
        g_TextBufferSurface = NULL;
    }

    return;
}
void TextHelper::Precache(const char *text, i32 fontHeight, FontRole role)
{
    char *converted = nullptr;
    if (!isUTF8Encoded(text))
    {
        converted = sjis2utf8(text);
        text = converted;
    }
#ifdef __3DS__
    const auto translated = text ? CtrContent::Translate(text) : std::string{};
    if (text)
        text = translated.c_str();
#endif
    if (auto *font = FontAtSize(fontHeight * 2, role))
    {
        auto *rendered = TTF_RenderUTF8_Blended(font, text, SDL_Color{255, 255, 255, 255});
        SDL_FreeSurface(rendered);
    }
    free(converted);
}

float TextHelper::Measure(const char *text, int fontHeight)
{
    char *converted = nullptr;
    if (!isUTF8Encoded(text))
    {
        converted = sjis2utf8(text);
        if (!converted)
            return 0;
        text = converted;
    }
#ifdef __3DS__
    const auto translated = CtrContent::Translate(text);
    text = translated.c_str();
#endif
    int width = 0, height = 0;
    if (auto *font = FontAtSize(std::max(1, fontHeight) * 2))
        TTF_SizeUTF8(font, text, &width, &height);
    free(converted);
    return width * .5f + 2;
}
int TextHelper::PrefixWidths(const char *text, int fontHeight, float *widths, int capacity)
{
    char *converted = nullptr;
    if (!isUTF8Encoded(text))
    {
        converted = sjis2utf8(text);
        if (!converted)
            return 0;
        text = converted;
    }
#ifdef __3DS__
    const auto translated = CtrContent::Translate(text);
    text = translated.c_str();
#endif
    auto *font = FontAtSize(std::max(1, fontHeight) * 2);
    int count = 0, total = 0;
    Uint32 previous = 0;
    if (font)
        for (const auto *c = reinterpret_cast<const unsigned char *>(text); *c && count + 1 < capacity;)
        {
            Uint32 point = *c++;
            int extra = 0;
            if (point >= 0xf0)
            {
                point &= 7;
                extra = 3;
            }
            else if (point >= 0xe0)
            {
                point &= 15;
                extra = 2;
            }
            else if (point >= 0xc0)
            {
                point &= 31;
                extra = 1;
            }
            bool valid = true;
            while (extra--)
            {
                if ((*c & 0xc0) != 0x80)
                {
                    valid = false;
                    break;
                }
                point = (point << 6) | (*c++ & 63);
            }
            if (!valid)
                break;
            int advance = 0;
            if (TTF_GlyphMetrics32(font, point, nullptr, nullptr, nullptr, nullptr, &advance) != 0)
                break;
            if (previous && TTF_GetFontKerning(font))
                total += TTF_GetFontKerningSizeGlyphs32(font, previous, point);
            total += advance;
            previous = point;
            widths[++count] = total * .5f + 2;
        }
    free(converted);
    return count;
}

#ifdef __3DS__
void TextHelper::DialogueLine(AnmVm *vm, const char *text, ZunColor color, ZunColor shadow)
{
    auto &texture = g_AnmManager->textures[vm->sprite->sourceFileIndex];
    const int size = vm->fontWidth ? vm->fontWidth : 15;
    int height = 0;
    RenderTextToTexture(vm->sprite->startPixelInclusive.x, vm->sprite->startPixelInclusive.y, vm->sprite->textureWidth,
                        vm->sprite->textureHeight, size, size, color, shadow, text, &texture, false, &height, 230,
                        false, true, false, false, FontRole::Dialogue);
    vm->ctrTextStart = 0;
    vm->ctrTextWidth = Measure(text, size);
    vm->ctrTextHeight = height;
    vm->flags.isVisible = true;
}
void TextHelper::StageCaption(AnmVm *vm, const char *text, ZunColor color, ZunColor shadow)
{
    Wrapped(vm, text, color, shadow, 230, true, true);
}
void TextHelper::Wrapped(AnmVm *vm, const char *text, ZunColor color, ZunColor shadow, int width,
                         bool japaneseSingleLine, bool centered, bool rightAligned, bool outlined, FontRole role)
{
    auto &texture = g_AnmManager->textures[vm->sprite->sourceFileIndex];
    const int row = vm->sprite->startPixelInclusive.y;
    int height = 0;
    RenderTextToTexture(0, row, vm->sprite->textureWidth, vm->sprite->textureHeight, vm->fontWidth ? vm->fontWidth : 15,
                        vm->fontHeight ? vm->fontHeight : 15, color, shadow, text, &texture, true, &height, width,
                        !japaneseSingleLine, centered, rightAligned, outlined, role);
    int left = texture.width, right = 0;
    if (texture.textureData)
        for (int y = row; y < std::min<int>(row + height, texture.height); y++)
            for (unsigned x = 0; x < texture.width; x++)
                if (texture.textureData[(y * texture.width + x) * 4 + 3])
                {
                    left = std::min(left, int(x));
                    right = std::max(right, int(x) + 1);
                }
    vm->ctrTextStart = right > left ? left : 0;
    vm->ctrTextWidth = std::max(0, right - left);
    vm->ctrTextHeight = height;
    vm->flags.isVisible = true;
}
#endif
