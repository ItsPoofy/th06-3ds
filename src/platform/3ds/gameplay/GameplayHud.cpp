#include "platform/3ds/gameplay/GameplayHud.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "gameplay/GameManager.hpp"
#include "platform/3ds/menu/SelectionArt.hpp"
#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/gameplay/GameplayLogo.hpp"
#include "platform/3ds/menu/TextSizes.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "animation/AnmManager.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include <cstring>
#include <algorithm>
#include <cstdio>
#include <cmath>
namespace
{
char fpsText[24]{};
void Row(int sourceY, float x, float y, int size = 11)
{
    const char *label = "";
    unsigned value = 0;
    bool score = false;
    switch (sourceY)
    {
    case 54:
        label = "high";
        value = g_GameManager.highScore;
        score = true;
        break;
    case 78:
        label = "score";
        value = g_GameManager.guiScore;
        score = true;
        break;
    case 118:
        label = "player";
        value = std::clamp(int(g_GameManager.livesRemaining), 0, 8);
        break;
    case 142:
        label = "bomb";
        value = std::clamp(int(g_GameManager.bombsRemaining), 0, 8);
        break;
    case 182:
        label = "power";
        value = std::min(128u, unsigned(g_GameManager.currentPower));
        break;
    case 202:
        label = "graze";
        value = g_GameManager.grazeInStage;
        break;
    case 222:
        label = "points";
        value = g_GameManager.pointItemsCollectedInStage;
        break;
    default:
        return;
    }
    char key[32];
    std::snprintf(key, sizeof(key), "%s-%d", label, size);
    CtrSelectionArt::DrawStatus(key, x, y);
    const float valueX = x + 58;
    if (sourceY == 118 || sourceY == 142)
    {
        const char *star = sourceY == 118 ? "hud-life-star" : "hud-bomb-star";
        for (unsigned i = 0; i < value; i++)
            CtrSelectionArt::DrawStatus(star, valueX + i * 11, y + 2);
        return;
    }
    if (sourceY == 182)
    {
        if (value)
            C2D_DrawRectSolid(valueX, y + 2, 0, value / 2, 11, C2D_Color32(210, 210, 235, 180));
        if (value == 128)
        {
            std::snprintf(key, sizeof(key), "max-%d", size);
            CtrSelectionArt::DrawStatus(key, valueX, y);
            return;
        }
    }
    char text[16];
    std::snprintf(text, sizeof(text), score ? "%09u" : "%u", value);
    CtrSelectionArt::DrawStatusText(text, size, valueX, y);
}
void Number(unsigned value, float x, float y, bool score = false, float scale = 1)
{
    char text[16];
    snprintf(text, sizeof(text), score ? "%09u" : "%u", value);
    for (const char *digit = text; *digit; digit++, x += 14 * scale)
    {
        CtrSelectionArt::DrawDigit(*digit - '0', x, y, scale);
    }
}
void Stat(const char *label, unsigned value, float x, float y, bool score = false)
{
    CtrSelectionArt::Draw(label, x, y);
    Number(value, x, y + 20, score);
}
void CompactRank(float x, float y)
{
    CtrSelectionArt::DrawStatus("rank-8", x, y);
    char text[16];
    std::snprintf(text, sizeof(text), "%u", g_GameManager.rank);
    CtrSelectionArt::DrawStatusText(text, 8, x + 30, y);
}
void Stars(const char *label, const char *star, int count, float x, float y)
{
    CtrSelectionArt::Draw(label, x, y);
    for (int i = 0; i < std::clamp(count, 0, 8); i++)
        CtrSelectionArt::Draw(star, x + i * 16, y + 20);
}
void Indicators(C3D_RenderTarget *bottom)
{
    C2D_SceneBegin(bottom);
    const int d = g_GameManager.difficulty;
    const float y = CtrLayout::Single()                                           ? 194.f
                    : CtrDisplay::GetAlignment() == CtrDisplay::Alignment::Top    ? 140.f
                    : CtrDisplay::GetAlignment() == CtrDisplay::Alignment::Middle ? 220.f
                                                                                  : 4.f;
    char name[24];
    std::snprintf(name, sizeof(name), "difficulty%d", std::clamp(d, 0, 4));
    CtrSelectionArt::DrawStatus(name, 7, y);
    CtrSelectionArt::DrawStage(g_GameManager.currentStage, d, 100, y);
}
}
void CtrHud::DrawMenuFps(C3D_RenderTarget *top)
{
    C2D_SceneBegin(top);
    if (CtrSettings::Enabled(CtrSettings::Toggle::Fps))
        CtrSelectionArt::DrawStatusText(fpsText, 10, 396, 226, true);
}
void CtrHud::SetFps(const char *text)
{
    std::snprintf(fpsText, sizeof(fpsText), "%s", text);
}
bool CtrHud::Initialize()
{
    return CtrGameplayLogo::Initialize();
}
void CtrHud::Shutdown()
{
    CtrGameplayLogo::Shutdown();
}
void CtrHud::Draw(C3D_Tex &scene, C3D_RenderTarget *top, C3D_RenderTarget *bottom)
{
    if (CtrSettings::Enabled(CtrSettings::Toggle::Fps))
    {
        const bool split = CtrLayout::Split();
        const float right = CtrLayout::Left(!split) + 384.f * CtrLayout::Scale();
        const float edge = CtrLayout::Offset() + 448.f * CtrLayout::Scale() - (split ? 240.f : 0.f);
        C2D_SceneBegin(split ? bottom : top);
        CtrSelectionArt::DrawStatusText(fpsText, 10, std::round(right) - 4, std::round(edge) - 14, true);
    }
    if (CtrLayout::Original())
        return;
    const bool showRank = CtrSettings::Enabled(CtrSettings::Toggle::Rank);
    if (CtrLayout::Single())
    {
        C2D_SceneBegin(bottom);
        // Keep the decorative EoSD mark large, centered and translucent, then
        // spread the live original HUD rows across the available touch screen.
        CtrGameplayLogo::Draw();
        Stat("hud-score", g_GameManager.guiScore, 8, 8, true);
        Stat("hud-high", g_GameManager.highScore, 174, 8, true);
        Stars("hud-player", "hud-life-star", g_GameManager.livesRemaining, 8, 64);
        Stars("hud-bomb", "hud-bomb-star", g_GameManager.bombsRemaining, 174, 64);
        CtrSelectionArt::Draw("hud-power", 8, 120);
        const unsigned power = std::min(128u, unsigned(g_GameManager.currentPower));
        if (power)
            C2D_DrawRectSolid(8, 140, 0, power, 16, C2D_Color32(210, 210, 235, 180));
        if (power == 128)
            CtrSelectionArt::Draw("hud-max", 8, 140);
        else
            Number(power, 8, 140);
        Stat("hud-graze", g_GameManager.grazeInStage, 174, 120);
        Stat("hud-points", g_GameManager.pointItemsCollectedInStage, 8, 176);
        if (showRank)
            Stat("hud-rank", g_GameManager.rank, 174, 176);
        return;
    }
    if (CtrDisplay::GetAlignment() == CtrDisplay::Alignment::Middle)
    {
        C2D_SceneBegin(top);
        Row(54, 48, 8, 12);
        Row(78, 218, 8, 12);
        C2D_SceneBegin(bottom);
        Row(118, 10, 188);
        Row(142, 10, 204);
        Row(182, 172, 188);
        Row(202, 172, showRank ? 202 : 204);
        Row(222, 172, showRank ? 216 : 220);
        if (showRank)
            CompactRank(172, 232);
    }
    else
    {
        const bool atTop = CtrDisplay::GetAlignment() == CtrDisplay::Alignment::Top;
        C2D_SceneBegin(atTop ? bottom : top);
        const float base = atTop ? 140.f : 10.f;
        const float left = atTop ? 10.f : 50.f, right = atTop ? 172.f : 212.f;
        Row(118, left, base + 20);
        Row(142, left, base + 50);
        Row(54, right, base);
        Row(78, right, base + 18);
        Row(182, right, base + 36);
        Row(202, right, base + 54);
        Row(222, right, base + 72);
        if (showRank)
            CompactRank(right, atTop ? 232 : 98);
    }
    Indicators(bottom);
}
