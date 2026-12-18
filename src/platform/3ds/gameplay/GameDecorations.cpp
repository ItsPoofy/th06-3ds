#include "platform/3ds/gameplay/GameDecorations.hpp"
#include "platform/3ds/gameplay/BossCounters.hpp"
#include "platform/3ds/gameplay/BossPresentation.hpp"
#include "platform/3ds/gameplay/BossHealthBar.hpp"
#include "platform/3ds/gameplay/BossSpellHud.hpp"
#include "platform/3ds/gameplay/ClassicBossHud.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/gameplay/FocusEffect.hpp"
#include <touhou_ctr/PortraitBlend.hpp>
#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/menu/SelectionArt.hpp"
#include "platform/3ds/menu/TextSizes.hpp"
#include "platform/3ds/rendering/CtrRenderer.hpp"
#include "animation/AnmManager.hpp"
#include "gameplay/Gui.hpp"
#include "gameplay/Player.hpp"
#include "gameplay/GameManager.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstring>
namespace
{
int current = 0, playerFace = 0, fade = 0, stage = 0, playerCharacter = -1;
int bombFace = -1, bossSpellFace = -1;
int bossIdentity = -1;
int dialogueSpeaker = -1;
TouhouCtr::PortraitBlend<6> playerBlend;
TouhouCtr::PortraitBlend<4> bossBlend;
bool dialogue = false, mainBossSeen = false, miniboss = false;
bool releasingDialogue = false;
constexpr unsigned battleOpacity = 144;
unsigned faceOpacity[2] = {battleOpacity, battleOpacity};
unsigned dialogueOpacity[2] = {battleOpacity, battleOpacity};
AnmVm dialogueFaces[2];
int BossName(const AnmLoadedSprite *sprite = nullptr)
{
    if (sprite && sprite->sourceFileIndex >= 0 && sprite->sourceFileIndex < 128)
    {
        const auto *file = g_AnmManager->anmFiles[sprite->sourceFileIndex];
        if (file)
        {
            const char *name = reinterpret_cast<const char *>(file) + file->nameOffset;
            // The first listed face found anywhere in the file name wins.
            static const char faces[][3] = {"03", "05", "06", "08", "09", "10", "12"};
            static const int names[] = {2, 4, 5, 7, 8, 9, 10};
            int best = 7;
            for (const char *face = strstr(name, "face"); face; face = strstr(face + 1, "face"))
                for (int i = 0; i < best; i++)
                    if (face[4] == faces[i][0] && face[5] == faces[i][1])
                        best = i;
            if (best < 7)
                return names[best];
        }
    }
    if (miniboss && stage == 2)
        return 3;
    if (miniboss && stage == 4)
        return 6;
    switch (stage)
    {
    case 1:
        return 2;
    case 2:
        return 4;
    case 3:
        return 5;
    case 4:
        return 7;
    case 5:
        return 8;
    case 6:
        return current < 2 ? 8 : 9;
    default:
        return current < 2 ? 7 : 10;
    }
}
bool HasTitle(int index)
{
    return index != 3 && index != 6;
}
float NameCardHeight(int index)
{
    return index == 6 ? 36.f : CtrLayout::NameCardHeight;
}
void Name(int index, bool right, unsigned alpha, float slide = 0)
{
    char name[16] = "name";
    *std::to_chars(name + 4, name + sizeof(name) - 1, index).ptr = 0;
    const float width = CtrLayout::Left();
    const float x = (right ? 400.f - width : 0.f) + slide;
    // Overlay the translucent front.anm gradient on the lower portrait.
    const float height = NameCardHeight(index), y = 240 - height;
    CtrSelectionArt::DrawStretched(right ? "name-bar" : "player-name-bar", x, y, width, height,
                                   TouhouCtr::Rgba(255, 255, 255, alpha));
    const float textY = HasTitle(index) ? y : 204.f;
    CtrSelectionArt::Draw(name, x + width * .5f, textY, TouhouCtr::Rgba(255, 255, 255, alpha), true);
}
void Counters(bool right, int lives, int bombs, unsigned alpha = 255)
{
    if (!CtrSettings::Enabled(CtrSettings::Toggle::QuickInfo))
        return;
    char values[2][12];
    *std::to_chars(values[0], values[0] + 11, std::max(0, lives)).ptr = 0;
    *std::to_chars(values[1], values[1] + 11, std::max(0, bombs)).ptr = 0;
    const float height = NameCardHeight(right ? BossName() : g_GameManager.character);
    const float y = 240 - height - 20;
    const float width = 44 + 14 * (std::strlen(values[0]) + std::strlen(values[1]));
    const float left = right ? 400 - CtrLayout::Left() : 0;
    float x = left + (CtrLayout::Left() - width) * .5f;
    for (int i = 0; i < 2; i++)
    {
        CtrSelectionArt::Draw(i == 0 ? "hud-life-star" : "hud-bomb-star", x, y, TouhouCtr::Rgba(255, 255, 255, alpha));
        x += 18;
        for (const char *digit = values[i]; *digit; digit++, x += 14)
            CtrSelectionArt::DrawDigit(*digit - '0', x, y, 1, TouhouCtr::Rgba(255, 255, 255, alpha));
        x += 4;
    }
}
void Portrait(int index, bool right, unsigned alpha)
{
    if (index < 0 || index >= 2048)
        return;
    const auto &sprite = g_AnmManager->sprites[index];
    if (!alpha || sprite.sourceFileIndex < 0 || sprite.sourceFileIndex >= 264 || sprite.widthPx <= 0 ||
        sprite.heightPx <= 0)
        return;
    auto *gpu =
        static_cast<CtrRenderer *>(g_GfxBackend)->TextureImage(g_AnmManager->textures[sprite.sourceFileIndex].handle);
    if (!gpu)
        return;
    Tex3DS_SubTexture sub{u16(sprite.widthPx),  u16(sprite.heightPx), sprite.uvStart.x,
                          1 - sprite.uvStart.y, sprite.uvEnd.x,       1 - sprite.uvEnd.y};
    // Fit the body frame and crop wide portrait wings.
    const float bodyWidth = std::min(sprite.widthPx, sprite.heightPx * .5f);
    const float scale = std::min(CtrLayout::Left() / bodyWidth, 190.f / sprite.heightPx);
    const float w = sprite.widthPx * scale, h = sprite.heightPx * scale;
    // Keep sidebar portraits fixed during dialogue animations.
    const float sideLeft = right ? 400 - CtrLayout::Left() : 0;
    const float x = sideLeft + (CtrLayout::Left() - w) * .5f, y = 240 - h;
    CtrNative::DrawImage({gpu, &sub}, x, y, TouhouCtr::Rgba(255, 255, 255, alpha), scale, scale);
}

}
void CtrDecorations::BeginStage(int nextStage)
{
    CtrBossPresentation::Reset();
    CtrBossHealthBar::Reset();
    CtrBossSpellHud::Reset();
    CtrClassicBossHud::BeginStage(*static_cast<CtrRenderer *>(g_GfxBackend));
    const bool continuing = playerCharacter == g_GameManager.character && nextStage == stage + 1;
    if (continuing)
    {
        playerBlend.Select(0);
        playerBlend.Tick();
    }
    else
        playerBlend.Reset();
    playerCharacter = g_GameManager.character;
    stage = nextStage;
    fade = 0;
    current = playerFace = 0;
    dialogue = mainBossSeen = miniboss = false;
    bombFace = bossSpellFace = dialogueSpeaker = bossIdentity = -1;
    bossBlend.Reset();
    releasingDialogue = false;
    faceOpacity[0] = faceOpacity[1] = battleOpacity;
    dialogueOpacity[0] = dialogueOpacity[1] = battleOpacity;
    for (auto &vm : dialogueFaces)
        vm.flags.isVisible = 0;
    // Read the current face textures so dialogue replacements take effect.
    CtrFocusEffect::BeginStage();
}
int CtrDecorations::CurrentBossName()
{
    return bossIdentity >= 0 ? bossIdentity : BossName();
}
void CtrDecorations::SelectPortrait(int portrait)
{
    if (portrait < 0 || portrait >= 4)
        return;
    current = portrait;
}
void CtrDecorations::PracticeBoss(bool midboss)
{
    // Stages 6/Extra: midboss face slots 0-1, end boss 2-3. Stages 2/4 have no midboss portrait.
    mainBossSeen = !midboss;
    miniboss = midboss && (stage == 2 || stage == 4);
    current = !midboss && stage >= 6 ? 2 : 0;
}
void CtrDecorations::PlayerSpellcard(int sprite)
{
    bombFace = sprite - ANM_SPRITE_FACE_CHARA_START;
}
void CtrDecorations::EndPlayerSpellcard()
{
    bombFace = -1;
}
void CtrDecorations::BossSpellcard(int sprite)
{
    if (sprite >= 0 && sprite < 4)
        bossSpellFace = sprite;
}
void CtrDecorations::EndBossSpellcard()
{
    if (bossSpellFace >= 0)
        current = bossSpellFace;
    bossSpellFace = -1;
}
void CtrDecorations::BeginDialogue()
{
    releasingDialogue = false;
    dialogueSpeaker = -1;
    dialogueOpacity[0] = dialogueOpacity[1] = battleOpacity;
    EndBossSpellcard();
    dialogue = true;
    for (auto &portrait : dialogueFaces)
        portrait = {};
}
void CtrDecorations::DialogueSpeaker(int side)
{
    if (side < 0 || side > 1)
        return;
    dialogueSpeaker = side;
    releasingDialogue = false;
}
void CtrDecorations::UpdateDialogue(const GuiMsgVm &message)
{
    dialogue = message.currentMsgIdx >= 0;
    if (!dialogue)
        dialogueSpeaker = -1;
    if (dialogue)
    {
        for (int i = 0; i < 2; i++)
            dialogueFaces[i] = message.portraits[i];
        const int p = message.portraits[0].activeSpriteIndex - ANM_SPRITE_FACE_CHARA_START;
        if (p >= 0 && p < 6)
            playerFace = p;
        if (message.portraits[1].sprite && message.portraits[1].flags.isVisible)
            mainBossSeen = true;
    }
    for (int i = 0; i < 2; i++)
    {
        const unsigned target = dialogue && !releasingDialogue
                                    ? (dialogueSpeaker >= 0 ? (dialogueSpeaker == i ? 255 : 128) : dialogueOpacity[i])
                                    : battleOpacity;
        faceOpacity[i] = unsigned(std::clamp(int(target), int(faceOpacity[i]) - 16, int(faceOpacity[i]) + 16));
    }
}
void CtrDecorations::PortraitInterrupt(int side, int interrupt)
{
    if (side < 0 || side > 1)
        return;
    // ANM interrupts 1/3 speak, 4 listen, and 2/5 leave. ECL resume is not dialogue end.
    if (interrupt == 1 || interrupt == 3 || interrupt == 4)
    {
        releasingDialogue = false;
        dialogueOpacity[side] = interrupt == 4 ? 128 : 255;
    }
    else if (interrupt == 2 || interrupt == 5)
        dialogueOpacity[side] = battleOpacity;
}
void CtrDecorations::EndDialogue()
{
    releasingDialogue = true;
    dialogueSpeaker = -1;
}
void CtrDecorations::UpdateBoss(bool present, int portrait)
{
    CtrFocusEffect::Update();
    CtrBossCounters::Observe(present);
    if (dialogue)
        SelectPortrait(portrait);
    if (present && (fade == 0 || mainBossSeen))
        miniboss = !mainBossSeen && (stage == 2 || stage == 4);
    const bool shown = present || CtrBossPresentation::Visible() ||
                       (dialogue && dialogueFaces[1].sprite && dialogueFaces[1].flags.isVisible);
    fade = std::clamp(fade + (shown ? 2 : -3), 0, 60);
    playerBlend.Select(bombFace >= 0 ? bombFace : playerFace);
    playerBlend.Tick();
    const int expression = bossSpellFace >= 0 ? bossSpellFace : current;
    const int identity = BossName(&g_AnmManager->sprites[ANM_SPRITE_FACE_STAGE_START + expression]);
    if (identity != bossIdentity)
    {
        bossBlend.Reset(expression);
        bossIdentity = identity;
    }
    else
        bossBlend.Select(expression);
    bossBlend.Tick();
}
void CtrDecorations::DrawPortrait()
{
    {
        const unsigned alpha = faceOpacity[0];
        for (int i = 0; i < 6; i++)
            if (playerBlend.weights[i] > 0)
                Portrait(ANM_SPRITE_FACE_CHARA_START + i, false, unsigned(alpha * playerBlend.weights[i]));
        if (CtrLayout::Single())
        {
            Name(g_GameManager.character, false, 255);
            Counters(false, g_GameManager.livesRemaining + 1, g_GameManager.bombsRemaining);
        }
    }
    if (CtrLayout::Single())
    {
        char difficulty[] = "difficulty0";
        difficulty[10] += std::clamp(int(g_GameManager.difficulty), 0, 4);
        CtrSelectionArt::DrawStatus(difficulty, CtrLayout::Left() * .5f, 0, 0xffffffff, true);
        CtrSelectionArt::DrawStage(g_GameManager.currentStage, g_GameManager.difficulty, 400 - CtrLayout::Left() * .5f,
                                   0, true);
    }
    if (fade <= 0 || (dialogue && !dialogueFaces[1].flags.isVisible))
        return;
    const unsigned alpha = faceOpacity[1] * fade / 60;
    if (miniboss)
    {
        // Daiyousei and Koakuma have no dialogue portrait assets.
        if (CtrLayout::Single())
            Name(BossName(), true, 255 * fade / 60);
    }
    else
    {
        for (int i = 0; i < 4; i++)
            if (bossBlend.weights[i] > 0 &&
                BossName(&g_AnmManager->sprites[ANM_SPRITE_FACE_STAGE_START + i]) == bossIdentity)
                Portrait(ANM_SPRITE_FACE_STAGE_START + i, true, unsigned(alpha * bossBlend.weights[i]));
        if (CtrLayout::Single())
            Name(CurrentBossName(), true, 255 * fade / 60);
    }
    if (CtrLayout::Single())
        Counters(true, CtrBossCounters::Lives(), CtrBossCounters::Spells(), 255 * fade / 60);
}
void CtrDecorations::DrawHitbox(C3D_RenderTarget *top, C3D_RenderTarget *bottom)
{
    CtrFocusEffect::Draw(top, bottom);
}
void CtrDecorations::Shutdown()
{
    CtrFocusEffect::Shutdown();
}
