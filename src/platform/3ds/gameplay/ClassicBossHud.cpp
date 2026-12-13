#include "platform/3ds/gameplay/ClassicBossHud.hpp"
#include "platform/3ds/gameplay/ClassicBossLayout.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/gameplay/GameDecorations.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/menu/TextSizes.hpp"
#include "platform/3ds/gameplay/SpellTitleDecoration.hpp"
#include "animation/AnmManager.hpp"
#include "graphics/AsciiManager.hpp"
#include "gameplay/EnemyManager.hpp"
#include "gameplay/Gui.hpp"
#include "gameplay/GameManager.hpp"
#include "core/Supervisor.hpp"
#include <algorithm>
#include <cstdio>
#include <cmath>

namespace
{
GfxTextureHandle texture{};
float bossAge = 0, spellAge = 0, exitAge = 30;
bool spellActive = false, infoPending = false;
float infoTop = 0, infoOpacity = 0;
int bonus = 0, successes = 0, attempts = 0, recordIndex = -1;

bool Selected()
{
    return CtrSettings::BossBar() == CtrSettings::BossBarStyle::Classic;
}

void Gradient(float left, float top, float right, float bottom, ZunColor upper, ZunColor lower)
{
    if (right <= left)
        return;
    auto &manager = *g_AnmManager;
    manager.FlushVertexBuffer();
    VertexDiffuseXyzrhw vertices[4]{};
    for (int i = 0; i < 4; i++)
    {
        vertices[i].position = ZunVec4(i & 1 ? right : left, i >= 2 ? bottom : top, .495f, 1);
        vertices[i].diffuse = ColorData(i >= 2 ? lower : upper);
    }
    manager.SetVertexAttributes(VERTEX_ATTR_DIFFUSE);
    manager.SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(vertices[0]), &vertices[0].position);
    manager.SetAttributePointer(VERTEX_ARRAY_DIFFUSE, sizeof(vertices[0]), &vertices[0].diffuse);
    manager.SetDepthMask(false);
    manager.SetDepthFunc(DEPTH_FUNC_ALWAYS);
    manager.SetColorOp(COMPONENT_RGB, COLOR_OP_REPLACE);
    manager.SetColorOp(COMPONENT_ALPHA, COLOR_OP_REPLACE);
    g_GfxBackend->SetBlendMode(BLEND_INV_SRC_ALPHA);
    manager.BackendDrawCall();
    manager.SetCurrentSprite(nullptr);
    manager.SetCurrentTexture(0);
    manager.SetCurrentBlendMode(0xff);
    manager.SetColorOp(COMPONENT_RGB, COLOR_OP_MODULATE);
    manager.SetColorOp(COMPONENT_ALPHA, COLOR_OP_MODULATE);
    manager.SetDepthFunc(DEPTH_FUNC_LEQUAL);
}

void Glyph(int sx, int sy, int width, int height, float x, float y, float scale, ZunColor color)
{
    if (!texture)
        return;
    auto &manager = *g_AnmManager;
    manager.SetCurrentSprite(nullptr);
    manager.SetCurrentTexture(texture);
    manager.SetVertexAttributes(VERTEX_ATTR_TEX_COORD);
    AnmVm state{};
    state.color = color;
    state.flags.zWriteDisable = 1;
    manager.SetRenderStateForVm(&state);
    manager.SetDepthFunc(DEPTH_FUNC_ALWAYS);
    manager.SetColorOp(COMPONENT_RGB, COLOR_OP_MODULATE);
    manager.SetColorOp(COMPONENT_ALPHA, COLOR_OP_MODULATE);
    x = std::round(x);
    y = std::round(y);
    VertexTex1Xyzrhw vertices[4]{};
    for (int i = 0; i < 4; i++)
    {
        vertices[i].position = ZunVec4(x + (i & 1 ? width * scale : 0), y + (i >= 2 ? height * scale : 0), .495f, 1);
        vertices[i].textureUV = ZunVec2((sx + (i & 1 ? width : 0)) / 512.f, (sy + (i >= 2 ? height : 0)) / 512.f);
    }
    manager.AddSpriteToDrawBuffer(vertices);
}

void History()
{
    if (recordIndex < 0 || recordIndex >= int(std::size(g_GameManager.catk)))
        return;
    const auto &record = g_GameManager.catk[recordIndex];
    successes = record.numSuccess;
    attempts = record.numAttempts;
}
void Snapshot()
{
    const auto &spell = g_EnemyManager.spellcardInfo;
    recordIndex = spell.idx;
    History();
    bonus = spell.isCapturing
                ? std::max<i32>(0, spell.captureScore + spell.captureScore * g_Gui.SpellcardSecondsRemaining() / 10)
                : 0;
}
struct Ink
{
    int left, right;
};
constexpr Ink NumberInk[12] = {{0, 10}, {3, 7}, {0, 10}, {1, 9},  {0, 10}, {1, 9},
                               {1, 10}, {1, 9}, {1, 9},  {1, 10}, {1, 4},  {0, 5}};
int NumberIndex(char value)
{
    return value == '/' ? 11 : value - '0';
}
float CounterScale()
{
    return CtrLayout::Original() ? .75f : CtrClassicBossLayout::InfoScale;
}
float NumberAdvance(int index)
{
    if (CtrLayout::Original())
        return 7;
    return (NumberInk[index].right - NumberInk[index].left - 1) * CounterScale();
}
float NumberWidth(const char *value)
{
    float width = CounterScale();
    for (const char *c = value; *c; c++)
        width += NumberAdvance(NumberIndex(*c));
    return width;
}
void NumberGlyphs(const char *value, float right, float top, ZunColor color, int sourceY)
{
    float left = right - NumberWidth(value);
    for (const char *c = value; *c; c++)
    {
        const int index = NumberIndex(*c);
        const bool outline = sourceY == 336;
        const int padding = outline ? 1 : 0;
        Glyph(index * (outline ? 26 : 22), sourceY, outline ? 13 : 11, outline ? 19 : 17,
              left - (NumberInk[index].left + padding) * CounterScale(), top - padding * CounterScale(), CounterScale(),
              color);
        left += NumberAdvance(index);
    }
}
void Number(const char *value, float right, float top, ZunColor color, unsigned outlineAlpha)
{
    NumberGlyphs(value, right, top, outlineAlpha << 24, 336);
    NumberGlyphs(value, right, top, color, 56);
}
float TimerScale()
{
    return CtrLayout::Single() ? CtrTextSizes::PlayfieldTop : CtrTextSizes::PlayfieldSplit;
}
}

void CtrClassicBossHud::BeginStage(CtrRenderer &renderer)
{
    bossAge = spellAge = 0;
    exitAge = 30;
    spellActive = infoPending = false;
    bonus = successes = attempts = 0;
    recordIndex = -1;
    if (Selected() && !texture)
    {
        u32 width = 0, height = 0;
        texture = renderer.LoadPreparedTexture("boss-spell-hud", width, height);
    }
}
void CtrClassicBossHud::Shutdown(CtrRenderer &renderer)
{
    if (texture)
        renderer.DeleteTexture(texture);
    texture = {};
}
void CtrClassicBossHud::BeginSpell()
{
    if (!Selected())
        return;
    spellActive = true;
    spellAge = 0;
    exitAge = 30;
    Snapshot();
}
void CtrClassicBossHud::EndSpell()
{
    if (!Selected() || !spellActive)
        return;
    Snapshot();
    spellActive = false;
    exitAge = 0;
}
void CtrClassicBossHud::Tick()
{
    if (!Selected() || g_GameManager.isInGameMenu || g_GameManager.isTimeStopped)
        return;
    const float step = g_Supervisor.FramerateMultiplier();
    bossAge = g_Gui.bossPresent ? std::min(30.f, bossAge + step) : 0;
    if (spellActive)
    {
        spellAge += step;
        if (g_EnemyManager.spellcardInfo.isActive)
            Snapshot();
    }
    else
    {
        exitAge = std::min(30.f, exitAge + step);
        if (exitAge < 30)
            History();
    }
}
void CtrClassicBossHud::DrawBar()
{
    if (!Selected())
        return;
    using namespace CtrClassicBossLayout;
    auto &manager = *g_AnmManager;
    manager.SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);
    const unsigned alpha = g_Gui.bossUIOpacity << 24;
    const float health = std::clamp(g_Gui.bossHealthBar2, 0.f, 1.f);
    const bool pc = CtrLayout::Original();
    const float left = pc ? Pc::BarLeft : BarLeft;
    const float top = pc ? Pc::BarTop : BarTop;
    const float height = pc ? Pc::BarHeight : BarHeight;
    const float barWidth = pc ? Pc::BarWidth : BarWidth(TimerScale());
    Gradient(left, top, left + health * barWidth, top + height, alpha | 0xffffff, alpha | 0x202060);
    for (const auto *enemy : g_EnemyManager.bosses)
    {
        if (!enemy || !enemy->flags.active || !enemy->flags.isBoss || enemy->maxLife <= 0)
            continue;
        const float fraction =
            SpellFraction(g_EnemyManager.spellcardInfo.isActive, enemy->lifeCallbackThreshold, enemy->maxLife);
        // TH07 ecldata1.ecl opcode 139 marks the upcoming spell's health pink.
        Gradient(left, top, left + std::min(health, fraction) * barWidth, top + height, alpha | 0xffa0a0,
                 alpha | 0x3f2828);
        break;
    }
    const int count = std::clamp<i32>(g_Gui.eclSetLives, 0, 9);
    for (int i = 0; i < count; i++)
        Gradient(MarkerLeft(i, count, pc), top - (pc ? 0 : 1), MarkerRight(i, count, pc), top + height + (pc ? 0 : 1),
                 alpha | (0xffffff - i * 255 / 9), alpha | 0x202020);
    const int name = std::clamp(CtrDecorations::CurrentBossName(), 0, 10);
    Glyph(name % 2 * 256, 384 + name / 2 * 20, 256, 20, NameLeft + 48 * (1 - bossAge / 30), pc ? Pc::NameTop : NameTop,
          NameScale, alpha | 0xffffff);
    manager.FlushVertexBuffer();
    manager.SetCurrentSprite(nullptr);
    manager.SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
}
void CtrClassicBossHud::DrawTimer(int seconds, ZunColor color)
{
    auto &manager = *g_AnmManager;
    manager.SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);
    auto digit = g_AsciiManager.vm0;
    digit.flags.anchor = AnmVmAnchor_TopLeft;
    digit.flags.zWriteDisable = 1;
    digit.flags.isVisible = digit.flags.flag1 = 1;
    digit.scaleX = digit.scaleY = TimerScale();
    digit.color = color;
    digit.posOffset = ZunVec3(0, 0, 0);
    seconds = std::clamp(seconds, 0, 99);
    for (int i = 0; i < 2; i++)
    {
        manager.SetActiveSprite(&digit, ANM_OFFSET_ASCII + '0' - 0x15 + (i ? seconds % 10 : seconds / 10));
        const float left =
            CtrLayout::Original() ? CtrClassicBossLayout::Pc::TimerLeft : CtrClassicBossLayout::TimerLeft(digit.scaleX);
        digit.pos = ZunVec3(left + 14 * i * digit.scaleX, CtrClassicBossLayout::TimerTop, .495f);
        manager.DrawNoRotation(&digit);
    }
    manager.FlushVertexBuffer();
    manager.SetCurrentSprite(nullptr);
    manager.SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
}
void CtrClassicBossHud::DrawSpellcard(const AnmVm &source)
{
    if (!source.sprite || source.ctrTextWidth <= 0)
        return;
    using namespace CtrClassicBossLayout;
    const bool player = source.activeSpriteIndex == ANM_OFFSET_TEXT + 6;
    const float base = CtrLayout::Single() ? CtrTextSizes::SpellTop : CtrTextSizes::SpellSplit;
    auto vm = source;
    auto sprite = *source.sprite;
    const float width = std::min(source.ctrTextWidth, sprite.widthPx - source.ctrTextStart);
    if (width <= 0)
        return;
    if (source.ctrTextHeight > 0)
    {
        sprite.heightPx = source.ctrTextHeight;
        sprite.uvEnd.y = (sprite.startPixelInclusive.y + sprite.heightPx) / sprite.textureHeight;
    }
    const bool pc = CtrLayout::Original();
    const float titleLeft = pc ? Pc::TitleLeft : TitleLeft(CtrDecorations::CurrentBossName());
    const float available = player ? BossRight - PlayerLeft : BossRight - titleLeft;
    const float horizontal = std::min(base, available / (width * std::max(1.f, source.scaleX)));
    sprite.uvStart.x += source.ctrTextStart / sprite.textureWidth;
    sprite.uvEnd.x = sprite.uvStart.x + width / sprite.textureWidth;
    sprite.widthPx = width;
    vm.sprite = &sprite;
    vm.scaleX = source.scaleX * horizontal;
    vm.scaleY = source.scaleY * base;
    vm.flags.anchor = AnmVmAnchor_TopLeft;
    vm.posOffset = ZunVec3(0, 0, 0);
    vm.pos.x = player ? PlayerLeft + (source.pos.x - 192) : BossRight + (source.pos.x - 256) - width * vm.scaleX;
    const float bossCenter = pc ? Pc::TitleCenter : TitleTop + sprite.heightPx * base * .5f;
    const float playerCenter = PlayerBottom - sprite.heightPx * base * .5f;
    const float center = player ? 344 + (source.pos.y - 344) * (playerCenter - 344) / (440 - 344)
                                : 312 + (source.pos.y - 312) * (312 - bossCenter) / (312 - 40);
    vm.pos.y = center - sprite.heightPx * vm.scaleY * .5f;
    if (player)
        CtrSpellTitleDecoration::Underline(vm.pos.x - 8 * source.scaleX,
                                           vm.pos.x + width * vm.scaleX + 8 * source.scaleX,
                                           vm.pos.y + sprite.heightPx * vm.scaleY + 1, true, vm.color);
    else
    {
        vm.color = (vm.color & 0xff000000) | 0xffffff;
        const float bandZoom = std::min(source.scaleX, available / TitleBandWidth);
        CtrSpellTitleDecoration::BossButterflies(BossRight + (source.pos.x - 256),
                                                 vm.pos.y + (sprite.heightPx * base + 1) * source.scaleY, bandZoom,
                                                 vm.color);
    }
    g_AnmManager->DrawNoRotation(&vm);
    g_AnmManager->SetCurrentSprite(nullptr);
    if (!player)
    {
        infoPending = true;
        infoTop = pc ? center + 4 + 20 * std::clamp(1 - spellAge / 30, 0.f, 1.f)
                     : center + sprite.heightPx * vm.scaleY * .5f + 3 +
                           20 * std::clamp(1 - spellAge / 30, 0.f, 1.f);
        infoOpacity = (source.color >> 24) / 255.f * (spellActive ? 1.f : 1 - exitAge / 30);
    }
}
void CtrClassicBossHud::DrawInfo()
{
    if (!Selected() || !infoPending)
        return;
    infoPending = false;
    if (g_Gui.HasCurrentMsgIdx() || g_Gui.impl->finishedStage || infoOpacity <= 0)
        return;
    auto &manager = *g_AnmManager;
    manager.SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);
    const ZunColor color = (unsigned(infoOpacity * 255) << 24) | 0xffffff;
    const unsigned outlineAlpha = spellActive ? 255 : unsigned(infoOpacity * 255);
    using namespace CtrClassicBossLayout;
    const bool pc = CtrLayout::Original();
    const float labelTop = infoTop + (pc ? 4 : 0);
    const float numberTop = infoTop + (pc ? 2 : 0);
    Glyph(0, 96, 48, 16, pc ? Pc::BonusLeft : BonusLeft, labelTop, CounterScale(), color);
    Glyph(112, 96, 64, 16, pc ? Pc::HistoryLeft : HistoryLeft, labelTop, CounterScale(), color);
    char value[16];
    std::snprintf(value, sizeof(value), "%d", std::clamp(bonus, 0, 99999999));
    Number(value, pc ? Pc::BonusRight : BonusRight, numberTop, color, outlineAlpha);
    std::snprintf(value, sizeof(value), "%02d/%02d", std::clamp(successes, 0, 99), std::clamp(attempts, 0, 99));
    Number(value, pc ? Pc::HistoryRight : HistoryRight, numberTop, color, outlineAlpha);
    manager.FlushVertexBuffer();
    manager.SetCurrentSprite(nullptr);
    manager.SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
}
