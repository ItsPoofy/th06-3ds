#ifdef __3DS__
#include <touhou_ctr/Log.hpp>
#include "platform/3ds/system/Runtime.hpp"
#endif
#include "gameplay/Gui.hpp"
#include "practice/Retry.hpp"
#ifdef __3DS__
#include "platform/3ds/gameplay/GameDecorations.hpp"
#include "platform/3ds/gameplay/PlayfieldText.hpp"
#include "platform/3ds/gameplay/DialogueReveal.hpp"
#include "platform/3ds/system/LatchedInput.hpp"
#include "platform/3ds/gameplay/GameplayLayout.hpp"
#include "platform/3ds/gameplay/GameplayLogo.hpp"
#include "platform/3ds/gameplay/BossHealthBar.hpp"
#include "platform/3ds/gameplay/BossSpellHud.hpp"
#include "platform/3ds/gameplay/ClassicBossHud.hpp"
#include "platform/3ds/gameplay/PauseMenu.hpp"
#include "practice/Th06Run.hpp"
#include "practice/Session.hpp"
#include "gameplay/EnemyManager.hpp"
#endif
#ifdef __3DS__
namespace
{
// OG mode shows the PC presentation; the other layouts use the port's adapted text and HUD.
bool PortPresentation()
{
    return !CtrLayout::Original();
}
bool AlternateBossHud()
{
    const auto style = CtrSettings::BossBar();
    return style == CtrSettings::BossBarStyle::Classic ||
           (style == CtrSettings::BossBarStyle::Modern && CtrBossHealthBar::Available());
}
// Row spacing of the PC dialogue lines (text.anm scripts 0x702 and 0x703 place them at y 388 and 412).
constexpr f32 DialogueLineSpacing = 24.0f;
// TextHelper::Measure reports the text width plus this margin.
constexpr f32 MeasureMargin = 2.0f;
} // namespace
#endif

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <iterator>

#include "animation/AnmManager.hpp"
#include "graphics/AsciiManager.hpp"
#include "core/Chain.hpp"
#include "core/ChainPriorities.hpp"
#include "core/FileSystem.hpp"
#include "gameplay/GameManager.hpp"
#include "gameplay/Player.hpp"
#include "audio/SoundPlayer.hpp"
#include "gameplay/Stage.hpp"
#include "core/ZunColor.hpp"
#include "core/utils.hpp"
#include "graphics/TextHelper.hpp"

Gui g_Gui;
static ChainElem g_GuiCalcChain;
static ChainElem g_GuiDrawChain;

// Spell card name bars span the name plus 16 pixels. The PC derives the name width from its Shift-JIS
// byte count (two bytes per 15-pixel glyph). This source stores names as UTF-8 and OG mode shows
// translations, so OG measures the displayed name instead.
#ifdef __3DS__
static void TempTiming(const char *what, const u64 *ticks, int count)
{
    char line[200];
    int used = std::snprintf(line, sizeof(line), "OGPERF %s", what);
    for (int i = 1; i < count && used < int(sizeof(line)); i++)
        used += std::snprintf(line + used, sizeof(line) - used, " %.2f", double(ticks[i] - ticks[i - 1]) * 1000.0 / SYSCLOCK_ARM11);
    TouhouCtr::Log::Timing("%s", line);
}
#endif
static f32 SpellcardBarLength(const char *name)
{
#ifdef __3DS__
    if (!PortPresentation())
        return TextHelper::Measure(name, 15) - MeasureMargin + 16.0f;
#endif
    return std::strlen(name) * 15 / 2.0f + 16.0f;
}

bool Gui::IsStageFinished() const
{
    return this->impl->loadingScreenSprite.activeSpriteIndex >= 0 && this->impl->loadingScreenSprite.flags.isStopped;
}

void Gui::EndPlayerSpellcard() const
{
#ifdef __3DS__
    CtrDecorations::EndPlayerSpellcard();
#endif
    (this->impl->bombSpellcardName).pendingInterrupt = 1;
}

void Gui::EndEnemySpellcard() const
{
#ifdef __3DS__
    CtrDecorations::EndBossSpellcard();
    CtrBossSpellHud::End();
    CtrClassicBossHud::EndSpell();
#endif
    this->impl->enemySpellcardName.pendingInterrupt = 1;
    return;
}

bool Gui::IsDialogueSkippable() const
{
    return (this->impl->msg).dialogueSkippable;
}

void Gui::ShowBonusScore(u32 bonusScore) const
{
    this->impl->bonusScore.pos = ZunVec3(416.0f, 32.0f, 0.0f);
    this->impl->bonusScore.isShown = 1;
    this->impl->bonusScore.timer.InitializeForPopup();
    this->impl->bonusScore.fmtArg = bonusScore;
    return;
}

void Gui::ShowFullPowerMode(i32 fmtArg) const
{
    this->impl->fullPowerMode.pos = ZunVec3(416.0f, 232.0f, 0.0f);
    this->impl->fullPowerMode.isShown = 1;
    this->impl->fullPowerMode.timer.InitializeForPopup();
    this->impl->fullPowerMode.fmtArg = fmtArg;
    return;
}

void Gui::ShowSpellcardBonus(u32 spellcardScore) const
{
    this->impl->spellCardBonus.pos = ZunVec3(224.0f, 16.0f, 0.0f);
    this->impl->spellCardBonus.isShown = 1;
    this->impl->spellCardBonus.timer.InitializeForPopup();
    this->impl->spellCardBonus.fmtArg = spellcardScore;
    return;
}

ChainCallbackResult Gui::OnUpdate(Gui *gui)
{
    if (g_GameManager.isTimeStopped)
    {
        return CHAIN_CALLBACK_RESULT_CONTINUE;
    }
    gui->UpdateStageElements();
    gui->impl->RunMsg();
#ifdef __3DS__
    if (!g_GameManager.isInGameMenu)
    {
        const bool visible = gui->impl->msg.currentMsgIdx >= 0 && !gui->impl->finishedStage;
        CtrPlayfieldText::TickDialoguePanel(visible);
        CtrPlayfieldText::TickMusic(visible || CtrPlayfieldText::DialoguePanelOpacity() > 0);
    }
#endif
#ifdef __3DS__
    if (!g_GameManager.isInGameMenu)
    {
        CtrDecorations::UpdateDialogue(gui->impl->msg);
        const auto &face = gui->impl->msg.portraits[1];
        const int portrait = face.flags.isVisible ? face.activeSpriteIndex - ANM_SPRITE_FACE_STAGE_START : -1;
        CtrDecorations::UpdateBoss(gui->bossPresent, portrait);
    }
#endif
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}

ChainCallbackResult Gui::OnDraw(Gui *gui)
{
    char spellCardBonusStr[32];
    ZunVec3 stringPos;

    g_AnmManager->SetDepthFunc(DEPTH_FUNC_ALWAYS);
    if (gui->impl->finishedStage)
    {
#ifdef __3DS__
        g_AsciiManager.isGui = 1;
        const bool portResults = PortPresentation();
        const float lineHeight = portResults ? 16 * CtrPlayfieldText::Scale() : 16;
        stringPos.x = portResults ? CtrPlayfieldText::ResultsLeft() : GAME_REGION_LEFT + 42.0f;
#else
        const float lineHeight = 16;
        stringPos.x = GAME_REGION_LEFT + 42.0f;
#endif
        stringPos.y = GAME_REGION_TOP + 112.0f;
        stringPos.z = 0.0;
        g_AsciiManager.color = COLOR_SUNSHINEYELLOW;
        if (g_GameManager.currentStage < EXTRA_STAGE)
        {
            g_AsciiManager.AddFormatText(&stringPos, "Stage Clear\n\n");
        }
        else
        {
            g_AsciiManager.AddFormatText(&stringPos, "All Clear!\n\n");
        }

        stringPos.y += 2 * lineHeight;
        g_AsciiManager.color = COLOR_WHITE;
        g_AsciiManager.AddFormatText(&stringPos, "Stage * 1000 = %5d\n", g_GameManager.currentStage * 1000);

        stringPos.y += lineHeight;
        g_AsciiManager.color = COLOR_LAVENDER;
        g_AsciiManager.AddFormatText(&stringPos, "Power *  100 = %5d\n", g_GameManager.currentPower * 100);

        stringPos.y += lineHeight;
        g_AsciiManager.color = COLOR_LIGHTBLUE;
        g_AsciiManager.AddFormatText(&stringPos, "Graze *   10 = %5d\n", g_GameManager.grazeInStage * 10);

        stringPos.y += lineHeight;
        g_AsciiManager.color = COLOR_LIGHT_RED;
        g_AsciiManager.AddFormatText(&stringPos, "    * Point Item %3d\n", g_GameManager.pointItemsCollectedInStage);

        if (EXTRA_STAGE <= g_GameManager.currentStage)
        {
            stringPos.y += lineHeight;
            g_AsciiManager.color = COLOR_LIGHTYELLOW;
            g_AsciiManager.AddFormatText(&stringPos, "Player    = %8d\n", g_GameManager.livesRemaining * 3000000);
            stringPos.y += lineHeight;
            g_AsciiManager.AddFormatText(&stringPos, "Bomb      = %8d\n", g_GameManager.bombsRemaining * 1000000);
        }

        stringPos.y += 2 * lineHeight;
        switch (g_GameManager.difficulty)
        {
        case EASY:
            g_AsciiManager.color = COLOR_LIGHT_RED;
            g_AsciiManager.AddFormatText(&stringPos, "Easy Rank      * 0.5\n");
            break;
        case NORMAL:
            g_AsciiManager.color = COLOR_LIGHT_RED;
            g_AsciiManager.AddFormatText(&stringPos, "Normal Rank    * 1.0\n");
            break;
        case HARD:
            g_AsciiManager.color = COLOR_LIGHT_RED;
            g_AsciiManager.AddFormatText(&stringPos, "Hard Rank      * 1.2\n");
            break;
        case LUNATIC:
            g_AsciiManager.color = COLOR_LIGHT_RED;
            g_AsciiManager.AddFormatText(&stringPos, "Lunatic Rank   * 1.5\n");
            break;
        case EXTRA:
            g_AsciiManager.color = COLOR_LIGHT_RED;
            g_AsciiManager.AddFormatText(&stringPos, "Extra Rank     * 2.0\n");
            break;
        }

        stringPos.y += lineHeight;
        if (g_GameManager.difficulty < EXTRA && !g_GameManager.isInPracticeMode)
        {
            switch (g_Supervisor.defaultConfig.lifeCount)
            {
            case 3:
                g_AsciiManager.color = COLOR_LIGHT_RED;
                g_AsciiManager.AddFormatText(&stringPos, "Player Penalty * 0.5\n");
                stringPos.y += lineHeight;
                break;
            case 4:
                g_AsciiManager.color = COLOR_LIGHT_RED;
                g_AsciiManager.AddFormatText(&stringPos, "Player Penalty * 0.2\n");
                stringPos.y += lineHeight;
                break;
            }
        }
        g_AsciiManager.color = COLOR_WHITE;
        g_AsciiManager.AddFormatText(&stringPos, "Total     = %8d", gui->impl->stageScore);
        g_AsciiManager.color = COLOR_WHITE;
    }

#ifdef __3DS__
    g_AsciiManager.isGui = 0;
    // The port's panels and health rings use the full logical viewport. The PC draws the
    // dialogue and stage titles in the playfield viewport left by the stage.
    if (PortPresentation() || AlternateBossHud())
    {
        const auto previousViewport = g_Supervisor.viewport;
        g_Supervisor.viewport.x = CtrLayout::Original() ? GAME_REGION_LEFT : 0;
        g_Supervisor.viewport.y = CtrLayout::Original() ? GAME_REGION_TOP : 0;
        g_Supervisor.viewport.width = CtrLayout::Original() ? GAME_REGION_WIDTH : GAME_WINDOW_WIDTH;
        g_Supervisor.viewport.height = CtrLayout::Original() ? GAME_REGION_HEIGHT : GAME_WINDOW_HEIGHT;
        g_Supervisor.viewport.Set();
        CtrBossHealthBar::Draw();
        if (CtrLayout::Original())
        {
            g_Supervisor.viewport = previousViewport;
            g_Supervisor.viewport.Set();
        }
    }
#endif
    gui->impl->DrawDialogue();
    gui->DrawStageElements();
    gui->DrawGameScene();
    g_AsciiManager.isGui = 1;
#ifdef __3DS__
    const int bonusFadeOutFrame =
        std::max(gui->impl->bonusScore.isShown ? gui->impl->bonusScore.timer.current : 0,
                 gui->impl->spellCardBonus.isShown ? gui->impl->spellCardBonus.timer.current : 0);
    const bool portNotices = PortPresentation();
#endif
    if (gui->impl->bonusScore.isShown)
    {
        g_AsciiManager.color = COLOR_LIGHTYELLOW;
#ifdef __3DS__
        if (portNotices)
            CtrPlayfieldText::QueueBonus(gui->impl->bonusScore.pos, gui->impl->bonusScore.fmtArg,
                                         gui->impl->bonusScore.timer.current, bonusFadeOutFrame);
        else
#endif
            g_AsciiManager.AddFormatText(&gui->impl->bonusScore.pos, "BONUS %8d", gui->impl->bonusScore.fmtArg);
        g_AsciiManager.color = COLOR_WHITE;
    }
    if (gui->impl->fullPowerMode.isShown)
    {
        g_AsciiManager.color = COLOR_PALEBLUE;
#ifdef __3DS__
        if (portNotices)
            CtrPlayfieldText::QueueNotification(gui->impl->fullPowerMode.pos, "Full Power Mode!!",
                                                gui->impl->fullPowerMode.timer.current, 180);
        else
#endif
            g_AsciiManager.AddFormatText(&gui->impl->fullPowerMode.pos, "Full Power Mode!!",
                                         gui->impl->fullPowerMode.fmtArg);
        g_AsciiManager.color = COLOR_WHITE;
    }
    if (gui->impl->spellCardBonus.isShown)
    {
        g_AsciiManager.color = COLOR_RED;
#ifdef __3DS__
        // The port centres both rows at single scale; the PC doubles the bonus value.
        const f32 titleAdvance = portNotices ? 14.0f : 16.0f;
        const f32 valueAdvance = portNotices ? 14.0f : 32.0f;
        const f32 valueScale = portNotices ? 1.0f : 2.0f;
        const f32 rowSpacing = portNotices ? 16.0f * CtrPlayfieldText::Scale() + 8.0f : 16.0f;
#else
        const f32 titleAdvance = 16.0f;
        const f32 valueAdvance = 32.0f;
        const f32 valueScale = 2.0f;
        const f32 rowSpacing = 16.0f;
#endif

        gui->impl->spellCardBonus.pos.x =
            ((f32)GAME_REGION_WIDTH - (f32)std::strlen("Spell Card Bonus!") * titleAdvance) / 2.0f +
            (f32)GAME_REGION_LEFT;
        gui->impl->spellCardBonus.pos.y = GAME_REGION_TOP + 64.0f;
#ifdef __3DS__
        if (portNotices)
            CtrPlayfieldText::QueueNotification(gui->impl->spellCardBonus.pos, "Spell Card Bonus!",
                                                gui->impl->spellCardBonus.timer.current,
                                                CtrPlayfieldText::BonusDuration, bonusFadeOutFrame);
        else
#endif
            g_AsciiManager.AddFormatText(&gui->impl->spellCardBonus.pos, "Spell Card Bonus!");

        gui->impl->spellCardBonus.pos.y += rowSpacing;
        std::sprintf(spellCardBonusStr, "+%d", gui->impl->spellCardBonus.fmtArg);
        gui->impl->spellCardBonus.pos.x =
            ((f32)GAME_REGION_WIDTH - (f32)std::strlen(spellCardBonusStr) * valueAdvance) / 2.0f +
            (f32)GAME_REGION_LEFT;
        g_AsciiManager.scale.x = g_AsciiManager.scale.y = valueScale;
        g_AsciiManager.color = COLOR_LIGHT_RED;
#ifdef __3DS__
        if (portNotices)
            CtrPlayfieldText::QueueNotification(gui->impl->spellCardBonus.pos, spellCardBonusStr,
                                                gui->impl->spellCardBonus.timer.current,
                                                CtrPlayfieldText::BonusDuration, bonusFadeOutFrame);
        else
#endif
            g_AsciiManager.AddString(&gui->impl->spellCardBonus.pos, spellCardBonusStr);

        g_AsciiManager.scale.x = 1.0;
        g_AsciiManager.scale.y = 1.0;
        g_AsciiManager.color = COLOR_WHITE;
    }
    g_AsciiManager.isGui = 0;
    g_AnmManager->SetDepthFunc(DEPTH_FUNC_LEQUAL);
    return CHAIN_CALLBACK_RESULT_CONTINUE;
}

void Gui::ShowBombNamePortrait(u32 sprite, const char *bombName)
{
    u64 ticks[5];
    ticks[0] = svcGetSystemTick();
#ifdef __3DS__
    CtrDecorations::PlayerSpellcard(sprite);
#endif
    ticks[1] = svcGetSystemTick();
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->playerSpellcardPortrait, 0x4a1);
    g_AnmManager->SetActiveSprite(&this->impl->playerSpellcardPortrait, sprite);
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->bombSpellcardName, 0x706);
#ifdef __3DS__
    if (PortPresentation())
        TextHelper::Wrapped(&this->impl->bombSpellcardName, bombName, 0xf0f0ff, 0, 290, false, false, false, false,
                            TextHelper::FontRole::SpellTitle);
    else
#endif
        g_AnmManager->DrawVmTextFmt(&this->impl->bombSpellcardName, 0xf0f0ff, 0x0, "%s", bombName);
    ticks[2] = svcGetSystemTick();
    this->bombSpellcardBarLength = SpellcardBarLength(bombName);
    ticks[3] = svcGetSystemTick();
    g_Supervisor.unk198 = 3;
    g_SoundPlayer.PlaySoundByIdx(SOUND_BOMB);
    ticks[4] = svcGetSystemTick();
    TempTiming("bomb decor/text/bar/sound", ticks, 5);
}

void Gui::ShowSpellcard(i32 spellcardSprite, const char *spellcardName)
{
    u64 ticks[6];
    ticks[0] = svcGetSystemTick();
#ifdef __3DS__
    CtrDecorations::BossSpellcard(spellcardSprite);
#endif
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->enemySpellcardPortrait, ANM_SCRIPT_FACE_ENEMY_SPELLCARD_PORTRAIT);
    g_AnmManager->SetActiveSprite(&this->impl->enemySpellcardPortrait, ANM_SPRITE_FACE_STAGE_START + spellcardSprite);
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->enemySpellcardName, ANM_SCRIPT_TEXT_ENEMY_SPELLCARD_NAME);
    ticks[1] = svcGetSystemTick();
#ifdef __3DS__
    if (PortPresentation())
    {
        const bool modernBossBar =
            CtrSettings::BossBar() == CtrSettings::BossBarStyle::Modern && CtrBossHealthBar::Available();
        TextHelper::Wrapped(&this->impl->enemySpellcardName, spellcardName, modernBossBar ? COLOR_WHITE : 0xfff0f0,
                            COLOR_RGB(COLOR_BLACK), 290, false, false, true, false, TextHelper::FontRole::SpellTitle);
    }
    else
#endif
        g_AnmManager->DrawStringFormat(&this->impl->enemySpellcardName, 0xfff0f0, COLOR_RGB(COLOR_BLACK), "%s",
                                       spellcardName);
    ticks[2] = svcGetSystemTick();
#ifdef __3DS__
    // The Bonus and History row goes below the rendered title, so it reads the title's height.
    CtrBossSpellHud::Begin();
    CtrClassicBossHud::BeginSpell();
#endif
    ticks[3] = svcGetSystemTick();
    this->blueSpellcardBarLength = SpellcardBarLength(spellcardName);
    ticks[4] = svcGetSystemTick();
    g_SoundPlayer.PlaySoundByIdx(SOUND_BOMB);
    ticks[5] = svcGetSystemTick();
    TempTiming("spell decor/text/hud/bar/sound", ticks, 6);
    return;
}

ZunResult Gui::ActualAddedCallback()
{
    i32 idx;
    const bool freshRun = g_Supervisor.curState != SUPERVISOR_STATE_GAMEMANAGER_REINIT || Practice::Retry::Restoring();

    if (freshRun)
    {
        memset(this->impl, 0, sizeof(GuiImpl));
#ifdef __3DS__
        // The text canvas layout and the frame sheets' variants depend on the screen mode.
        if (g_AnmManager->LoadAnm(ANM_FILE_TEXT, "data/text.anm", ANM_OFFSET_TEXT) != ZUN_SUCCESS ||
            g_AnmManager->LoadAnm(ANM_FILE_ASCII, "data/ascii.anm", ANM_OFFSET_ASCII) != ZUN_SUCCESS ||
            g_AnmManager->LoadAnm(ANM_FILE_ASCIIS, "data/asciis.anm", ANM_OFFSET_ASCIIS) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
#endif
        if (g_AnmManager->LoadAnm(ANM_FILE_FRONT, "data/front.anm", ANM_OFFSET_FRONT) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (g_AnmManager->LoadAnm(ANM_FILE_LOADING, "data/loading.anm", ANM_OFFSET_LOADING) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        // Keep the outgoing menu visible while the first stage loads.
        this->impl->loadingScreenSprite.activeSpriteIndex = -1;
        switch (g_GameManager.character)
        {
        case CHARA_REIMU:
            if (g_AnmManager->LoadAnm(ANM_FILE_FACE_CHARA_A, "data/face00a.anm", ANM_OFFSET_FACE_CHARA_A) !=
                ZUN_SUCCESS)
            {
                return ZUN_ERROR;
            }
            if (g_AnmManager->LoadAnm(ANM_FILE_FACE_CHARA_B, "data/face00b.anm", ANM_OFFSET_FACE_CHARA_B) !=
                ZUN_SUCCESS)
            {
                return ZUN_ERROR;
            }
            if (g_AnmManager->LoadAnm(ANM_FILE_FACE_CHARA_C, "data/face00c.anm", ANM_OFFSET_FACE_CHARA_C) !=
                ZUN_SUCCESS)
            {
                return ZUN_ERROR;
            }
            break;
        case CHARA_MARISA:
            if (g_AnmManager->LoadAnm(ANM_FILE_FACE_CHARA_A, "data/face01a.anm", ANM_OFFSET_FACE_CHARA_A) !=
                ZUN_SUCCESS)
            {
                return ZUN_ERROR;
            }
            if (g_AnmManager->LoadAnm(ANM_FILE_FACE_CHARA_B, "data/face01b.anm", ANM_OFFSET_FACE_CHARA_B) !=
                ZUN_SUCCESS)
            {
                return ZUN_ERROR;
            }
            if (g_AnmManager->LoadAnm(ANM_FILE_FACE_CHARA_C, "data/face01c.anm", ANM_OFFSET_FACE_CHARA_C) !=
                ZUN_SUCCESS)
            {
                return ZUN_ERROR;
            }
            break;
        }
    }
    else
    {
        g_AnmManager->SetAndExecuteScriptIdx(&this->impl->loadingScreenSprite, ANM_SCRIPT_LOADING_SHOW_LOADING_SCREEN);
        this->impl->loadingScreenSprite.pendingInterrupt = 1;
    }
    switch (g_GameManager.currentStage)
    {
    case 1:
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_A, "data/face03a.anm", ANM_OFFSET_FACE_STAGE_A) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_B, "data/face03b.anm", ANM_OFFSET_FACE_STAGE_B) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (this->LoadMsg("data/msg1.dat") != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 2:
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_A, "data/face05a.anm", ANM_OFFSET_FACE_STAGE_A) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (this->LoadMsg("data/msg2.dat") != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 3:
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_A, "data/face06a.anm", ANM_OFFSET_FACE_STAGE_A) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_B, "data/face06b.anm", ANM_OFFSET_FACE_STAGE_B) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (this->LoadMsg("data/msg3.dat") != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 4:
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_A, "data/face08a.anm", ANM_OFFSET_FACE_STAGE_A) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_B, "data/face08b.anm", ANM_OFFSET_FACE_STAGE_B) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (this->LoadMsg("data/msg4.dat") != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 5:
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_A, "data/face09a.anm", ANM_OFFSET_FACE_STAGE_A) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_B, "data/face09b.anm", ANM_OFFSET_FACE_STAGE_B) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (this->LoadMsg("data/msg5.dat") != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    case 6:
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_A, "data/face09b.anm", ANM_OFFSET_FACE_STAGE_A) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_B, "data/face10a.anm", ANM_OFFSET_FACE_STAGE_B) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_C, "data/face10b.anm", ANM_OFFSET_FACE_STAGE_C) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (this->LoadMsg("data/msg6.dat") != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    default:
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_A, "data/face08a.anm", ANM_OFFSET_FACE_STAGE_A) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_B, "data/face12a.anm", ANM_OFFSET_FACE_STAGE_B) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_C, "data/face12b.anm", ANM_OFFSET_FACE_STAGE_C) != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        if (this->LoadMsg("data/msg7.dat") != ZUN_SUCCESS)
        {
            return ZUN_ERROR;
        }
        break;
    }
#ifdef __3DS__
    this->PrefetchBossAnimations();
#endif
    if (freshRun)
    {
        for (idx = 0; idx < ARRAY_SIZE_SIGNED(this->impl->vms); idx++)
        {
            g_AnmManager->SetAndExecuteScriptIdx(&this->impl->vms[idx], ANM_SCRIPT_FRONT_START + idx);
        }
    }
    this->bossPresent = false;
#ifdef __3DS__
    CtrDecorations::BeginStage(g_GameManager.currentStage);
#endif
    this->impl->bossHealthBarState = 0;
    this->bossHealthBar1 = 0.0;
    this->bossHealthBar2 = 0.0;
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->playerSpellcardPortrait, ANM_SCRIPT_FACE_BOMB_PORTRAIT);
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->enemySpellcardPortrait, ANM_SCRIPT_FACE_ENEMY_SPELLCARD_PORTRAIT);
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->bombSpellcardName, ANM_SCRIPT_TEXT_BOMB_NAME);
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->enemySpellcardName, ANM_SCRIPT_TEXT_ENEMY_SPELLCARD_NAME);
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->bombSpellcardBackground, ANM_SCRIPT_FRONT_BOMB_NAME_BACKGROUND);
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->enemySpellcardBackground,
                                         ANM_SCRIPT_FRONT_ENEMY_SPELLCARD_BACKGROUND);
    this->impl->playerSpellcardPortrait.currentInstruction = NULL;
    this->impl->bombSpellcardName.currentInstruction = NULL;
    this->impl->enemySpellcardPortrait.currentInstruction = NULL;
    this->impl->enemySpellcardName.currentInstruction = NULL;
    this->impl->playerSpellcardPortrait.flags.isVisible = 0;
    this->impl->bombSpellcardName.flags.isVisible = 0;
    this->impl->enemySpellcardPortrait.flags.isVisible = 0;
    this->impl->enemySpellcardName.flags.isVisible = 0;
    this->impl->bombSpellcardName.fontWidth = 15;
    this->impl->bombSpellcardName.fontHeight = 15;
    this->impl->enemySpellcardName.fontWidth = 15;
    this->impl->enemySpellcardName.fontHeight = 15;
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->stageNameSprite, ANM_SCRIPT_TEXT_STAGE_NAME);
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->songNameSprite, ANM_SCRIPT_TEXT_SONG_NAME);
#ifdef __3DS__
    CtrPlayfieldText::CueMusic();
#endif
#ifdef __3DS__
    if (PortPresentation())
        TextHelper::StageCaption(&this->impl->stageNameSprite, g_Stage.stdData->stageName, COLOR_RGB(COLOR_LIGHTCYAN),
                                 COLOR_RGB(COLOR_BLACK));
    else
#endif
        g_AnmManager->DrawStringFormat2(&this->impl->stageNameSprite, COLOR_RGB(COLOR_LIGHTCYAN),
                                        COLOR_RGB(COLOR_BLACK), "%s", g_Stage.stdData->stageName);
    this->impl->songNameSprite.fontWidth = 16;
    this->impl->songNameSprite.fontHeight = 16;
    this->impl->WriteSongTitle(0);
    this->impl->msg.currentMsgIdx = 0xffffffff;
#ifdef __3DS__
    CtrPlayfieldText::ResetDialoguePanel();
#endif
    this->impl->finishedStage = 0;
    this->impl->bonusScore.isShown = 0;
    this->impl->fullPowerMode.isShown = 0;
    this->impl->spellCardBonus.isShown = 0;
    this->flags.flag0 = 2;
    this->flags.flag1 = 2;
    this->flags.flag3 = 2;
    this->flags.flag4 = 2;
    this->flags.flag2 = 2;
    return ZUN_SUCCESS;
}

ZunResult Gui::LoadMsg(const char *path) const
{
#ifdef __3DS__
    TouhouCtr::Log::Memory("stage %d: dialogue loading", g_GameManager.currentStage);
#endif

    i32 idx;

    this->FreeMsgFile();
    const auto loadedMessage = FileSystem::ReadFile(path, 0);
    this->impl->msg.msgFile = (MsgRawHeader *)loadedMessage.data;
    if (this->impl->msg.msgFile == NULL)
    {
        g_GameErrorContext.Log(TH_ERR_GUI_MSG_FILE_CORRUPTED, path);
        return ZUN_ERROR;
    }
    this->impl->msg.currentMsgIdx = 0xffffffff;
    this->impl->msg.currentInstr = NULL;
#ifdef __3DS__
    const u32 fileSize = loadedMessage.size;
    impl->msg.hasCorrectedWaits = false;
    auto *base = (const u8 *)impl->msg.msgFile;
    for (int script = 0; script < impl->msg.msgFile->numInstrs; script++)
    {
        u32 offset = impl->msg.msgFile->instrsOffsets[script];
        const u32 end =
            script + 1 < impl->msg.msgFile->numInstrs ? (u32)impl->msg.msgFile->instrsOffsets[script + 1] : fileSize;
        while (offset + 4 <= end)
        {
            auto *instruction = (const MsgRawInstr *)(base + offset);
            if (offset + 4 + instruction->argSize > end)
                break;
            if (instruction->opcode == MSG_OPCODE_RESETWAIT)
                impl->msg.hasCorrectedWaits = true;
            if ((instruction->opcode == MSG_OPCODE_TEXTDIALOGUE || instruction->opcode == MSG_OPCODE_TEXTINTRO) &&
                instruction->argSize > 4 && std::memchr(instruction->args.text.text, 0, instruction->argSize - 4))
                TextHelper::Precache(instruction->args.text.text, 15);
            offset += 4 + instruction->argSize;
        }
    }
    if (CtrSettings::RequiresCorrectedDialogueAsset() && !impl->msg.hasCorrectedWaits)
    {
        g_GameErrorContext.Log("This replay requires updated English dialogue assets.\n");
        FreeMsgFile();
        return ZUN_ERROR;
    }
#endif

    this->impl->msg.instrs =
        (const MsgRawInstr **)std::malloc(sizeof(MsgRawInstr **) * this->impl->msg.msgFile->numInstrs);

    if (!impl->msg.instrs)
    {
        g_GameErrorContext.Log("Dialogue allocation failed\n");
        FreeMsgFile();
        return ZUN_ERROR;
    }
    for (idx = 0; idx < this->impl->msg.msgFile->numInstrs; idx++)
    {
        this->impl->msg.instrs[idx] =
            (MsgRawInstr *)(((u8 *)+this->impl->msg.msgFile) + this->impl->msg.msgFile->instrsOffsets[idx]);
    }
#ifdef __3DS__
    TouhouCtr::Log::Memory("stage %d: dialogue ready", g_GameManager.currentStage);
#endif
    return ZUN_SUCCESS;
}

void Gui::FreeMsgFile() const
{
#ifdef __3DS__
    CtrDialogue::Reset();
#endif
    std::free((void *)this->impl->msg.msgFile);
    this->impl->msg.msgFile = NULL;

    std::free(this->impl->msg.instrs);
    this->impl->msg.instrs = NULL;
}

void Gui::MsgRead(i32 msgIdx) const
{
    this->impl->MsgRead(msgIdx);
    g_Supervisor.unk198 = 3;
    return;
}

void GuiImpl::MsgRead(i32 msgIdx)
{
    const MsgRawHeader *msgFile;
    const MsgRawInstr **msgInstrs;

    if (this->msg.msgFile->numInstrs <= msgIdx)
    {
        return;
    }
    msgFile = this->msg.msgFile;
    msgInstrs = this->msg.instrs;
    std::memset(&this->msg, 0, sizeof(GuiMsgVm));
    this->msg.currentMsgIdx = msgIdx;
#ifdef __3DS__
    CtrDecorations::BeginDialogue();
    CtrDialogue::Reset();
#endif
    this->msg.msgFile = msgFile;
    this->msg.instrs = msgInstrs;
    this->msg.currentInstr = this->msg.instrs[msgIdx];
    for (auto &line : this->msg.dialogueLines)
        line.anmFileIndex = -1;
    this->msg.fontSize = 15;
    this->msg.textColorsA[0] = COLOR_RGB(COLOR_GUI_1);
    this->msg.textColorsA[1] = COLOR_RGB(COLOR_GUI_2);
    this->msg.textColorsB[0] = 0;
    this->msg.textColorsB[1] = 0;
    this->msg.dialogueSkippable = 1;
    g_Gui.PrepareBossAnimations(msgIdx);
    return;
}

void Gui::PrepareBossAnimations(i32 msgIdx) const
{
    if (g_GameManager.currentStage == 6 && (msgIdx == 0 || msgIdx == 10))
    {
        g_AnmManager->LoadAnm(ANM_FILE_EFFECTS, "data/eff06.anm", ANM_OFFSET_EFFECTS);
    }
    else if (g_GameManager.currentStage == 7 && (msgIdx == 0 || msgIdx == 10))
    {
        g_AnmManager->LoadAnm(ANM_FILE_EFFECTS, "data/eff07.anm", ANM_OFFSET_EFFECTS);
        g_AnmManager->LoadAnm(ANM_FILE_FACE_STAGE_A, "data/face12c.anm", ANM_OFFSET_FACE_STAGE_A);
    }
}

#ifdef __3DS__
// Reads the files PrepareBossAnimations swaps in while the stage is loading.
void Gui::PrefetchBossAnimations() const
{
    if (g_GameManager.currentStage == 6)
    {
        g_AnmManager->PrefetchAnm("data/eff06.anm");
    }
    else if (g_GameManager.currentStage == 7)
    {
        g_AnmManager->PrefetchAnm("data/eff07.anm");
        g_AnmManager->PrefetchAnm("data/face12c.anm");
    }
}
#endif

#ifdef __3DS__
void Gui::HideStageTitle() const
{
    this->impl->stageNameSprite.flags.isVisible = 0;
    this->impl->stageNameSprite.currentInstruction = NULL;
    this->impl->songNameSprite.flags.isVisible = 0;
    this->impl->songNameSprite.currentInstruction = NULL;
}

void Gui::ShowSongTitle(i32 song) const
{
    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->songNameSprite, 0x701);
    CtrPlayfieldText::CueMusic();
    this->impl->songNameSprite.fontWidth = 16;
    this->impl->songNameSprite.fontHeight = 16;
    this->impl->WriteSongTitle(song);
}
#endif

void GuiImpl::WriteSongTitle(i32 song)
{
#ifdef __3DS__
    if (PortPresentation())
    {
        char songTitle[512];
        std::snprintf(songTitle, sizeof(songTitle), TH_SONG_NAME, g_Stage.stdData->songNames[song]);
        TextHelper::Wrapped(&this->songNameSprite, songTitle, COLOR_RGB(COLOR_LIGHTCYAN), COLOR_RGB(COLOR_BLACK), 280,
                            true, false, false, false, TextHelper::FontRole::MusicTitle);
        return;
    }
#endif
    g_AnmManager->DrawStringFormat(&this->songNameSprite, COLOR_RGB(COLOR_LIGHTCYAN), COLOR_RGB(COLOR_BLACK),
                                   TH_SONG_NAME, g_Stage.stdData->songNames[song]);
}

ZunResult GuiImpl::RunMsg()
{
    const MsgRawInstrArgs *args;

    if (this->msg.currentMsgIdx < 0)
    {
        return ZUN_ERROR;
    }
    if (this->msg.ignoreWaitCounter > 0)
    {
        this->msg.ignoreWaitCounter--;
    }
    if (this->msg.dialogueSkippable && IS_PRESSED(TH_BUTTON_SKIP))
    {
        this->msg.timer.SetCurrent(this->msg.currentInstr->time);
    }
    while ((i32)(this->msg.timer.current >= this->msg.currentInstr->time))
    {
        switch (this->msg.currentInstr->opcode)
        {
        case MSG_OPCODE_MSGDELETE:
            this->msg.currentMsgIdx = 0xffffffff;
#ifdef __3DS__
            CtrDialogue::Reset();
#endif
            return ZUN_ERROR;
        case MSG_OPCODE_PORTRAITANMSCRIPT:
            args = &this->msg.currentInstr->args;
            g_AnmManager->SetAndExecuteScriptIdx(
                &this->msg.portraits[args->portraitAnmScript.portraitIdx],
                args->portraitAnmScript.anmScriptIdx +
                    (args->portraitAnmScript.portraitIdx == 0 ? ANM_SCRIPT_FACE_START : ANM_SCRIPT_FACE_START + 2));
            break;
        case MSG_OPCODE_PORTRAITANMSPRITE:
            args = &this->msg.currentInstr->args;
            g_AnmManager->SetActiveSprite(
                &this->msg.portraits[args->portraitAnmScript.portraitIdx],
                args->portraitAnmScript.anmScriptIdx +
                    (args->portraitAnmScript.portraitIdx == 0 ? ANM_SCRIPT_FACE_START : ANM_SCRIPT_FACE_START + 8));
            break;
        case MSG_OPCODE_TEXTDIALOGUE:
            args = &this->msg.currentInstr->args;
#ifdef __3DS__
            if (PortPresentation())
                CtrDialogue::StartLine(args->text.textLine, args->text.text, this->msg.fontSize);
            if (args->text.textLine == 0)
                CtrDecorations::DialogueSpeaker(args->text.textColor);
#endif
            if (args->text.textLine < 0 || args->text.textLine >= int(std::size(this->msg.dialogueLines)))
                break;
            if (args->text.textLine == 0)
            {
                for (size_t i = 1; i < std::size(this->msg.dialogueLines); i++)
                    this->msg.dialogueLines[i].flags.isVisible = 0;
            }
            g_AnmManager->SetAndExecuteScriptIdx(&this->msg.dialogueLines[args->text.textLine],
                                                 0x702 + std::min<int>(args->text.textLine, 1));
#ifdef __3DS__
            if (args->text.textLine == 2)
                CtrDialogue::BindOverflow(this->msg.dialogueLines[2]);
#endif
            this->msg.dialogueLines[args->text.textLine].fontWidth =
                this->msg.dialogueLines[args->text.textLine].fontHeight = this->msg.fontSize;
#ifdef __3DS__
            if (PortPresentation())
            {
                TextHelper::DialogueLine(&this->msg.dialogueLines[args->text.textLine], args->text.text,
                                         this->msg.textColorsA[args->text.textColor],
                                         this->msg.textColorsB[args->text.textColor]);
                // Typewriter reveal replaces the whole-line fade.
                this->msg.dialogueLines[args->text.textLine].alphaInterpEndTime = 0;
                this->msg.dialogueLines[args->text.textLine].color =
                    COLOR_SET_ALPHA2(this->msg.dialogueLines[args->text.textLine].color, 255);
            }
            else
#endif
                g_AnmManager->DrawVmTextFmt(&this->msg.dialogueLines[args->text.textLine],
                                            this->msg.textColorsA[args->text.textColor],
                                            this->msg.textColorsB[args->text.textColor], "%s", args->text.text);
            this->msg.framesElapsedDuringPause = 0;
            break;
        case MSG_OPCODE_WAIT:
            if (!this->msg.dialogueSkippable || !IS_PRESSED(TH_BUTTON_SKIP))
            {
                if (!WAS_PRESSED(TH_BUTTON_SHOOT) || this->msg.framesElapsedDuringPause < 8)
                {
                    if (this->msg.framesElapsedDuringPause >= this->msg.currentInstr->args.wait)
                        break;
                    ++this->msg.framesElapsedDuringPause;
                    goto SKIP_TIME_INCREMENT;
                }
            }
            break;
        case MSG_OPCODE_ANMINTERRUPT:
            args = &this->msg.currentInstr->args;
            if (args->anmInterrupt.unk1 < 2)
            {
                this->msg.portraits[args->anmInterrupt.unk1].pendingInterrupt = args->anmInterrupt.unk2;
#ifdef __3DS__
                CtrDecorations::PortraitInterrupt(args->anmInterrupt.unk1, args->anmInterrupt.unk2);
#endif
            }
            else
            {
                this->msg.dialogueLines[args->anmInterrupt.unk1 - 2].pendingInterrupt = args->anmInterrupt.unk2;
#ifdef __3DS__
                if (args->anmInterrupt.unk1 == 3)
                    this->msg.dialogueLines[2].pendingInterrupt = args->anmInterrupt.unk2;
#endif
            }
            break;
        case MSG_OPCODE_ECLRESUME:
            this->msg.ignoreWaitCounter += 1;
            break;
        case MSG_OPCODE_MUSIC:
            g_AnmManager->SetAndExecuteScriptIdx(&this->songNameSprite, 0x701);
#ifdef __3DS__
            CtrPlayfieldText::CueMusic();
#endif
            this->songNameSprite.fontWidth = 16;
            this->songNameSprite.fontHeight = 16;
            this->WriteSongTitle(this->msg.currentInstr->args.music);
            g_Supervisor.PlayAudio(g_Stage.stdData->songPaths[this->msg.currentInstr->args.music]);
            break;
        case MSG_OPCODE_TEXTINTRO:
            args = &this->msg.currentInstr->args;
            g_AnmManager->SetAndExecuteScriptIdx(&this->msg.introLines[args->text.textLine],
                                                 args->text.textLine + 0x704);
            g_AnmManager->DrawStringFormat(&this->msg.introLines[args->text.textLine],
                                           this->msg.textColorsA[args->text.textColor],
                                           this->msg.textColorsB[args->text.textColor], "%s", args->text.text);
            this->msg.framesElapsedDuringPause = 0;
            break;
        case MSG_OPCODE_STAGERESULTS:
#ifdef __3DS__
            CtrDialogue::Reset();
            CtrDecorations::EndDialogue();
            if (Practice::Current().Custom() && g_GameManager.isInPracticeMode && !g_GameManager.isInReplay)
            {
                Practice::Th06Run::StageEnded();
                goto SKIP_TIME_INCREMENT;
            }
#endif
            this->finishedStage = 1;
            if (g_GameManager.currentStage < 6)
            {
                g_AnmManager->SetAndExecuteScriptIdx(&this->loadingScreenSprite,
                                                     ANM_SCRIPT_LOADING_SHOW_LOADING_SCREEN);
            }
            else
            {
                g_GameManager.extraLives = 0xff;
            }
            break;
        case MSG_OPCODE_MSGHALT:
            goto SKIP_TIME_INCREMENT;
        case MSG_OPCODE_MUSICFADEOUT:
            g_Supervisor.FadeOutMusic(4.0);
            break;
        case MSG_OPCODE_STAGEEND:
#ifdef __3DS__
            if (Practice::Current().Custom() && g_GameManager.isInPracticeMode && !g_GameManager.isInReplay)
            {
                Practice::Th06Run::StageEnded();
                goto SKIP_TIME_INCREMENT;
            }
#endif
            g_GameManager.guiScore = g_GameManager.score;
            if (g_GameManager.isInPracticeMode)
            {
                g_GameManager.guiScore = g_GameManager.score;
                g_Supervisor.curState = SUPERVISOR_STATE_RESULTSCREEN_FROMGAME;
                goto SKIP_TIME_INCREMENT;
            }
            if (g_GameManager.currentStage < 5 || (g_GameManager.difficulty != EASY && g_GameManager.currentStage == 5))
            {
                g_Supervisor.curState = SUPERVISOR_STATE_GAMEMANAGER_REINIT;
            }
            else if (!g_GameManager.isInReplay)
            {
                if (g_GameManager.difficulty == EXTRA)
                {
                    g_GameManager.isGameCompleted = 1;
                    g_GameManager.guiScore = g_GameManager.score;
                    g_Supervisor.curState = SUPERVISOR_STATE_RESULTSCREEN_FROMGAME;
                    goto SKIP_TIME_INCREMENT;
                }
                else
                {
                    g_Supervisor.curState = SUPERVISOR_STATE_ENDING;
                }
            }
            else
            {
                g_Supervisor.curState = SUPERVISOR_STATE_MAINMENU_REPLAY;
            }
            goto SKIP_TIME_INCREMENT;
        case MSG_OPCODE_RESETWAIT:
#ifdef __3DS__
            if (CtrSettings::CorrectedDialogueWait())
#endif
                this->msg.framesElapsedDuringPause = 0;
            break;
        case MSG_OPCODE_WAITSKIPPABLE:
            this->msg.dialogueSkippable = this->msg.currentInstr->args.dialogueSkippable;
            break;
        }
        this->msg.currentInstr =
            (MsgRawInstr *)(((u8 *)&this->msg.currentInstr->args) + this->msg.currentInstr->argSize);
    }
    this->msg.timer.NextTick();
SKIP_TIME_INCREMENT:
#ifdef __3DS__
    if (this->msg.dialogueSkippable && IS_PRESSED(TH_BUTTON_SKIP))
        CtrDialogue::Finish();
    else
        CtrDialogue::Tick();
#endif
    g_AnmManager->ExecuteScript(&this->msg.portraits[0]);
    g_AnmManager->ExecuteScript(&this->msg.portraits[1]);
    for (auto &line : this->msg.dialogueLines)
        g_AnmManager->ExecuteScript(&line);
    g_AnmManager->ExecuteScript(&this->msg.introLines[0]);
    g_AnmManager->ExecuteScript(&this->msg.introLines[1]);
    if ((i32)(this->msg.timer.current < 60) && this->msg.dialogueSkippable && IS_PRESSED(TH_BUTTON_SKIP))
    {
        this->msg.timer.SetCurrent(60);
    }
    return ZUN_SUCCESS;
}

ZunResult GuiImpl::DrawDialogue() const
{
    f32 dialogueBoxHeight;

#ifdef __3DS__
    // English dialogue can wrap to a third line; the PC box grows one row while it shows.
    const bool thirdLine = this->msg.dialogueLines[2].flags.isVisible;
    const f32 fullBoxHeight = thirdLine ? 48.0f + DialogueLineSpacing : 48.0f;
#else
    const f32 fullBoxHeight = 48.0f;
#endif
#ifdef __3DS__
    const bool port = PortPresentation();
    const float panelOpacity = CtrPlayfieldText::DialoguePanelOpacity();
    if (port)
    {
        if (panelOpacity <= 0 || this->finishedStage)
            return ZUN_SUCCESS;
        dialogueBoxHeight = 48;
    }
    else
#endif
    {
        if (this->msg.currentMsgIdx < 0)
        {
            return ZUN_ERROR;
        }
        if (g_GameManager.currentStage == 6 && (this->msg.currentMsgIdx == 1 || this->msg.currentMsgIdx == 11))
        {
            return ZUN_SUCCESS;
        }
        if ((i32)(this->msg.timer.current < 60))
        {
            dialogueBoxHeight = this->msg.timer.AsFramesFloat() * fullBoxHeight / 60.0f;
        }
        else
        {
            dialogueBoxHeight = fullBoxHeight;
        }
    }
    VertexDiffuseXyzrhw vertices[4];

    vertices[0].position =
        ZunVec4(g_GameManager.arcadeRegionTopLeftPos.x + (g_GameManager.arcadeRegionSize.x - 256.0f) / 2.0f - 16.0f,
                384.0f, 0.0f, 1.0f);

    vertices[1].position = ZunVec4(g_GameManager.arcadeRegionTopLeftPos.x +
                                       (g_GameManager.arcadeRegionSize.x - 256.0f) / 2.0f + 256.0f + 16.0f,
                                   384.0f, 0.0f, 1.0f),

    vertices[2].position =
        ZunVec4(g_GameManager.arcadeRegionTopLeftPos.x + (g_GameManager.arcadeRegionSize.x - 256.0f) / 2.0f - 16.0f,
                384.0f + dialogueBoxHeight, 0.0f, 1.0f),

    vertices[3].position = ZunVec4(g_GameManager.arcadeRegionTopLeftPos.x +
                                       (g_GameManager.arcadeRegionSize.x - 256.0f) / 2.0f + 256.0f + 16.0f,
                                   384.0f + dialogueBoxHeight, 0.0f, 1.0f);

    vertices[0].diffuse = vertices[1].diffuse = ColorData(0xd0000000);
    vertices[2].diffuse = vertices[3].diffuse = ColorData(0x90000000);
#ifdef __3DS__
    if (port)
    {
        // Match the side cards and keep the panel open across dialogue lines.
        const float top = CtrPlayfieldText::DialogueTop();
        vertices[0].position = ZunVec4(32, top, 0, 1);
        vertices[1].position = ZunVec4(416, top, 0, 1);
        vertices[2].position = ZunVec4(32, 464, 0, 1);
        vertices[3].position = ZunVec4(416, 464, 0, 1);
        vertices[0].diffuse = vertices[1].diffuse = ColorData(unsigned(208 * panelOpacity) << 24);
        vertices[2].diffuse = vertices[3].diffuse = ColorData(unsigned(144 * panelOpacity) << 24);
    }
    // Top Only shows the dialogue portraits beside the playfield instead.
    if (!CtrLayout::Single())
#endif
    {
        g_AnmManager->DrawNoRotation(&this->msg.portraits[0]);
        g_AnmManager->DrawNoRotation(&this->msg.portraits[1]);
    }

    // Reset additive blending before drawing black panels.
    AnmVm panelState{};
    panelState.flags.blendMode = AnmVmBlendMode_InvSrcAlpha;
    panelState.flags.zWriteDisable = 1;
    g_AnmManager->SetRenderStateForVm(&panelState);
    g_AnmManager->SetColorOp(COMPONENT_ALPHA, COLOR_OP_REPLACE);
    g_AnmManager->SetColorOp(COMPONENT_RGB, COLOR_OP_REPLACE);

    g_AnmManager->SetDepthMask(false);

    g_AnmManager->FlushVertexBuffer();
    g_AnmManager->SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);

    g_AnmManager->SetVertexAttributes(VERTEX_ATTR_DIFFUSE);
    g_AnmManager->SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(*vertices), &vertices[0].position);
    g_AnmManager->SetAttributePointer(VERTEX_ARRAY_DIFFUSE, sizeof(*vertices), &vertices[0].diffuse);

    g_AnmManager->BackendDrawCall();

    g_AnmManager->SetCurrentBlendMode(0xff);

    g_AnmManager->SetColorOp(COMPONENT_ALPHA, COLOR_OP_MODULATE);
    g_AnmManager->SetColorOp(COMPONENT_RGB, COLOR_OP_MODULATE);

#ifdef __3DS__
    if (port)
    {
        if (this->msg.currentMsgIdx >= 0)
            CtrPlayfieldText::DrawDialogue(this->msg.dialogueLines);
        if (!CtrLayout::Single())
        {
            CtrPlayfieldText::Draw(this->msg.introLines[0]);
            CtrPlayfieldText::Draw(this->msg.introLines[1]);
        }
        return ZUN_SUCCESS;
    }
#endif
    g_AnmManager->DrawNoRotation(&this->msg.dialogueLines[0]);
    g_AnmManager->DrawNoRotation(&this->msg.dialogueLines[1]);
#ifdef __3DS__
    if (thirdLine)
    {
        AnmVm line = this->msg.dialogueLines[2];
        line.pos.y = this->msg.dialogueLines[1].pos.y + DialogueLineSpacing;
        g_AnmManager->DrawNoRotation(&line);
    }
#endif
    g_AnmManager->DrawNoRotation(&this->msg.introLines[0]);
    g_AnmManager->DrawNoRotation(&this->msg.introLines[1]);
    return ZUN_SUCCESS;
}

bool Gui::MsgWait() const
{
    if (this->impl->msg.ignoreWaitCounter > 0)
    {
        return false;
    }
    return 0 <= this->impl->msg.currentMsgIdx;
}

bool Gui::HasCurrentMsgIdx() const
{
    return 0 <= this->impl->msg.currentMsgIdx;
}

void Gui::UpdateStageElements()
{
#ifdef __3DS__
    CtrBossHealthBar::Tick();
    CtrBossSpellHud::Tick();
    CtrClassicBossHud::Tick();
#endif
    i32 stageScore;
    i32 idx;

    for (idx = 0; idx < ARRAY_SIZE_SIGNED(this->impl->vms); idx++)
    {
        if (idx == 19 && this->impl->msg.currentMsgIdx < 0)
        {
            if (this->bossPresent)
            {
                if (!this->impl->bossHealthBarState)
                {
                    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->vms[idx], ANM_SCRIPT_FRONT_ENEMY_TEXT);
                    this->impl->bossHealthBarState = 1;
                    this->bossUIOpacity = 0;
                }
                else
                {
                    if (g_AnmManager->ExecuteScript(&this->impl->vms[idx]))
                    {
                        this->impl->bossHealthBarState = 2;
                    }
                    if (this->bossUIOpacity < 256 - 4)
                    {
                        this->bossUIOpacity += 4;
                    }
                    else
                    {
                        this->bossUIOpacity = 0xff;
                    }
                }
            }
            else if (this->impl->bossHealthBarState != 0)
            {
                if (this->impl->bossHealthBarState <= 2)
                {
                    g_AnmManager->SetAndExecuteScriptIdx(&this->impl->vms[idx], ANM_SCRIPT_FRONT_ENEMY_TEXT2);
                    this->impl->bossHealthBarState = 3;
                }
                if (this->bossUIOpacity > 0)
                {
                    this->bossUIOpacity -= 4;
                }
                else
                {
                    this->bossUIOpacity = 0;
                }
                if (g_AnmManager->ExecuteScript(&this->impl->vms[idx]))
                {
                    this->impl->bossHealthBarState = 0;
                    this->bossHealthBar2 = 0.0f;
                    this->bossUIOpacity = 0;
                }
            }
            if (2 <= this->impl->bossHealthBarState)
            {
                if (this->bossHealthBar1 > this->bossHealthBar2)
                {
                    this->bossHealthBar2 += 0.01f;
                    if (this->bossHealthBar1 < this->bossHealthBar2)
                    {
                        this->bossHealthBar2 = this->bossHealthBar1;
                    }
                }
                else if (this->bossHealthBar1 < this->bossHealthBar2)
                {
                    this->bossHealthBar2 -= 0.02f;
                    if (this->bossHealthBar1 > this->bossHealthBar2)
                    {
                        this->bossHealthBar2 = this->bossHealthBar1;
                    }
                }
            }
        }
        else
        {
            g_AnmManager->ExecuteScript(&this->impl->vms[idx]);
        }
    }
    g_AnmManager->ExecuteScript(&this->impl->stageNameSprite);
    g_AnmManager->ExecuteScript(&this->impl->songNameSprite);
    g_AnmManager->ExecuteScript(&this->impl->playerSpellcardPortrait);
    g_AnmManager->ExecuteScript(&this->impl->bombSpellcardName);
    g_AnmManager->ExecuteScript(&this->impl->enemySpellcardPortrait);
    g_AnmManager->ExecuteScript(&this->impl->enemySpellcardName);
    if (0 <= this->impl->loadingScreenSprite.activeSpriteIndex &&
        g_AnmManager->ExecuteScript(&this->impl->loadingScreenSprite) != 0)
    {
        this->impl->loadingScreenSprite.activeSpriteIndex = -1;
    }
#ifdef __3DS__
    const bool portNotices = PortPresentation();
    // Overlapping bonus notices share their departure time.
    if (portNotices && this->impl->bonusScore.isShown && this->impl->spellCardBonus.isShown &&
        std::max(this->impl->bonusScore.timer.current, this->impl->spellCardBonus.timer.current) >=
            CtrPlayfieldText::BonusDuration)
    {
        this->impl->bonusScore.isShown = this->impl->spellCardBonus.isShown = 0;
    }
#endif
    if (this->impl->bonusScore.isShown)
    {
#ifdef __3DS__
        const i32 bonusDuration = portNotices ? CtrPlayfieldText::BonusDuration : 250;
        if (portNotices)
            this->impl->bonusScore.pos.x = 224;
        else
#else
        const i32 bonusDuration = 250;
#endif
        if ((i32)(this->impl->bonusScore.timer.current < 30))
        {
            this->impl->bonusScore.pos.x =
                (this->impl->bonusScore.timer.AsFramesFloat() * -312.0f / 30.0f) + (f32)GAME_REGION_RIGHT;
        }
        else
        {
            this->impl->bonusScore.pos.x = 104.0f;
        }
        if ((i32)(bonusDuration <= this->impl->bonusScore.timer.current))
        {
            this->impl->bonusScore.isShown = 0;
        }
        this->TickTimer(&this->impl->bonusScore.timer);
    }
    if (this->impl->fullPowerMode.isShown)
    {
        if ((i32)(this->impl->fullPowerMode.timer.current < 30))
        {
            this->impl->fullPowerMode.pos.x =
                (this->impl->fullPowerMode.timer.AsFramesFloat() * -312.0f / 30.0f) + (f32)GAME_REGION_RIGHT;
        }
        else
        {
            this->impl->fullPowerMode.pos.x = 104.0f;
        }
        if ((i32)(180 <= this->impl->fullPowerMode.timer.current))
        {
            this->impl->fullPowerMode.isShown = 0;
        }
        this->TickTimer(&this->impl->fullPowerMode.timer);
    }
    if (this->impl->spellCardBonus.isShown)
    {
#ifdef __3DS__
        const i32 spellBonusDuration = portNotices ? CtrPlayfieldText::BonusDuration : 280;
#else
        const i32 spellBonusDuration = 280;
#endif
        if ((i32)(spellBonusDuration <= this->impl->spellCardBonus.timer.current))
        {
            this->impl->spellCardBonus.isShown = 0;
        }
        this->TickTimer(&this->impl->spellCardBonus.timer);
    }
    if (this->impl->finishedStage == 1)
    {
        stageScore = 0;
        stageScore += g_GameManager.currentStage * 1000;
        stageScore += g_GameManager.grazeInStage * 10;
        stageScore += g_GameManager.currentPower * 100;
        stageScore *= g_GameManager.pointItemsCollectedInStage;
        if (6 <= g_GameManager.currentStage)
        {
            stageScore += g_GameManager.livesRemaining * 3000000;
            stageScore += g_GameManager.bombsRemaining * 1000000;
        }
        switch (g_GameManager.difficulty)
        {
        case EASY:
            stageScore /= 2;
            stageScore -= stageScore % 10;
            break;
        case HARD:
            stageScore = stageScore * 12 / 10;
            stageScore -= stageScore % 10;
            break;
        case LUNATIC:
            stageScore = stageScore * 15 / 10;
            stageScore -= stageScore % 10;
            break;
        case EXTRA:
            stageScore *= 2;
            stageScore -= stageScore % 10;
            break;
        }
        switch (g_Supervisor.defaultConfig.lifeCount)
        {
        case 3:
            stageScore = stageScore * 5 / 10;
            stageScore -= stageScore % 10;
            break;
        case 4:
            stageScore = stageScore * 2 / 10;
            stageScore -= stageScore % 10;
            break;
        }
        this->impl->stageScore = stageScore;
        g_GameManager.score += stageScore;
        this->impl->finishedStage += 1;
    }
    return;
}

static const ZunColor COLOR1 = 0xa0d0ff;
static const ZunColor COLOR2 = 0xa080ff;
static const ZunColor COLOR3 = 0xe080c0;
static const ZunColor COLOR4 = 0xff4040;

void Gui::DrawGameScene()
{
#ifdef __3DS__
    CtrGameplayLogo::Capture(this->impl->vms);
    if (CtrLayout::Original() && AlternateBossHud())
    {
        g_Supervisor.viewport.x = g_Supervisor.viewport.y = 0;
        g_Supervisor.viewport.width = GAME_WINDOW_WIDTH;
        g_Supervisor.viewport.height = GAME_WINDOW_HEIGHT;
        g_Supervisor.viewport.Set();
    }
#endif
    AnmVm *vm;
    i32 idx;
    f32 xPos;
    f32 yPos;

    if (this->impl->msg.currentMsgIdx < 0 && (this->bossPresent + this->impl->bossHealthBarState) > 0)
    {
#ifdef __3DS__
        const bool portBossHud = PortPresentation() || AlternateBossHud();
        if (!portBossHud || CtrSettings::BossBar() == CtrSettings::BossBarStyle::OG ||
            (CtrSettings::BossBar() == CtrSettings::BossBarStyle::Modern && !CtrBossHealthBar::Available()))
        {
#endif
            vm = &this->impl->vms[19];
            g_AnmManager->DrawNoRotation(vm);
            vm = &this->impl->vms[21];
            vm->flags.anchor = AnmVmAnchor_TopLeft;
            vm->scaleX = (this->bossHealthBar2 * 288.0f) / 14.0f;
            vm->pos.x = 96.0f;
            vm->pos.y = 24.0f;
            vm->pos.z = 0.0;
            g_AnmManager->DrawNoRotation(vm);
            ZunVec3 phasePosition(80.0f, 16.0f, 0.0f);
            g_AsciiManager.SetColor(this->bossUIOpacity << 24 | 0xffff80);
            g_AsciiManager.AddFormatText(&phasePosition, "%d", this->eclSetLives);
#ifdef __3DS__
        }
        if (portBossHud)
            CtrClassicBossHud::DrawBar();
#endif
        ZunVec3 textPos(384.0f, 16.0f, 0.0f);
        ZunColor bossLivesColor;
        if (this->spellcardSecondsRemaining >= 20)
        {
            bossLivesColor = COLOR1;
        }
        else if (this->spellcardSecondsRemaining >= 10)
        {
            bossLivesColor = COLOR2;
        }
        else if (this->spellcardSecondsRemaining >= 5)
        {
            bossLivesColor = COLOR3;
        }
        else
        {
            bossLivesColor = COLOR4;
        }

        g_AsciiManager.SetColor(this->bossUIOpacity << 24 | bossLivesColor);
        i32 cappedSpellcardSecondsRemaining =
            this->spellcardSecondsRemaining > 99 ? 99 : this->spellcardSecondsRemaining;
        if (cappedSpellcardSecondsRemaining < 10 &&
            this->lastSpellcardSecondsRemaining != this->spellcardSecondsRemaining)
        {
            g_SoundPlayer.PlaySoundByIdx(SOUND_1D);
        }
#ifdef __3DS__
        if (portBossHud)
            CtrPlayfieldText::QueueBossTimer(textPos, cappedSpellcardSecondsRemaining);
        else
#endif
            g_AsciiManager.AddFormatText(&textPos, "%.2d", cappedSpellcardSecondsRemaining);
        g_AsciiManager.color = COLOR_WHITE;
        this->lastSpellcardSecondsRemaining = this->spellcardSecondsRemaining;
    }
    g_Supervisor.viewport.x = 0;
    g_Supervisor.viewport.y = 0;
    g_Supervisor.viewport.width = GAME_WINDOW_WIDTH;
    g_Supervisor.viewport.height = GAME_WINDOW_HEIGHT;
    g_AnmManager->SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
    g_Supervisor.viewport.Set();

#ifdef __3DS__
    // Split mode crops the original HUD rows.
    if (!CtrLayout::Single())
    {
#endif
        vm = &this->impl->vms[6];
        if (((g_Supervisor.cfg.opts >> GCOS_DISPLAY_MINIMUM_GRAPHICS) & 1) == 0 &&
            (vm->currentInstruction != NULL || g_Supervisor.unk198 != 0 || g_Supervisor.RedrawWholeFrame()))
        {
            for (yPos = 0.0f; yPos < 464.0f; yPos += 32.0f)
            {
                vm->pos = ZunVec3(0.0f, yPos, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
            for (xPos = 416.0f; xPos < 624.0f; xPos += 32.0f)
            {
                for (yPos = 0.0f; yPos < 464.0f; yPos += 32.0f)
                {
                    vm->pos = ZunVec3(xPos, yPos, 0.49f);
                    g_AnmManager->DrawNoRotation(vm);
                }
            }
            vm = &this->impl->vms[7];
            for (xPos = 32.0f; xPos < 416.0f; xPos += 32.0f)
            {
                vm->pos = ZunVec3(xPos, 0.0f, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
            vm = &this->impl->vms[8];
            for (xPos = 32.0f; xPos < 416.0f; xPos += 32.0f)
            {
                vm->pos = ZunVec3(xPos, 464.0f, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
            g_AnmManager->Draw(&this->impl->vms[5]);
            g_AnmManager->Draw(&this->impl->vms[0]);
            g_AnmManager->Draw(&this->impl->vms[1]);
            g_AnmManager->Draw(&this->impl->vms[3]);
            g_AnmManager->Draw(&this->impl->vms[4]);
            g_AnmManager->Draw(&this->impl->vms[2]);
            g_AnmManager->DrawNoRotation(&this->impl->vms[9]);
            g_AnmManager->DrawNoRotation(&this->impl->vms[10]);
            g_AnmManager->DrawNoRotation(&this->impl->vms[11]);
            g_AnmManager->DrawNoRotation(&this->impl->vms[12]);
            g_AnmManager->DrawNoRotation(&this->impl->vms[13]);
            g_AnmManager->DrawNoRotation(&this->impl->vms[14]);
            g_AnmManager->DrawNoRotation(&this->impl->vms[15]);
            this->flags.flag0 = 2;
            this->flags.flag1 = 2;
            this->flags.flag3 = 2;
            this->flags.flag4 = 2;
            this->flags.flag2 = 2;
        }
        if ((g_Supervisor.cfg.opts >> GCOS_DISPLAY_MINIMUM_GRAPHICS & 1) == 0)
        {
            vm = &this->impl->vms[22];
            xPos = 496.0f;
            vm->pos = ZunVec3(xPos, 58.0f, 0.49f);
            g_AnmManager->DrawNoRotation(vm);
            vm->pos = ZunVec3(xPos, 82.0f, 0.49f);
            g_AnmManager->DrawNoRotation(vm);
            if (this->flags.flag0)
            {
                vm->pos = ZunVec3(xPos, 122.0f, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
            if (this->flags.flag1)
            {
                vm->pos = ZunVec3(xPos, 146.0f, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
            if (this->flags.flag2)
            {
                vm->pos = ZunVec3(xPos, 186.0f, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
            if (this->flags.flag3)
            {
                vm->pos = ZunVec3(xPos, 206.0f, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
            if (this->flags.flag4)
            {
                vm->pos = ZunVec3(xPos, 226.0f, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
            vm->pos = ZunVec3(488.0f, 464.0f, 0.49f);
            g_AnmManager->DrawNoRotation(vm);
            vm->pos = ZunVec3(0.0, 464.0f, 0.49f);
            g_AnmManager->DrawNoRotation(vm);
        }
        if (this->flags.flag0 || ((g_Supervisor.cfg.opts >> GCOS_DISPLAY_MINIMUM_GRAPHICS & 1) != 0))
        {
            vm = &this->impl->vms[16];
            for (idx = 0, xPos = 496.0f; idx < g_GameManager.livesRemaining; idx++, xPos += 16.0f)
            {
                vm->pos = ZunVec3(xPos, 122.0f, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
        }
        if (this->flags.flag1 || ((g_Supervisor.cfg.opts >> GCOS_DISPLAY_MINIMUM_GRAPHICS & 1) != 0))
        {
            vm = &this->impl->vms[17];
            for (idx = 0, xPos = 496.0f; idx < g_GameManager.bombsRemaining; idx++, xPos += 16.0f)
            {
                vm->pos = ZunVec3(xPos, 146.0f, 0.49f);
                g_AnmManager->DrawNoRotation(vm);
            }
        }
        if (this->flags.flag2 || ((g_Supervisor.cfg.opts >> GCOS_DISPLAY_MINIMUM_GRAPHICS & 1) != 0))
        {
            VertexDiffuseXyzrhw vertices[4];
            if (g_GameManager.currentPower > 0)
            {
                g_AnmManager->FlushVertexBuffer();

                vertices[0].position = ZunVec4(496.0f, 186.0f, 0.1f, 1.0f);
                vertices[1].position = ZunVec4(g_GameManager.currentPower + 496 + 0.0f, 186.0f, 0.1f, 1.0f);
                vertices[2].position = ZunVec4(496.0f, 202.0f, 0.1f, 1.0f);
                vertices[3].position = ZunVec4(g_GameManager.currentPower + 496 + 0.0f, 202.0f, 0.1f, 1.0f);

                vertices[0].diffuse = vertices[2].diffuse = ColorData(0xe0e0e0ff);
                vertices[1].diffuse = vertices[3].diffuse = ColorData(0x80e0e0ff);

                g_AnmManager->SetColorOp(COMPONENT_ALPHA, COLOR_OP_REPLACE);
                g_AnmManager->SetColorOp(COMPONENT_RGB, COLOR_OP_REPLACE);

                g_AnmManager->SetDepthMask(false);
                g_AnmManager->SetDepthFunc(DEPTH_FUNC_ALWAYS);

                g_AnmManager->SetProjectionMode(PROJECTION_MODE_ORTHOGRAPHIC);

                g_AnmManager->SetVertexAttributes(VERTEX_ATTR_DIFFUSE);
                g_AnmManager->SetAttributePointer(VERTEX_ARRAY_POSITION, sizeof(*vertices), &vertices[0].position);
                g_AnmManager->SetAttributePointer(VERTEX_ARRAY_DIFFUSE, sizeof(*vertices), &vertices[0].diffuse);

                g_AnmManager->BackendDrawCall();

                g_AnmManager->SetCurrentBlendMode(0xff);

                g_AnmManager->SetColorOp(COMPONENT_ALPHA, COLOR_OP_MODULATE);
                g_AnmManager->SetColorOp(COMPONENT_RGB, COLOR_OP_MODULATE);

                if (128 <= g_GameManager.currentPower)
                {
                    vm = &this->impl->vms[18];
                    vm->pos = ZunVec3(496.0f, 186.0f, 0.0f);
                    g_AnmManager->DrawNoRotation(vm);
                }
            }
            if (g_GameManager.currentPower < 128)
            {
                ZunVec3 formatTextPos = ZunVec3(496.0f, 186.0f, 0.0f);

                g_AsciiManager.AddFormatText(&formatTextPos, "%d", g_GameManager.currentPower);
            }
        }
        {
            ZunVec3 elemPos(496.0f, 82.0f, 0.0f);
            g_AsciiManager.AddFormatText(&elemPos, "%.9d", g_GameManager.guiScore);
            elemPos = ZunVec3(496.0f, 58.0f, 0.0f);
            g_AsciiManager.AddFormatText(&elemPos, "%.9d", g_GameManager.highScore);
            if (this->flags.flag3 || ((g_Supervisor.cfg.opts >> 4 & 1) != 0))
            {
                elemPos = ZunVec3(496.0f, 206.0f, 0.0f);
                g_AsciiManager.AddFormatText(&elemPos, "%d", g_GameManager.grazeInStage);
            }
            if (this->flags.flag4 || ((g_Supervisor.cfg.opts >> 4 & 1) != 0))
            {
                elemPos = ZunVec3(496.0f, 226.0f, 0.0f);
                g_AsciiManager.AddFormatText(&elemPos, "%d", g_GameManager.pointItemsCollectedInStage);
            }
        }
#ifdef __3DS__
    }
#endif
    if (this->flags.flag0)
    {
        this->flags.flag0--;
    }
    if (this->flags.flag2)
    {
        this->flags.flag2--;
    }
    if (this->flags.flag1)
    {
        this->flags.flag1--;
    }
    if (this->flags.flag3)
    {
        this->flags.flag3--;
    }
    if (this->flags.flag4)
    {
        this->flags.flag4--;
    }
    return;
}

void Gui::DrawStageElements() const
{
#ifdef __3DS__
    const bool port = PortPresentation();
    const bool bossHud = port || AlternateBossHud();
    // The port draws its titles in absolute GUI coordinates; the PC draws them in the playfield viewport.
    if (port)
    {
        g_Supervisor.viewport.x = g_Supervisor.viewport.y = 0;
        g_Supervisor.viewport.width = GAME_WINDOW_WIDTH;
        g_Supervisor.viewport.height = GAME_WINDOW_HEIGHT;
        g_Supervisor.viewport.Set();
    }
#endif
    ZunVec3 stageTextPos;
    ZunColor stageTextColor;
    ZunColor demoTextColor;

    if (this->impl->stageNameSprite.flags.isVisible)
    {

        stageTextPos.x = 168.0f;
        stageTextPos.y = 198.0f;
        stageTextPos.z = 0.0f;
        if (!g_GameManager.demoMode)
        {
#ifdef __3DS__
            if (port)
                CtrPlayfieldText::DrawStageTitle(this->impl->stageNameSprite, g_GameManager.currentStage);
            else
#endif
            {
                g_AnmManager->Draw2(&this->impl->stageNameSprite);
                stageTextColor = COLOR_COMBINE_ALPHA(COLOR_SUNSHINEYELLOW, this->impl->stageNameSprite.color);
                g_AsciiManager.color = stageTextColor;

                char stageLabel[16];
                if (g_GameManager.currentStage < EXTRA_STAGE)
                {
                    stageTextPos.x = 168.0f;
                    std::snprintf(stageLabel, sizeof(stageLabel), "STAGE %d", g_GameManager.currentStage);
                }
                else if (g_GameManager.currentStage == EXTRA_STAGE)
                {
                    stageTextPos.x = 136.0f;
                    std::snprintf(stageLabel, sizeof(stageLabel), "FINAL STAGE");
                }
                else
                {
                    stageTextPos.x = 136.0f;
                    std::snprintf(stageLabel, sizeof(stageLabel), "EXTRA STAGE");
                }
#ifdef __3DS__
                // The PC positions assume 16-pixel glyphs, but ASCII text advances 14 pixels and lands
                // left of the stage name. OG centres the label over the stage name instead.
                constexpr f32 asciiAdvance = 14.0f, asciiGlyphWidth = 16.0f;
                const f32 labelWidth = (std::strlen(stageLabel) - 1) * asciiAdvance + asciiGlyphWidth;
                stageTextPos.x = GAME_REGION_LEFT + GAME_REGION_WIDTH / 2.0f - labelWidth / 2.0f;
#endif
                g_AsciiManager.AddFormatText(&stageTextPos, "%s", stageLabel);
            }
        }
        else
        {
            demoTextColor = COLOR_COMBINE_ALPHA(COLOR_SUNSHINEYELLOW, this->impl->stageNameSprite.color);
            g_AsciiManager.color = demoTextColor;

            stageTextPos.x = 136.0f;

            g_AsciiManager.AddFormatText(&stageTextPos, " DEMO PLAY");
        }
        g_AsciiManager.color = COLOR_WHITE;
        g_AsciiManager.scale.x = g_AsciiManager.scale.y = 1;
    }

#ifdef __3DS__
    // The port fades the music title in and out itself and shows spell card portraits beside the playfield.
    if (port)
    {
        if (!g_GameManager.demoMode)
            CtrPlayfieldText::DrawMusicTitle(this->impl->songNameSprite);
    }
    else
#endif
    {
        if (this->impl->songNameSprite.flags.isVisible && !g_GameManager.demoMode)
        {
            g_AnmManager->Draw2(&this->impl->songNameSprite);
        }
        if (this->impl->playerSpellcardPortrait.flags.isVisible)
        {
            g_AnmManager->DrawNoRotation(&this->impl->playerSpellcardPortrait);
        }
        if (this->impl->enemySpellcardPortrait.flags.isVisible)
        {
            g_AnmManager->DrawNoRotation(&this->impl->enemySpellcardPortrait);
        }
    }

    if (this->impl->bombSpellcardName.flags.isVisible)
    {
        this->impl->bombSpellcardBackground.pos = this->impl->bombSpellcardName.pos;
        this->impl->bombSpellcardBackground.pos.x +=
            this->bombSpellcardBarLength * 16.0f / 15.0f / 2.0f + -128.0f - 16.0f;
        this->impl->bombSpellcardBackground.scaleX = this->bombSpellcardBarLength / 14.0f;
#ifdef __3DS__
        if (port)
            CtrPlayfieldText::DrawSpellcard(this->impl->bombSpellcardName, this->impl->bombSpellcardBackground);
        else
#endif
        {
            g_AnmManager->DrawNoRotation(&this->impl->bombSpellcardBackground);
            g_AnmManager->DrawNoRotation(&this->impl->bombSpellcardName);
        }
    }
#ifdef __3DS__
    if (!port && bossHud)
    {
        g_Supervisor.viewport.x = g_Supervisor.viewport.y = 0;
        g_Supervisor.viewport.width = GAME_WINDOW_WIDTH;
        g_Supervisor.viewport.height = GAME_WINDOW_HEIGHT;
        g_Supervisor.viewport.Set();
    }
#endif
    if (this->impl->enemySpellcardName.flags.isVisible)
    {

        this->impl->enemySpellcardBackground.pos = this->impl->enemySpellcardName.pos;
        this->impl->enemySpellcardBackground.pos.x += 128.0f - this->blueSpellcardBarLength * 16.0f / 15.0f / 2.0f;
        this->impl->enemySpellcardBackground.scaleX = this->blueSpellcardBarLength / 14.0f;
#ifdef __3DS__
        if (bossHud)
            CtrPlayfieldText::DrawSpellcard(this->impl->enemySpellcardName, this->impl->enemySpellcardBackground);
        else
#endif
        {
            g_AnmManager->DrawNoRotation(&this->impl->enemySpellcardBackground);
            g_AnmManager->DrawNoRotation(&this->impl->enemySpellcardName);
        }
    }
#ifdef __3DS__
    // The Bonus and History row goes over the spell card name's backdrop.
    if (bossHud)
    {
        CtrBossSpellHud::DrawInfo();
        CtrClassicBossHud::DrawInfo();
    }
#endif
    if (this->impl->loadingScreenSprite.activeSpriteIndex >= 0)
    {
        g_Supervisor.viewport.x = g_GameManager.arcadeRegionTopLeftPos.x;
        g_Supervisor.viewport.y = g_GameManager.arcadeRegionTopLeftPos.y;

        g_Supervisor.viewport.width = g_GameManager.arcadeRegionSize.x;
        g_Supervisor.viewport.height = g_GameManager.arcadeRegionSize.y;

        g_AnmManager->SetProjectionMode(PROJECTION_MODE_PERSPECTIVE);
        g_Supervisor.viewport.Set();
        g_AnmManager->DrawNoRotation(&this->impl->loadingScreenSprite);
    }
    g_AnmManager->FlushVertexBuffer();
}

ZunResult Gui::AddedCallback(Gui *gui)
{
    return gui->ActualAddedCallback();
}

ZunResult Gui::DeletedCallback(Gui *gui)
{
#ifdef __3DS__
    CtrDialogue::ReleaseOverflow();
    g_AnmManager->ReleasePrefetchedAnms();
#endif
    g_AnmManager->ReleaseAnm(ANM_FILE_FACE_STAGE_A);
    g_AnmManager->ReleaseAnm(ANM_FILE_FACE_STAGE_B);
    g_AnmManager->ReleaseAnm(ANM_FILE_FACE_STAGE_C);
    gui->FreeMsgFile();
    if (g_Supervisor.curState != SUPERVISOR_STATE_GAMEMANAGER_REINIT || Practice::Retry::Restoring()
#ifdef __3DS__
        || (CtrPause::RestartPending() && !Practice::Retry::Releasing())
#endif
    )
    {
        g_AnmManager->ReleaseAnm(ANM_FILE_FRONT);
        g_AnmManager->ReleaseAnm(ANM_FILE_LOADING);
        g_AnmManager->ReleaseAnm(ANM_FILE_FACE_CHARA_A);
        g_AnmManager->ReleaseAnm(ANM_FILE_FACE_CHARA_B);
        g_AnmManager->ReleaseAnm(ANM_FILE_FACE_CHARA_C);
        delete gui->impl;
        gui->impl = NULL;
    }
    return ZUN_SUCCESS;
}

ZunResult Gui::RegisterChain()
{
    Gui *gui = &g_Gui;
    if (Practice::Retry::Restoring())
    {
        GuiImpl *retained = gui->impl;
        std::memset(gui, 0, sizeof(Gui));
        gui->impl = retained;
    }
    else if ((i32)(g_Supervisor.curState != SUPERVISOR_STATE_GAMEMANAGER_REINIT))
    {
        std::memset(gui, 0, sizeof(Gui));
        gui->impl = new GuiImpl();
    }
    g_GuiCalcChain.callback = (ChainCallback)Gui::OnUpdate;
    g_GuiCalcChain.addedCallback = NULL;
    g_GuiCalcChain.deletedCallback = NULL;
    g_GuiCalcChain.addedCallback = (ChainAddedCallback)Gui::AddedCallback;
    g_GuiCalcChain.deletedCallback = (ChainDeletedCallback)Gui::DeletedCallback;
    g_GuiCalcChain.arg = gui;
    if (g_Chain.AddToCalcChain(&g_GuiCalcChain, TH_CHAIN_PRIO_CALC_GUI) != ZUN_SUCCESS)
    {
        return ZUN_ERROR;
    }
    g_GuiDrawChain.callback = (ChainCallback)Gui::OnDraw;
    g_GuiDrawChain.addedCallback = NULL;
    g_GuiDrawChain.deletedCallback = NULL;
    g_GuiDrawChain.arg = gui;
    g_Chain.AddToDrawChain(&g_GuiDrawChain, TH_CHAIN_PRIO_DRAW_GUI);
    return ZUN_SUCCESS;
}

GuiImpl::GuiImpl() {};

void Gui::CutChain()
{
    g_Chain.Cut(&g_GuiCalcChain);
    g_Chain.Cut(&g_GuiDrawChain);
    return;
}
