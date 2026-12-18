#include "platform/3ds/menu/MenuTypeface.hpp"
#include "platform/3ds/rendering/PackedTexture.hpp"
#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "../../../../assets/ui-font/menu_typeface.hpp"
#include <algorithm>
#include <iterator>
#include <cmath>
#include <array>
#include <string>
#include <cstdio>

namespace
{
using namespace CtrMenuTypefaceAssets;
std::array<CtrAssets::PackedTexture, 3> latin, japanese;
std::array<bool, 3> latinTried{}, japaneseTried{};
int SizeIndex(float height)
{
    int index = 0;
    for (int i = 1; i < 3; i++)
        if (std::abs(sizes[i] - height) < std::abs(sizes[index] - height))
            index = i;
    return index;
}
void Load(int index, bool nonLatin)
{
    auto &atlas = nonLatin ? japanese[index] : latin[index];
    auto &tried = nonLatin ? japaneseTried[index] : latinTried[index];
    if (tried)
        return;
    tried = true;
    char path[128];
    const char *language = nonLatin ? "-ja" : "";
    if (sizes[index] == 18)
        std::snprintf(path, sizeof(path), TH06_ASSET_ROOT "ui/menu-typeface%s.bin", language);
    else
        std::snprintf(path, sizeof(path), TH06_ASSET_ROOT "ui/menu-typeface%s-%d.bin", language, sizes[index]);
    atlas.Load(path);
}
// Reads one UTF-8 code point and advances text past it.
unsigned Next(const unsigned char *&text)
{
    const unsigned lead = *text++;
    if (lead < 0x80)
        return lead;
    const int extra = lead >= 0xf0 ? 3 : lead >= 0xe0 ? 2 : 1;
    unsigned code = lead & (0x3f >> extra);
    for (int i = 0; i < extra && (*text & 0xc0) == 0x80; i++)
        code = code << 6 | (*text++ & 0x3f);
    return code;
}
// The glyph for a code point and its atlas; ASCII from the Latin sheet, the
// rest from the Japanese one. Characters the sheets lack are skipped.
const Glyph *Find(unsigned code, int index, CtrAssets::PackedTexture *&atlas)
{
    if (code >= 32 && code <= 126)
    {
        atlas = &latin[index];
        return &enGlyphs[index][code - 32];
    }
    Load(index, true);
    const auto *end = std::end(jaCodes);
    const auto *found = std::lower_bound(std::begin(jaCodes), end, code);
    if (found == end || *found != code)
        return nullptr;
    atlas = &japanese[index];
    return &jaGlyphs[index][found - std::begin(jaCodes)];
}
}
bool CtrMenuTypeface::Initialize()
{
    for (int index = 0; index < 3; index++)
        Load(index, false);
    if (!CtrSettings::English())
        Load(2, true);
    return latin[2].ready;
}
void CtrMenuTypeface::Shutdown()
{
    for (auto &atlas : latin)
        atlas.Clear();
    for (auto &atlas : japanese)
        atlas.Clear();
    latinTried = {};
    japaneseTried = {};
}
float CtrMenuTypeface::Width(const char *text, float height)
{
    const int index = SizeIndex(height);
    float width = 0;
    CtrAssets::PackedTexture *atlas = nullptr;
    for (const auto *c = reinterpret_cast<const unsigned char *>(text); *c;)
        if (const auto *glyph = Find(Next(c), index, atlas))
            width += glyph->advance / 64;
    return width;
}
void CtrMenuTypeface::Draw(const char *text, float x, float y, float height, unsigned color, float maxWidth,
                           bool centered, bool compress)
{
    if (!(color >> 24) || maxWidth <= 0)
        return;
    int index = SizeIndex(height);
    std::string fitted(text);
    if (!compress && Width(fitted.c_str(), sizes[index]) > maxWidth)
    {
        while (!fitted.empty() && Width((fitted + "...").c_str(), sizes[index]) > maxWidth)
        {
            auto start = fitted.size() - 1;
            while (start > 0 && (static_cast<unsigned char>(fitted[start]) & 0xc0) == 0x80)
                start--;
            fitted.resize(start);
        }
        fitted += "...";
        if (Width(fitted.c_str(), sizes[index]) > maxWidth)
            return;
    }
    Load(index, false);
    const float horizontal =
        compress ? std::min(1.f, maxWidth / std::max(1.f, Width(fitted.c_str(), sizes[index]))) : 1.f;
    if (centered)
        x -= Width(fitted.c_str(), sizes[index]) * horizontal / 2;
    y += std::round((height - sizes[index]) / 2);
    for (int layer = 0; layer < 2; layer++)
    {
        float pen = std::round(x);
        for (const auto *c = reinterpret_cast<const unsigned char *>(fitted.c_str()); *c;)
        {
            CtrAssets::PackedTexture *atlas = nullptr;
            const auto *glyph = Find(Next(c), index, atlas);
            if (!glyph)
                continue;
            if (glyph->w && atlas->ready)
            {
                const int gx = layer ? glyph->faceX : glyph->x, gy = layer ? glyph->faceY : glyph->y;
                const float w = atlas->gpu.width, h = atlas->gpu.height;
                Tex3DS_SubTexture sub{u16(glyph->w), u16(glyph->h),       gx / w,
                                      1 - gy / h,    (gx + glyph->w) / w, 1 - (gy + glyph->h) / h};
                CtrNative::DrawImage({&atlas->gpu, &sub}, std::round(pen + glyph->left * horizontal),
                                     std::round(y + glyph->top), color, horizontal, 1);
            }
            pen += glyph->advance * horizontal / 64;
        }
    }
}
void CtrMenuTypeface::DrawMode(int mode, float centerX, float centerY, unsigned opacity, int fontSize)
{
    const bool english = CtrSettings::English();
    Load(2, !english);
    auto &atlas = english ? latin[2] : japanese[2];
    if (!atlas.ready || !opacity)
        return;
    const float top = (english ? enModeTop18 : jaModeTop18) + (modeHeight + 2) * (mode + (fontSize == 23 ? 2 : 0));
    const float w = atlas.gpu.width, h = atlas.gpu.height;
    Tex3DS_SubTexture sub{u16(modeWidth), u16(modeHeight), 0, 1 - top / h, modeWidth / w, 1 - (top + modeHeight) / h};
    CtrNative::DrawImage({&atlas.gpu, &sub}, std::round(centerX - modeWidth * .5f),
                         std::round(centerY - modeHeight * .5f), TouhouCtr::Rgba(255, 255, 255, opacity));
}
