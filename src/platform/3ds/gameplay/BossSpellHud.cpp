#include "platform/3ds/gameplay/BossSpellHud.hpp"
#include "platform/3ds/gameplay/BossSpellTimeline.hpp"
#include "platform/3ds/gameplay/BossSpellLayout.hpp"
#include "platform/3ds/gameplay/BossHealthBar.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/gameplay/GameDecorations.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/menu/TextSizes.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "animation/AnmManager.hpp"
#include "graphics/AsciiManager.hpp"
#include "gameplay/EnemyManager.hpp"
#include "gameplay/GameManager.hpp"
#include "gameplay/Gui.hpp"
#include <algorithm>
#include <charconv>
#include <cstdio>
#include <iterator>
#include <cmath>

namespace
{
GfxTextureHandle texture{};
CtrBossSpell::Timeline timeline;
float infoTop = CtrBossSpellLayout::InfoTop(0);
int bonus = 0, successes = 0, attempts = 0;
int recordIndex = -1;
bool capturing = false;
bool infoPending = false;
unsigned infoBossAlpha = 0;

void SetGlyphColor(ZunColor color)
{
    AnmVm state{};
    state.flags.zWriteDisable = 1;
    state.color = color;
    g_AnmManager->SetRenderStateForVm(&state);
    g_AnmManager->SetColorOp(COMPONENT_RGB, COLOR_OP_MODULATE);
    g_AnmManager->SetColorOp(COMPONENT_ALPHA, COLOR_OP_MODULATE);
}
void GlyphVertices(int sx, int sy, int w, int h, float x, float y, float scale)
{
    x = std::round(x);
    y = std::round(y);
    VertexTex1Xyzrhw vertices[4]{};
    for (int i = 0; i < 4; i++)
    {
        vertices[i].position = ZunVec4(x + (i & 1 ? w * scale : 0), y + (i >= 2 ? h * scale : 0), .495f, 1);
        vertices[i].textureUV = ZunVec2((sx + (i & 1 ? w : 0)) / 512.f, (sy + (i >= 2 ? h : 0)) / 512.f);
    }
    g_AnmManager->AddSpriteToDrawBuffer(vertices);
}
void Glyph(int sx, int sy, int w, int h, float x, float y, float scale, ZunColor color)
{
    SetGlyphColor(color);
    GlyphVertices(sx, sy, w, h, x, y, scale);
}
// Ink bounds of the native 12px counter glyphs.
struct Ink
{
    int left, right;
};
constexpr Ink SmallInk[12] = {{0, 10}, {3, 7}, {0, 10}, {1, 9},  {0, 10}, {1, 9},
                              {1, 10}, {1, 9}, {1, 9},  {1, 10}, {1, 4},  {0, 5}};
constexpr int OutlineOverlap = 1;
int GlyphIndex(char c)
{
    return c == '/' ? 11 : c == '.' ? 10 : c >= '0' && c <= '9' ? c - '0' : -1;
}
float Advance(int index)
{
    return (SmallInk[index].right - SmallInk[index].left - OutlineOverlap) * CtrBossSpellLayout::DigitScale;
}
float NumberWidth(const char *text)
{
    float width = OutlineOverlap * CtrBossSpellLayout::DigitScale;
    for (const char *c = text; *c; c++)
        if (const int index = GlyphIndex(*c); index >= 0)
            width += Advance(index);
    return width;
}
void NumberGlyphs(const char *text, float x, float y, int sourceY = 56)
{
    for (const char *c = text; *c; c++)
    {
        const int index = GlyphIndex(*c);
        if (index < 0)
            continue;
        const bool outline = sourceY == 336;
        const int padding = outline ? 1 : 0;
        GlyphVertices(index * (outline ? 26 : 22), sourceY, outline ? 13 : 11, outline ? 19 : 17,
                      x - (SmallInk[index].left + padding) * CtrBossSpellLayout::DigitScale,
                      y - padding * CtrBossSpellLayout::DigitScale, CtrBossSpellLayout::DigitScale);
        x += Advance(index);
    }
}
void Number(const char *text, float x, float y, ZunColor color, unsigned outlineAlpha)
{
    SetGlyphColor(outlineAlpha << 24);
    NumberGlyphs(text, x, y, 336);
    SetGlyphColor(color);
    NumberGlyphs(text, x, y);
}
void Label(int sx, int sy, int w, int h, float x, float y, ZunColor color)
{
    Glyph(sx, sy, w, h, x, y + CtrBossSpellLayout::LabelDrop, 1, color);
}
void ReadHistory()
{
    if (recordIndex >= 0 && recordIndex < int(std::size(g_GameManager.catk)))
    {
        const auto &record = g_GameManager.catk[recordIndex];
        successes = record.numSuccess;
        attempts = record.numAttempts;
    }
}
void Snapshot()
{
    const auto &spell = g_EnemyManager.spellcardInfo;
    capturing = spell.isCapturing;
    bonus = std::max<i32>(0, spell.captureScore + spell.captureScore * g_Gui.SpellcardSecondsRemaining() / 10);
    recordIndex = spell.idx;
    ReadHistory();
}
}

bool CtrBossSpellHud::Initialize(CtrRenderer &renderer)
{
    u32 width = 0, height = 0;
    texture = renderer.LoadPreparedTexture("boss-spell-hud", width, height);
    return true;
}
void CtrBossSpellHud::Shutdown(CtrRenderer &renderer)
{
    if (texture)
        renderer.DeleteTexture(texture);
    texture = {};
    Reset();
}
void CtrBossSpellHud::Reset()
{
    timeline = {};
    infoTop = CtrBossSpellLayout::InfoTop(0);
    bonus = successes = attempts = 0;
    recordIndex = -1;
    capturing = false;
}
void CtrBossSpellHud::Begin()
{
    const float titleScale = CtrLayout::Single() ? CtrTextSizes::SpellTop : CtrTextSizes::SpellSplit;
    const float height = g_Gui.impl->enemySpellcardName.ctrTextHeight * titleScale;
    const bool pc = CtrLayout::Original();
    infoTop = pc ? CtrBossSpellLayout::Pc::InfoTop : CtrBossSpellLayout::InfoTop(height);
    timeline.Begin(pc ? CtrBossSpellLayout::Pc::SpellTimerCenter - CtrBossSpellLayout::Pc::TimerCenter
                      : CtrBossSpellLayout::TimerDestination(height));
}
void CtrBossSpellHud::End()
{
    if (timeline.active)
        Snapshot();
    timeline.End();
}
void CtrBossSpellHud::Tick()
{
    if (g_GameManager.isInGameMenu || g_GameManager.isTimeStopped)
        return;
    if (timeline.active && g_EnemyManager.spellcardInfo.isActive)
        Snapshot();
    // ECL awards captures after requesting the exit. Keep outgoing history current.
    else if (timeline.exitAge < 30)
        ReadHistory();
    timeline.Tick(g_Supervisor.FramerateMultiplier());
}
bool CtrBossSpellHud::DrawTimer(int fallbackSeconds, ZunColor color)
{
    infoPending = false;
    if (!texture || CtrSettings::BossBar() != CtrSettings::BossBarStyle::Modern || !CtrBossHealthBar::Available())
        return false;
    if (g_Gui.HasCurrentMsgIdx() || g_Gui.impl->finishedStage)
        return true;
    auto &manager = *g_AnmManager;
    manager.SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);
    const int seconds = std::clamp(fallbackSeconds, 0, 99);
    auto digit = g_AsciiManager.vm0;
    digit.flags.anchor = AnmVmAnchor_TopLeft;
    digit.flags.zWriteDisable = 1;
    digit.flags.isVisible = digit.flags.flag1 = 1;
    digit.scaleX = digit.scaleY = 1;
    digit.color = color;
    digit.posOffset = ZunVec3(0, 0, 0);
    for (int i = 0; i < 2; i++)
    {
        manager.SetActiveSprite(&digit, ANM_OFFSET_ASCII + '0' - 0x15 + (i ? seconds % 10 : seconds / 10));
        const bool pc = CtrLayout::Original();
        const float left = pc ? CtrBossSpellLayout::Pc::TimerLeft + CtrBossSpellLayout::Pc::TimerAdvance * i
                              : CtrBossSpellLayout::Center + (14 * i - 15) * digit.scaleX;
        const float center = pc ? CtrBossSpellLayout::Pc::TimerCenter : CtrBossSpellLayout::TimerCenter;
        digit.pos = ZunVec3(left, center + timeline.TimerOffset() - 8 * digit.scaleY, .495f);
        manager.DrawNoRotation(&digit);
    }
    manager.SetCurrentSprite(nullptr);
    manager.SetCurrentTexture(texture);
    manager.SetVertexAttributes(VERTEX_ATTR_TEX_COORD);
    const unsigned bossAlpha = color >> 24;
    infoBossAlpha = bossAlpha;
    infoPending = true;
    const int name = std::clamp(CtrDecorations::CurrentBossName(), 0, 10);
    Glyph(name % 2 * 256, 128 + name / 2 * 32, 128, 16, 36, 16, 1, (bossAlpha << 24) | 0xd0ffd0);
    auto star = g_AsciiManager.vm0;
    g_AnmManager->SetActiveSprite(&star, ANM_OFFSET_FRONT + 17);
    star.flags.anchor = AnmVmAnchor_TopLeft;
    star.flags.zWriteDisable = 1;
    star.flags.isVisible = star.flags.flag1 = 1;
    star.scaleX = star.scaleY = .6f;
    star.color = (bossAlpha << 24) | 0xffffff;
    for (int i = 0; i < std::clamp<i32>(g_Gui.eclSetLives, 0, 8); i++)
    {
        star.pos = ZunVec3(36 + 12 * i, 32, .495f);
        star.posOffset = ZunVec3(0, 0, 0);
        g_AnmManager->DrawNoRotation(&star);
    }
    manager.FlushVertexBuffer();
    manager.SetCurrentSprite(nullptr);
    manager.SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
    return true;
}
void CtrBossSpellHud::DrawInfo()
{
    if (!infoPending)
        return;
    infoPending = false;
    const unsigned alpha = unsigned(timeline.InfoOpacity() * infoBossAlpha);
    if (!alpha || !texture)
        return;
    auto &manager = *g_AnmManager;
    manager.SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);
    manager.SetCurrentSprite(nullptr);
    manager.SetCurrentTexture(texture);
    manager.SetVertexAttributes(VERTEX_ATTR_TEX_COORD);
    const float x = timeline.ExitSlide();
    const float top = infoTop + timeline.InfoSlide();
    const ZunColor white = (alpha << 24) | 0xffffff;
    const unsigned outlineAlpha = timeline.active ? infoBossAlpha : alpha;
    const int passed = std::clamp(successes, 0, 99), tried = std::clamp(attempts, 0, 99);
    const char history[] = {char('0' + passed / 10), char('0' + passed % 10), '/', char('0' + tried / 10),
                            char('0' + tried % 10), 0};
    char score[16];
    *std::to_chars(score, score + sizeof(score) - 1, bonus).ptr = 0;
    using namespace CtrBossSpellLayout;
    Label(0, 96, 48, 16, BonusLeft + x, top, white);
    if (capturing)
        Number(score, BonusRight - NumberWidth(score) + x, top, white, outlineAlpha);
    else
        Label(256, 96, 48, 16, BonusRight - 48 * LabelScale + x, top, white);
    Label(112, 96, 64, 16, HistoryLeft + x, top, white);
    Number(history, HistoryRight - NumberWidth(history) + x, top, white, outlineAlpha);
    manager.FlushVertexBuffer();
    manager.SetCurrentSprite(nullptr);
    manager.SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
}
