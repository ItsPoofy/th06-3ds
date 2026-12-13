#include "platform/3ds/menu/SelectionArt.hpp"
#include "platform/3ds/rendering/PackedTexture.hpp"
#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/system/ContentAssets.hpp"
#include "../../../../assets/selection_labels.hpp"
#include "../../../../assets/selection_en_labels.hpp"
#include "../../../../assets/gameplay_status.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <cmath>
#include <string_view>
#include <unordered_map>
namespace
{
CtrAssets::PackedTexture atlas;
CtrAssets::PackedTexture status;
bool atlasEnglish = false;
std::array<Tex3DS_SubTexture, 10> digits;
const CtrSelectionAssets::Label *Find(const char *name)
{
    static const auto labels = [] {
        std::unordered_map<std::string_view, const CtrSelectionAssets::Label *> result;
        result.reserve(std::size(CtrSelectionAssets::labels));
        for (const auto &label : CtrSelectionAssets::labels)
            result.emplace(label.name, &label);
        return result;
    }();
    static const auto english = [] {
        std::unordered_map<std::string_view, const CtrSelectionAssets::Label *> result;
        for (const auto &label : CtrSelectionEnglishAssets::labels)
            result.emplace(label.name, &label);
        return result;
    }();
    const auto &lookup = atlasEnglish ? english : labels;
    const auto found = lookup.find(name);
    return found == lookup.end() ? nullptr : found->second;
}
}
bool CtrSelectionArt::Initialize()
{
    atlasEnglish = CtrSettings::English();
    if (!atlas.Load(CtrContent::Path("ui", "selection-atlas.bin").c_str()))
        return false;
    if (!status.ready && !status.Load(CtrContent::Path("ui", "gameplay-status.bin").c_str()))
        return false;
    for (unsigned digit = 0; digit < digits.size(); digit++)
    {
        char name[16];
        std::snprintf(name, sizeof(name), "hud-digit%u", digit);
        const auto &label = *Find(name);
        digits[digit] = {u16(label.w),
                         u16(label.h),
                         float(label.x) / atlas.gpu.width,
                         1 - float(label.y) / atlas.gpu.height,
                         float(label.x + label.w) / atlas.gpu.width,
                         1 - float(label.y + label.h) / atlas.gpu.height};
    }
    return true;
}
void CtrSelectionArt::DrawDigit(unsigned digit, float x, float y, float scale)
{
    if (atlas.ready)
        CtrNative::DrawImage({&atlas.gpu, &digits[digit]}, std::round(x), std::round(y), 0xffffffff, scale, scale);
}
void CtrSelectionArt::DrawStage(int stage, int difficulty, float x, float y, bool centered)
{
    if (!status.ready)
        return;
    const int left = (std::clamp(stage, 1, 7) - 1) * 64, top = std::clamp(difficulty, 0, 4) * 24;
    Tex3DS_SubTexture sub{64,
                          24,
                          left / 512.f,
                          1 - float(top) / status.gpu.height,
                          (left + 64) / 512.f,
                          1 - float(top + 24) / status.gpu.height};
    CtrNative::DrawImage({&status.gpu, &sub}, std::round(centered ? x - 32 : x), std::round(y));
}
namespace
{
const CtrGameplayStatusAssets::Label *FindStatus(const char *name)
{
    static const auto labels = [] {
        std::unordered_map<std::string_view, const CtrGameplayStatusAssets::Label *> result;
        for (const auto &label : CtrGameplayStatusAssets::labels)
            result.emplace(label.name, &label);
        return result;
    }();
    const auto found = labels.find(name);
    return found == labels.end() ? nullptr : found->second;
}
}
void CtrSelectionArt::DrawStatus(const char *name, float x, float y, unsigned tint, bool centered,
                                 bool verticallyCentered)
{
    const auto *label = FindStatus(name);
    if (!status.ready || !label)
        return;
    Tex3DS_SubTexture sub{u16(label->w),
                          u16(label->h),
                          label->x / 512.f,
                          1 - float(label->y) / status.gpu.height,
                          (label->x + label->w) / 512.f,
                          1 - float(label->y + label->h) / status.gpu.height};
    CtrNative::DrawImage({&status.gpu, &sub}, std::round(centered ? x - label->inkCenterX : x),
                         std::round(verticallyCentered ? y - label->inkCenterY : y), tint);
}
void CtrSelectionArt::DrawStatusText(const char *text, int size, float x, float y, bool rightAligned, unsigned tint,
                                     int fixedAdvance)
{
    auto advance = [size, fixedAdvance](unsigned char character) {
        if (fixedAdvance)
            return fixedAdvance;
        char key[32];
        std::snprintf(key, sizeof(key), "char%u-%d", character, size);
        const auto *label = FindStatus(key);
        return label ? label->advance : size / 2;
    };
    if (rightAligned)
        for (const auto *c = reinterpret_cast<const unsigned char *>(text); *c; c++)
            x -= advance(*c);
    for (const auto *c = reinterpret_cast<const unsigned char *>(text); *c; c++)
    {
        char key[32];
        std::snprintf(key, sizeof(key), "char%u-%d", *c, size);
        DrawStatus(key, x, y, tint);
        x += advance(*c);
    }
}
void CtrSelectionArt::RefreshLanguage()
{
    if (atlasEnglish == CtrSettings::English())
        return;
    Initialize();
}
void CtrSelectionArt::Shutdown()
{
    atlas.Clear();
    status.Clear();
}
const char *CtrSelectionArt::DifficultyName(int d)
{
    static const char *names[] = {"Easy", "Normal", "Hard", "Lunatic", "Extra"};
    return names[std::clamp(d, 0, 4)];
}
unsigned CtrSelectionArt::DifficultyColor(int d, unsigned a)
{
    static const unsigned colors[] = {0x80ff80, 0x80c0ff, 0xf080ff, 0xff8080, 0xffdb60};
    const auto c = colors[std::clamp(d, 0, 4)];
    return C2D_Color32(c >> 16, (c >> 8) & 255, c & 255, a);
}
void CtrSelectionArt::Draw(const char *name, float x, float y, unsigned tint, bool centered, float scale)
{
    if (!atlas.ready)
        return;
    // Difficulty and Stage labels already contain the sampled white-to-color
    // face. Preserve their white highlight instead of multiplying it by RGB.
    std::string coloredName;
    static const unsigned colors[] = {0x80ff80, 0x80c0ff, 0xf080ff, 0xff8080, 0xffdb60};
    bool difficultyLabel = false;
    for (int i = 0; i < 5; i++)
        if (!strcmp(name, DifficultyName(i)))
            difficultyLabel = true;
    if (!strncmp(name, "Stage ", 6))
        for (int i = 0; i < 5; i++)
        {
            const unsigned rgb = C2D_Color32(colors[i] >> 16, (colors[i] >> 8) & 255, colors[i] & 255, 255) & 0xffffff;
            if ((tint & 0xffffff) == rgb)
            {
                coloredName = std::string(name) + ".difficulty" + std::to_string(i);
                name = coloredName.c_str();
                difficultyLabel = true;
                break;
            }
        }
    if (difficultyLabel)
        tint = (tint & 0xff000000) | 0xffffff;
    if (const auto *label = Find(name))
    {
        const auto &l = *label;
        Tex3DS_SubTexture sub{u16(l.w),
                              u16(l.h),
                              float(l.x) / atlas.gpu.width,
                              1 - float(l.y) / atlas.gpu.height,
                              float(l.x + l.w) / atlas.gpu.width,
                              1 - float(l.y + l.h) / atlas.gpu.height};
        const float left = centered ? x - l.w * scale / 2 : x;
        CtrNative::DrawImage({&atlas.gpu, &sub}, std::round(left), std::round(y), tint, scale, scale);
        return;
    }
}
void CtrSelectionArt::DrawStretched(const char *name, float x, float y, float width, float height, unsigned tint)
{
    if (!atlas.ready)
        return;
    if (const auto *label = Find(name))
    {
        const auto &l = *label;
        Tex3DS_SubTexture sub{u16(l.w),
                              u16(l.h),
                              float(l.x) / atlas.gpu.width,
                              1 - float(l.y) / atlas.gpu.height,
                              float(l.x + l.w) / atlas.gpu.width,
                              1 - float(l.y + l.h) / atlas.gpu.height};
        CtrNative::DrawImage({&atlas.gpu, &sub}, x, y, tint, width / l.w, height / l.h);
        return;
    }
}
