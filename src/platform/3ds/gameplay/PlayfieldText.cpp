#include "platform/3ds/gameplay/PlayfieldText.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "animation/AnmManager.hpp"
#include "gameplay/GameManager.hpp"
#include "gameplay/Gui.hpp"
#include "platform/3ds/menu/TextSizes.hpp"
#include "platform/3ds/gameplay/DialogueReveal.hpp"
#include "graphics/AsciiManager.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/gameplay/BossHealthBar.hpp"
#include "platform/3ds/gameplay/BossSpellHud.hpp"
#include "platform/3ds/gameplay/ClassicBossHud.hpp"
#include "platform/3ds/gameplay/SpellTitleLayout.hpp"
#include "platform/3ds/gameplay/BossSpellLayout.hpp"
#include "platform/3ds/gameplay/SpellTitleDecoration.hpp"
#include "platform/3ds/gameplay/GameDecorations.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace
{
int musicFrame = 450;
bool musicBlocked = false;
float dialoguePanel = 0;
bool ModernBossLayout()
{
    return CtrSettings::BossBar() == CtrSettings::BossBarStyle::Modern && CtrBossHealthBar::Available();
}
}
void CtrPlayfieldText::ResetDialoguePanel()
{
    dialoguePanel = 0;
}
void CtrPlayfieldText::TickDialoguePanel(bool visible)
{
    dialoguePanel = std::clamp(dialoguePanel + (visible ? 1.f / 12 : -1.f / 18), 0.f, 1.f);
}
float CtrPlayfieldText::DialoguePanelOpacity()
{
    return dialoguePanel * dialoguePanel * (3 - 2 * dialoguePanel);
}
float CtrPlayfieldText::DialogueTop()
{
    const float textHeight = 12 + 28 * (CtrDialogue::Capacity - 1) + 20 * Scale() + 8;
    return 464.f - std::max(CtrLayout::NameCardHeight / CtrLayout::Scale(), textHeight);
}
float CtrPlayfieldText::ResultsLeft()
{
    char score[16];
    std::snprintf(score, sizeof(score), "%8d", g_Gui.impl ? g_Gui.impl->stageScore : 0);
    const float columns = std::max(20, int(12 + std::strlen(score)));
    return (Left + Right - (columns * 14 + 2) * CtrTextSizes::Results) * .5f;
}
unsigned CtrPlayfieldText::Fade(int frame, int duration)
{
    float t = std::clamp(std::min(frame / 12.f, (duration - frame) / 18.f), 0.f, 1.f);
    return unsigned(255 * t * t * (3 - 2 * t));
}
void CtrPlayfieldText::CueMusic()
{
    musicFrame = 0;
    musicBlocked = false;
}
void CtrPlayfieldText::TickMusic(bool dialogueVisible)
{
    musicBlocked = dialogueVisible;
    if (musicFrame >= 450)
        return;
    if (dialogueVisible)
        musicFrame = 120;
    else
        ++musicFrame;
}
void CtrPlayfieldText::QueueNotification(const ZunVec3 &position, const char *text, int frame, int duration,
                                         int fadeOutFrame)
{
    if (g_Gui.impl && g_Gui.impl->finishedStage)
        return;
    const float width = 14.f * std::strlen(text) + 2;
    const float size = std::min(Scale(), (Right - Left) / width);
    const auto savedColor = g_AsciiManager.color;
    const auto savedScale = g_AsciiManager.scale;
    const unsigned alpha = std::min(Fade(frame, duration), Fade(std::max(frame, fadeOutFrame), duration));
    g_AsciiManager.color = (savedColor & 0xffffff) | (alpha << 24);
    g_AsciiManager.scale = ZunVec2(size, size);
    auto centered = position;
    centered.x = 224 - width * size * .5f;
    g_AsciiManager.AddFormatText(&centered, "%s", text);
    g_AsciiManager.color = savedColor;
    g_AsciiManager.scale = savedScale;
}
float CtrPlayfieldText::Scale()
{
    if (g_Gui.impl && g_Gui.impl->finishedStage)
        return CtrTextSizes::Results;
    return CtrLayout::Single() ? CtrTextSizes::PlayfieldTop : CtrTextSizes::PlayfieldSplit;
}
void CtrPlayfieldText::QueueBonus(const ZunVec3 &position, int score, int frames, int fadeOutFrame)
{
    char text[32];
    std::snprintf(text, sizeof(text), "BONUS %8d", score);
    QueueNotification(position, text, frames, BonusDuration, fadeOutFrame);
}
void CtrPlayfieldText::EnlargeAscii(ZunVec3 &position, ZunVec2 &scale, const char *text, bool stageResults)
{
    if (stageResults)
    {
        // Use the result grid's shared left edge and scale.
        scale = ZunVec2(CtrTextSizes::Results, CtrTextSizes::Results);
        return;
    }
    int columns = 0, line = 0;
    for (const char *c = text; *c; c++)
    {
        if (*c == '\n')
        {
            columns = std::max(columns, line);
            line = 0;
        }
        else
            ++line;
    }
    columns = std::max(columns, line);
    const float width = columns * 14.f * scale.x;
    // Enlarge text once, preserving existing scale.
    const float factor =
        std::min(std::max(1.f, Scale() / std::max(scale.x, scale.y)), (Right - Left) / std::max(1.f, width));
    const float anchor =
        std::clamp((position.x - float(GAME_REGION_LEFT)) / std::max(1.f, float(GAME_REGION_WIDTH) - width), 0.f, 1.f);
    position.x -= anchor * width * (factor - 1);
    scale.x *= factor;
    scale.y *= factor;
    position.x = std::clamp(position.x, Left, std::max(Left, Right - columns * 14.f * scale.x));
    position.y = std::min(position.y, Bottom - 16 * scale.y);
}
void CtrPlayfieldText::Draw(const AnmVm &source, bool centered, float targetScale)
{
    if (!source.sprite || source.ctrTextWidth <= 0)
    {
        g_AnmManager->Draw(&source);
        return;
    }
    auto vm = source;
    auto sprite = *source.sprite;
    const float width = std::min(source.ctrTextWidth, sprite.widthPx - source.ctrTextStart);
    if (width <= 0)
        return;
    const float factor = std::min(targetScale > 0 ? targetScale : Scale(), (Right - Left) / std::max(1.f, width));
    const float originalLeft =
        source.pos.x - ((source.flags.anchor & AnmVmAnchor_Left) ? 0 : sprite.widthPx * source.scaleX * .5f);
    const float right = originalLeft + (source.ctrTextStart + width) * source.scaleX;
    sprite.uvStart.x += source.ctrTextStart / sprite.textureWidth;
    sprite.uvEnd.x = sprite.uvStart.x + width / sprite.textureWidth;
    sprite.widthPx = width;
    vm.sprite = &sprite;
    vm.scaleX = vm.scaleY = factor;
    vm.flags.anchor = AnmVmAnchor_TopLeft;
    vm.pos.x = right - width * vm.scaleX;
    vm.pos.x = std::clamp(vm.pos.x, Left, std::max(Left, Right - width * vm.scaleX));
    vm.pos.y = source.pos.y - ((source.flags.anchor & AnmVmAnchor_Top) ? 0 : sprite.heightPx * source.scaleY * .5f);
    vm.pos.y = std::min(vm.pos.y, Bottom - sprite.heightPx * vm.scaleY);
    if (centered)
    {
        vm.flags.anchor = AnmVmAnchor_Center;
        vm.pos = source.pos;
    }
    // Preserve screen-space fade and rotation independently of stage projection.
    g_AnmManager->Draw(&vm);
    g_AnmManager->SetCurrentSprite(nullptr);
}
void CtrPlayfieldText::DrawStageTitle(const AnmVm &source, int stage)
{
    if (!source.sprite || source.ctrTextWidth <= 0)
        return;
    const float width = std::min(source.ctrTextWidth, source.sprite->widthPx - source.ctrTextStart);
    if (width <= 0)
        return;
    const float size = CtrLayout::Single() ? 1.5f : 1.25f;
    // Normalize text.anm's 1.5x caption scale before fitting the playfield.
    auto caption = source;
    caption.color = (source.color & 0xffffffu) | (Fade(source.currentTimeInScript.current - 120, 240) << 24);
    caption.posOffset = ZunVec3(0, 0, 0);
    caption.rotation = ZunVec3(0, 0, 0);
    caption.scaleX = 1;
    caption.scaleY = 1;
    const float textHeight = source.ctrTextHeight > 0 ? source.ctrTextHeight : 16.f;
    const float headingHeight = 16 * size, captionHeight = textHeight * size;
    const float centerX = GAME_REGION_LEFT + GAME_REGION_WIDTH * .5f;
    const float headingTop = 224 - (headingHeight + 12 + captionHeight) * .5f;
    caption.pos.x = centerX;
    caption.pos.y = headingTop + headingHeight + 12 + captionHeight * .5f;
    auto sprite = *source.sprite;
    sprite.heightPx = textHeight;
    sprite.uvEnd.y = (sprite.startPixelInclusive.y + textHeight) / sprite.textureHeight;
    sprite.uvStart.x += source.ctrTextStart / sprite.textureWidth;
    sprite.uvEnd.x = sprite.uvStart.x + width / sprite.textureWidth;
    sprite.widthPx = width;
    caption.sprite = &sprite;
    caption.flags.anchor = AnmVmAnchor_Center;
    caption.scaleX = caption.scaleY = size;
    g_AnmManager->Draw(&caption);
    g_AnmManager->SetCurrentSprite(nullptr);
    char label[24];
    if (stage < 6)
        std::snprintf(label, sizeof(label), "STAGE %d", stage);
    else
        std::snprintf(label, sizeof(label), "%s", stage == 6 ? "FINAL STAGE" : "EXTRA STAGE");
    const auto savedColor = g_AsciiManager.color;
    const auto savedScale = g_AsciiManager.scale;
    g_AsciiManager.color = (caption.color & 0xff000000u) | 0xffff40u;
    g_AsciiManager.scale = ZunVec2(size, size);
    ZunVec3 position(centerX - (14 * std::strlen(label) + 2) * size * .5f, headingTop, source.pos.z);
    g_AsciiManager.AddFormatText(&position, "%s", label);
    g_AsciiManager.color = savedColor;
    g_AsciiManager.scale = savedScale;
}
void CtrPlayfieldText::DrawMusicTitle(const AnmVm &source)
{
    if (g_Gui.impl && g_Gui.impl->finishedStage)
        return;
    if (!source.sprite || source.ctrTextWidth <= 0)
        return;
    // Fade cropped music titles uniformly to avoid exposing off-screen padding.
    const int frame = musicFrame;
    if (musicBlocked || frame <= 120 || frame >= 450)
        return;
    const float opacity = std::clamp(std::min((frame - 120) / 24.f, (450 - frame) / 24.f), 0.f, 1.f);
    const unsigned alpha = unsigned(255 * opacity * opacity * (3 - 2 * opacity));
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
    const float factor = Scale() * (CtrSettings::English() ? .9f : 1.f);
    sprite.uvStart.x += source.ctrTextStart / sprite.textureWidth;
    sprite.uvEnd.x = sprite.uvStart.x + width / sprite.textureWidth;
    sprite.widthPx = width;
    vm.sprite = &sprite;
    vm.scaleX = vm.scaleY = factor;
    vm.flags.anchor = AnmVmAnchor_TopLeft;
    vm.posOffset = ZunVec3(0, 0, 0);
    vm.pos = ZunVec3(Right - width * vm.scaleX, Bottom - sprite.heightPx * vm.scaleY, source.pos.z);
    vm.color = (source.color & 0xffffffu) | (alpha << 24);
    vm.flags.isVisible = vm.flags.flag1 = 1;
    g_AnmManager->DrawNoRotation(&vm);
    g_AnmManager->SetCurrentSprite(nullptr);
}
void CtrPlayfieldText::DrawSpellcard(const AnmVm &source, const AnmVm &background)
{
    if (g_Gui.impl && g_Gui.impl->finishedStage)
        return;
    const bool player = source.activeSpriteIndex == ANM_OFFSET_TEXT + 6;
    const bool classic = CtrSettings::BossBar() == CtrSettings::BossBarStyle::Classic;
    if (classic && !player)
    {
        CtrClassicBossHud::DrawSpellcard(source);
        return;
    }
    if (!source.sprite || source.ctrTextWidth <= 0)
    {
        Draw(source);
        return;
    }
    auto vm = source;
    auto sprite = *source.sprite;
    const float width = std::min(source.ctrTextWidth, sprite.widthPx - source.ctrTextStart);
    if (width <= 0)
        return;
    const float base = CtrLayout::Single() ? CtrTextSizes::SpellTop : CtrTextSizes::SpellSplit;
    if (source.ctrTextHeight > 0)
    {
        sprite.heightPx = source.ctrTextHeight;
        sprite.uvEnd.y = (sprite.startPixelInclusive.y + sprite.heightPx) / sprite.textureHeight;
    }
    // Preserve text.anm animation when cropping text. Classic shares Modern's player title.
    const bool modern = ModernBossLayout() || (classic && player);
    const float titleLeft = CtrBossSpellLayout::TitleLeft(CtrDecorations::CurrentBossName());
    const float available = modern && !player ? CtrBossSpellLayout::Right - titleLeft : Right - Left - 16;
    const float fitX = std::min(base, available / (std::max(1.f, width) * std::max(1.f, source.scaleX)));
    sprite.uvStart.x += source.ctrTextStart / sprite.textureWidth;
    sprite.uvEnd.x = sprite.uvStart.x + width / sprite.textureWidth;
    sprite.widthPx = width;
    vm.sprite = &sprite;
    vm.scaleX = source.scaleX * fitX;
    vm.scaleY = source.scaleY * base;
    vm.flags.anchor = AnmVmAnchor_TopLeft;
    const auto placement = CtrSpellTitleLayout::Place(player, modern, source.pos.x, source.pos.y, source.scaleX, width,
                                                      sprite.heightPx, fitX, base, titleLeft);
    vm.pos.x = placement.x;
    vm.pos.y = placement.y;
    vm.posOffset = ZunVec3(0, 0, 0);
    if (!player)
        vm.color = (vm.color & 0xff000000) | 0xffffff;
    if (modern)
    {
        if (player)
            CtrSpellTitleDecoration::Underline(placement.edgeLeft, placement.edgeRight,
                                               vm.pos.y + sprite.heightPx * vm.scaleY + 1, true, vm.color);
        else
        {
            const float height = sprite.heightPx * base;
            CtrSpellTitleDecoration::BossButterflies(
                placement.edgeRight, vm.pos.y + (CtrBossSpellLayout::Baseline(height) - 16) * source.scaleY,
                source.scaleX, vm.color);
        }
    }
    else if (background.sprite)
    {
        auto bar = background;
        bar.flags.anchor = AnmVmAnchor_Center;
        bar.pos = ZunVec3((placement.edgeLeft + placement.edgeRight) * .5f,
                          vm.pos.y + sprite.heightPx * vm.scaleY * .5f, source.pos.z);
        bar.posOffset = ZunVec3(0, 0, 0);
        const unsigned alpha = (background.color >> 24) * (vm.color >> 24) / 255;
        bar.color = (bar.color & 0xffffffu) | (alpha << 24);
        bar.scaleX = (placement.edgeRight - placement.edgeLeft) / background.sprite->widthPx;
        bar.scaleY = (sprite.heightPx * vm.scaleY + 8) / background.sprite->heightPx;
        g_AnmManager->DrawNoRotation(&bar);
    }
    g_AnmManager->DrawNoRotation(&vm);
    g_AnmManager->SetCurrentSprite(nullptr);
}
void CtrPlayfieldText::QueueBossTimer(const ZunVec3 &originalPosition, int seconds)
{
    if (CtrSettings::BossBar() == CtrSettings::BossBarStyle::Classic)
    {
        CtrClassicBossHud::DrawTimer(seconds, g_AsciiManager.color);
        return;
    }
    if (CtrBossSpellHud::DrawTimer(seconds, g_AsciiManager.color))
        return;
    if (!ModernBossLayout())
    {
        auto &manager = *g_AnmManager;
        manager.SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);
        auto digit = g_AsciiManager.vm0;
        digit.flags.anchor = AnmVmAnchor_TopLeft;
        digit.flags.zWriteDisable = 1;
        digit.flags.isVisible = digit.flags.flag1 = 1;
        digit.scaleX = digit.scaleY = Scale();
        digit.color = g_AsciiManager.color;
        digit.posOffset = ZunVec3(0, 0, 0);
        seconds = std::clamp(seconds, 0, 99);
        for (int i = 0; i < 2; i++)
        {
            manager.SetActiveSprite(&digit, ANM_OFFSET_ASCII + '0' - 0x15 + (i ? seconds % 10 : seconds / 10));
            digit.pos = ZunVec3(GAME_REGION_RIGHT - (30 - 14 * i) * digit.scaleX, 16, .495f);
            manager.DrawNoRotation(&digit);
        }
        manager.FlushVertexBuffer();
        manager.SetCurrentSprite(nullptr);
        manager.SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
        return;
    }
    auto position = originalPosition;
    const auto savedScale = g_AsciiManager.scale;
    if (ModernBossLayout())
    {
        const float size = Scale();
        g_AsciiManager.scale = ZunVec2(size, size);
        position.x = 224.f - (2 * 14 + 2) * size * .5f;
        position.y = 40.f;
        if (g_Gui.impl && g_Gui.impl->enemySpellcardName.flags.isVisible)
        {
            const float titleScale = CtrLayout::Single() ? CtrTextSizes::SpellTop : CtrTextSizes::SpellSplit;
            position.y = std::max(position.y, 16.f + g_Gui.impl->enemySpellcardName.ctrTextHeight * titleScale + 4.f);
        }
    }
    g_AsciiManager.AddFormatText(&position, "%.2d", seconds);
    g_AsciiManager.scale = savedScale;
}
void CtrPlayfieldText::DrawDialogue(const AnmVm *lines)
{
    for (int i = 0; i < CtrDialogue::Capacity; i++)
    {
        const auto &source = lines[i];
        if (!source.sprite || !source.flags.isVisible)
            continue;
        auto vm = source;
        auto sprite = *source.sprite;
        if (source.ctrTextHeight > 0)
        {
            sprite.heightPx = source.ctrTextHeight;
            sprite.uvEnd.y = (sprite.startPixelInclusive.y + sprite.heightPx) / sprite.textureHeight;
        }
        if (source.ctrTextWidth > 0)
        {
            sprite.widthPx = std::min(source.ctrTextWidth, sprite.widthPx);
            sprite.uvEnd.x = sprite.uvStart.x + sprite.widthPx / sprite.textureWidth;
        }
        const float factor =
            CtrSettings::English() ? Scale() : std::min(Scale(), 352.f / std::max(1.f, sprite.widthPx));
        sprite.widthPx = CtrDialogue::Width(i, sprite.widthPx);
        if (sprite.widthPx <= 0)
            continue;
        // Keep the UV-to-pixel ratio fixed as the reveal edge advances.
        sprite.widthPx = std::ceil(sprite.widthPx * factor) / factor;
        sprite.uvEnd.x = sprite.uvStart.x + sprite.widthPx / sprite.textureWidth;
        vm.sprite = &sprite;
        vm.flags.anchor = AnmVmAnchor_TopLeft;
        vm.pos = ZunVec3(CtrSettings::English() ? 40.f : Left, DialogueTop() + 12 + 28 * i, source.pos.z);
        vm.posOffset = ZunVec3(0, 0, 0);
        vm.scaleX = factor;
        vm.scaleY = Scale();
        g_AnmManager->DrawNoRotation(&vm);
        g_AnmManager->SetCurrentSprite(nullptr);
    }
}
