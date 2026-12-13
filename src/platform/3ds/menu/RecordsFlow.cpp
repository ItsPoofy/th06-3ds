#include "records/ResultScreen.hpp"
#include "graphics/AsciiManager.hpp"
#include "gameplay/GameManager.hpp"
#include "audio/SoundPlayer.hpp"
#include "core/utils.hpp"
#ifdef __3DS__
#include "platform/3ds/menu/ExtraRecordsCode.hpp"
#include "platform/3ds/menu/MenuTiming.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/menu/RecordsFlow.hpp"
#include "platform/3ds/menu/RecordsLayout.hpp"
#include "platform/3ds/menu/RecordsPanel.hpp"
#include "platform/3ds/menu/ReplayPanel.hpp"
#include "platform/3ds/system/Touch.hpp"
#endif
#include <algorithm>

namespace
{
using namespace CtrRecordsPanel;

bool IsRecordsBoard(i32 state)
{
    return state == RESULT_SCREEN_STATE_INIT || state == RESULT_SCREEN_STATE_CHOOSING_DIFFICULTY ||
           (state >= RESULT_SCREEN_STATE_BEST_SCORES_EASY && state <= RESULT_SCREEN_STATE_BEST_SCORES_EXTRA);
}

void SetInterrupt(ResultScreen *resultScreen, i32 interrupt)
{
    for (i32 i = 0; i < ARRAY_SIZE_SIGNED(resultScreen->unk_40); i++)
    {
        resultScreen->unk_40[i].pendingInterrupt = interrupt;
    }
}

// Extra uses its own result state for clear-data handling.
void ShowBoard(ResultScreen *resultScreen)
{
    resultScreen->diffSelected = Current().difficulty;
    resultScreen->resultScreenState = RESULT_SCREEN_STATE_BEST_SCORES_EASY + Current().difficulty;
    resultScreen->lastResultScreenState = resultScreen->resultScreenState;
    resultScreen->cheatCodeStep = 0;
}

void EnterBoardInternal(ResultScreen *resultScreen)
{
    SetInterrupt(resultScreen, Current().difficulty + 3);
    ShowBoard(resultScreen);
    resultScreen->frameTimer = 0;
}

i32 enterFrame = 0, switchFrame = -1;

f32 Smooth(i32 frame, i32 frames)
{
    const f32 t = std::clamp(f32(frame) / frames, 0.0f, 1.0f);
    return t * t * (3 - 2 * t);
}

f32 ContentOpacity(const ResultScreen *resultScreen)
{
    f32 opacity = CtrMenuTiming::Progress(enterFrame);
    if (resultScreen->resultScreenState == RESULT_SCREEN_STATE_EXITING)
    {
        opacity = std::min(opacity, 1 - CtrMenuTiming::Progress(resultScreen->frameTimer));
    }
    return opacity;
}

// Slide the board left of the spell list while keeping the title fixed.
constexpr f32 SlideDistance = 640;
f32 SpellShare(const ResultScreen *resultScreen)
{
    const bool spellCards = resultScreen->resultScreenState == RESULT_SCREEN_STATE_SPELLCARDS;
    if (switchFrame < 0)
    {
        return spellCards ? 1.0f : 0.0f;
    }
    const f32 progress = Smooth(switchFrame, CtrMenuTiming::Frames);
    return spellCards ? progress : 1 - progress;
}
View BoardView(f32 share)
{
    return {-SlideDistance * share, 1 - share};
}
View SpellView(f32 share)
{
    return {SlideDistance * (1 - share), share};
}
u32 Faded(u32 color, f32 opacity)
{
    return (u32((color >> 24) * opacity) << 24) | (color & 0xffffff);
}

constexpr i32 TitleFrames = 30;

void ShowSpellCards(ResultScreen *resultScreen)
{
    SetInterrupt(resultScreen, RESULT_SCREEN_CURSOR_SPELLCARDS + 3);
    resultScreen->diffSelected = RESULT_SCREEN_CURSOR_SPELLCARDS;
    resultScreen->resultScreenState = RESULT_SCREEN_STATE_SPELLCARDS;
    resultScreen->lastResultScreenState = resultScreen->resultScreenState;
    resultScreen->frameTimer = 0;
    resultScreen->cursor = resultScreen->previousCursor;
    resultScreen->lastSpellcardSelected = -1;
    CtrRecords::OpenList(*resultScreen);
}

void OpenSpellCards(ResultScreen *resultScreen)
{
    g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
    ShowSpellCards(resultScreen);
    switchFrame = 0;
}

void CloseSpellCards(ResultScreen *resultScreen)
{
    g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
    resultScreen->previousCursor = resultScreen->cursor;
    EnterBoardInternal(resultScreen);
    switchFrame = 0;
}

void LeaveRecords(ResultScreen *resultScreen)
{
    g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
    CtrPresentation::PrepareReturn("data/title/title00.jpg");
    SetInterrupt(resultScreen, 2);
    resultScreen->resultScreenState = RESULT_SCREEN_STATE_EXITING;
    resultScreen->frameTimer = 0;
}

// Sets the choice in one row. Returns true when the shown table changed.
bool Choose(ResultScreen *resultScreen, i32 row, i32 index)
{
    Board &board = Current();
    switch (row)
    {
    case DifficultyRow:
        board.difficulty = index;
        ShowBoard(resultScreen);
        return true;
    case CharacterRow:
        board.character = index;
        return true;
    case ShotRow:
        board.shot = index;
        return true;
    default:
        board.button = index;
        return false;
    }
}

i32 ChoiceCount(i32 row)
{
    return row == DifficultyRow ? 5 : 2;
}

i32 ChoiceIndex(i32 row)
{
    const Board &board = Current();
    return row == DifficultyRow  ? board.difficulty
           : row == CharacterRow ? board.character
           : row == ShotRow      ? board.shot
                                 : board.button;
}

void ActivateButton(ResultScreen *resultScreen)
{
    if (Current().button == SpellCardsButton)
    {
        OpenSpellCards(resultScreen);
    }
    else
    {
        LeaveRecords(resultScreen);
    }
}

void BoardInput(ResultScreen *resultScreen)
{
    Board &board = Current();
    const i32 vertical = WAS_PRESSED(TH_BUTTON_DOWN) - WAS_PRESSED(TH_BUTTON_UP);
    if (vertical != 0)
    {
        board.focus = (board.focus + vertical + RowCount) % RowCount;
        g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
    }
    const i32 horizontal = WAS_PRESSED(TH_BUTTON_RIGHT) - WAS_PRESSED(TH_BUTTON_LEFT);
    if (horizontal != 0)
    {
        const i32 count = ChoiceCount(board.focus);
        Choose(resultScreen, board.focus, (ChoiceIndex(board.focus) + horizontal + count) % count);
        g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
    }
    int touchX = 0, touchY = 0;
    if (CtrTouch::Tap(touchX, touchY))
    {
        const Hit hit = Touch(touchX, touchY);
        if (hit.row >= 0)
        {
            board.focus = hit.row;
            Choose(resultScreen, hit.row, hit.index);
            if (hit.row == ButtonRow)
            {
                ActivateButton(resultScreen);
                return;
            }
            g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
        }
    }
    if (WAS_PRESSED(TH_BUTTON_SELECTMENU) && board.focus == ButtonRow)
    {
        ActivateButton(resultScreen);
        return;
    }
    if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
    {
        LeaveRecords(resultScreen);
    }
}

void DrawBoardCaptions(View view)
{
    const auto savedScale = g_AsciiManager.scale;
    const auto savedColor = g_AsciiManager.color;
    const auto savedGui = g_AsciiManager.isGui;
    const auto savedLower = g_AsciiManager.lowerScreen;
    g_AsciiManager.isGui = false;
    g_AsciiManager.lowerScreen = true;
    const i32 focus = Current().focus;
    const f32 slide = view.LowerSlide();
    const char arrow[] = {TEXT_RIGHT_ARROW, '\0'};
    g_AsciiManager.scale = ZunVec2(1.25f, 1.25f);
    g_AsciiManager.color = Faded(COLOR_WHITE, view.opacity);
    ZunVec3 arrowPosition(26.0f + slide, (focus == ButtonRow ? ButtonCenter : RowCenter(focus)) - 10.0f, 0.0f);
    g_AsciiManager.AddString(&arrowPosition, arrow);
    g_AsciiManager.scale = savedScale;
    g_AsciiManager.color = savedColor;
    g_AsciiManager.isGui = savedGui;
    g_AsciiManager.lowerScreen = savedLower;
}

void DrawBoardTable(const ResultScreen *resultScreen, i32 difficulty, i32 characterShot, bool nameEntry, View view)
{
    const auto savedScale = g_AsciiManager.scale;
    ZunVec3 position;
    g_AsciiManager.scale = ZunVec2(TableHeaderScale, TableHeaderScale);
    g_AsciiManager.color = Faded(0xffb0b0c8, view.opacity);
    const f32 slide = view.slide;
    position = ZunVec3(NameX + slide, TableTop - 26.0f, 0.0f);
    g_AsciiManager.AddString(&position, "NAME");
    position = ZunVec3(ScoreX + slide, TableTop - 26.0f, 0.0f);
    g_AsciiManager.AddString(&position, "SCORE");
    position = ZunVec3(StageX - 8.0f + slide, TableTop - 26.0f, 0.0f);
    g_AsciiManager.AddString(&position, "ST");

    g_AsciiManager.scale = ZunVec2(TableScale, TableScale);
    const ScoreListNode *node = resultScreen->scores[difficulty][characterShot].next;
    for (i32 row = 0; row < 10 && node != NULL && node->data != NULL; row++, node = node->next)
    {
        const f32 y = TableTop + row * TableSpacing;
        const bool editing = nameEntry && node->data->base.unk_9 != 0;
        g_AsciiManager.color = Faded(editing     ? 0xfff0f0ff
                                     : nameEntry ? 0x80ffc0c0
                                     : row == 0  ? 0xffffe8c8
                                                 : 0xffffc0c0,
                                     view.opacity);
        position = ZunVec3(RankX + slide, y, 0.0f);
        g_AsciiManager.AddFormatText(&position, "%2d", row + 1);
        position.x = NameX + slide;
        g_AsciiManager.AddFormatText(&position, "%-8s", node->data->name);
        if (editing)
        {
            char cursor[9] = "        ";
            cursor[resultScreen->cursor >= 8 ? 7 : resultScreen->cursor] = '_';
            g_AsciiManager.AddString(&position, cursor);
        }
        position.x = ScoreX + slide;
        g_AsciiManager.AddFormatText(&position, "%d", node->data->score);
        position.x = StageX + slide;
        if (node->data->stage <= 6)
        {
            g_AsciiManager.AddFormatText(&position, "%d", node->data->stage);
        }
        else
        {
            g_AsciiManager.AddString(&position, node->data->stage == 7 ? "1" : "C");
        }
    }
    g_AsciiManager.scale = savedScale;
    g_AsciiManager.color = COLOR_WHITE;
}
} // namespace

void CtrRecordsFlow::Reset()
{
    enterFrame = 0;
    switchFrame = -1;
}
void CtrRecordsFlow::AdvanceUpdate()
{
    if (enterFrame < TitleFrames)
        ++enterFrame;
}
void CtrRecordsFlow::EndPresentationFrame()
{
    if (switchFrame >= 0 && ++switchFrame >= CtrMenuTiming::Frames)
        switchFrame = -1;
}
void CtrRecordsFlow::EnterBoard(ResultScreen &screen)
{
    EnterBoardInternal(&screen);
}
void CtrRecordsFlow::UpdateBoard(ResultScreen &screen)
{
    bool codeInput = false;
    if (screen.resultScreenState == RESULT_SCREEN_STATE_BEST_SCORES_EXTRA)
    {
        const int code = CtrExtraRecords::Update(screen.cheatCodeStep);
        if (code == 2)
        {
            for (int shot = 0; shot < HSCR_NUM_CHARS_SHOTTYPES; shot++)
                for (int difficulty = 0; difficulty < HSCR_NUM_DIFFICULTIES; difficulty++)
                {
                    g_GameManager.clrd[shot].difficultyClearedWithRetries[difficulty] = 99;
                    g_GameManager.clrd[shot].difficultyClearedWithoutRetries[difficulty] = 99;
                }
            g_SoundPlayer.PlaySoundByIdx(SOUND_1UP);
        }
        codeInput = code != 0;
    }
    if (screen.frameTimer >= 8 && !codeInput && switchFrame < 0)
        BoardInput(&screen);
}
void CtrRecordsFlow::UpdateSpells(ResultScreen &screen)
{
    if (screen.frameTimer >= 8 && switchFrame < 0 && CtrRecords::Input(screen))
        CloseSpellCards(&screen);
}
bool CtrRecordsFlow::Draw(ResultScreen &screen)
{
    auto *resultScreen = &screen;
    const bool board = IsRecordsBoard(resultScreen->resultScreenState) ||
                       resultScreen->resultScreenState == RESULT_SCREEN_STATE_EXITING;
    const bool nameEntry = resultScreen->resultScreenState == RESULT_SCREEN_STATE_WRITING_HIGHSCORE_NAME;
    const bool spellCards = resultScreen->resultScreenState == RESULT_SCREEN_STATE_SPELLCARDS;
    const bool records = board || nameEntry || spellCards;
    const bool savingReplay = CtrReplayPanel::Saving(resultScreen->resultScreenState);
    if (records)
        CtrRecordsPanel::ShowTitle(-30 + 30 * std::min(1.f, float(enterFrame) / TitleFrames));
    if (savingReplay)
        CtrReplayPanel::ShowSave(*resultScreen);
    CtrPresentation::SetContentOpacity(ContentOpacity(resultScreen));
    const f32 share = SpellShare(resultScreen);
    if (board || nameEntry)
    {
        CtrRecordsPanel::Board &current = CtrRecordsPanel::Current();
        if (nameEntry)
        {
            current.difficulty = resultScreen->diffSelected;
            current.character = resultScreen->charUsed;
            current.shot = g_GameManager.shotType;
        }
        CtrRecordsPanel::Show(board, BoardView(share));
        if (board)
        {
            DrawBoardCaptions(BoardView(share));
        }
        DrawBoardTable(resultScreen, current.difficulty, current.character * 2 + current.shot, nameEntry,
                       BoardView(share));
    }
    if (spellCards && share < 1)
    {
        const CtrRecordsPanel::Board &current = CtrRecordsPanel::Current();
        CtrRecordsPanel::Show(true, BoardView(share));
        DrawBoardCaptions(BoardView(share));
        DrawBoardTable(resultScreen, current.difficulty, current.character * 2 + current.shot, false, BoardView(share));
    }
    if (spellCards || (board && share > 0))
    {
        CtrRecordsPanel::ShowSpellCards(SpellView(share));
        CtrRecords::DrawList(*resultScreen, SpellView(share));
        CtrRecords::DrawDetails(*resultScreen, SpellView(share));
    }
    return records;
}
