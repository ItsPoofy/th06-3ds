#include "platform/3ds/rendering/NativeImage.hpp"
#include "platform/3ds/menu/MenuSlots.hpp"
#include "platform/3ds/menu/MenuInput.hpp"
#include "platform/3ds/menu/MenuTiming.hpp"
#include "platform/3ds/menu/SelectionFlow.hpp"
#include "menu/MainMenu.hpp"
#include "gameplay/GameManager.hpp"
#include "animation/AnmManager.hpp"
#include "audio/SoundPlayer.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "platform/3ds/menu/SelectionLayout.hpp"
#include "platform/3ds/menu/PracticeSelection.hpp"
#include "platform/3ds/menu/PracticeMenu.hpp"
#include "practice/Session.hpp"
#include "practice/RunTransition.hpp"
#include "platform/3ds/menu/SelectionReturn.hpp"
#include "platform/3ds/menu/TitleLogo.hpp"
#include "core/Supervisor.hpp"
#include "core/utils.hpp"
#include <algorithm>
#include <cmath>
namespace
{
enum class Phase
{
    Idle,
    Confirm,
    ClosingCancel,
    ClosingAccept,
    Starting,
    Returning
};
Phase phase = Phase::Idle;
bool returnDelivered = false, yes = false, tapped = false, characterQueued = false, startRequested = false;
int frame = 0;
int titleReturnFrame = 0, titleReturnCursor = 0;
bool PromptVisible()
{
    return phase == Phase::Confirm || phase == Phase::ClosingCancel || phase == Phase::ClosingAccept;
}
bool Closing()
{
    return phase == Phase::ClosingCancel || phase == Phase::ClosingAccept;
}
float closingOpacity = 1;
float Opacity()
{
    return Closing() ? closingOpacity * (1 - CtrMenuTiming::Progress(frame)) : CtrMenuTiming::Progress(frame);
}
void Open()
{
    phase = Phase::Confirm;
    yes = false;
    frame = 0;
    g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
}
void Close(bool accept)
{
    if (Closing())
        return;
    closingOpacity = Opacity();
    phase = accept ? Phase::ClosingAccept : Phase::ClosingCancel;
    frame = 0;
    g_SoundPlayer.PlaySoundByIdx(accept ? SOUND_SELECT : SOUND_BACK);
}
} // namespace
void CtrSelectionFlow::Reset()
{
    phase = Phase::Idle;
    titleReturnFrame = 0;
    tapped = characterQueued = returnDelivered = startRequested = false;
    frame = 0;
    CtrSelectionReturn::Reset();
}
void CtrSelectionFlow::BeginTitleReturn(MainMenu &menu, int cursor)
{
    Reset();
    CtrPresentation::PrepareReturn("data/title/title00.jpg");
    titleReturnCursor = cursor;
    titleReturnFrame = 1;
}
bool CtrSelectionFlow::UpdateTitleReturn(MainMenu &menu)
{
    if (!titleReturnFrame)
        return false;
    if (++titleReturnFrame > CtrMenuTiming::Frames)
    {
        titleReturnFrame = 0;
        if (menu.BeginStartup() != ZUN_SUCCESS)
        {
            g_Supervisor.curState = SUPERVISOR_STATE_EXITSUCCESS;
            return true;
        }
        menu.gameState = STATE_MAIN_MENU;
        menu.stateTimer = 0;
        menu.cursor = titleReturnCursor;
        for (auto &vm : menu.vm)
            vm.pendingInterrupt = 2;
        CtrTitleLogo::Return(menu);
    }
    return true;
}
bool CtrSelectionFlow::ReturningToTitle()
{
    return titleReturnFrame > 0;
}
float CtrSelectionFlow::TitleReturnOpacity()
{
    return titleReturnFrame ? CtrMenuTiming::ReturnOpacity(titleReturnFrame) : 1;
}

bool CtrSelectionFlow::TakeStartRequest()
{
    const bool start = startRequested;
    startRequested = false;
    return start;
}
float CtrSelectionFlow::ReturnProgress()
{
    return phase == Phase::Returning && !returnDelivered ? CtrMenuTiming::SlideProgress(CtrSelectionReturn::Frame())
                                                         : 0;
}
bool CtrSelectionFlow::CharacterReady(const MainMenu &menu)
{
    const auto &vm = menu.vm[CtrMenuSlots::CharacterBase + menu.cursor * 2];
    const bool ready = vm.flags.isVisible && std::abs(vm.scaleX) >= .999f &&
                       vm.pendingInterrupt != CtrMenuSlots::CharacterSelectInterrupt &&
                       vm.pendingInterrupt != CtrMenuSlots::CharacterDeselectInterrupt;
    return ready;
}
bool CtrSelectionFlow::Confirming()
{
    return PromptVisible() || phase == Phase::Starting;
}
bool CtrSelectionFlow::ReturnDelivered()
{
    return returnDelivered;
}
bool CtrSelectionFlow::Touch(int x, int y)
{
    if (phase == Phase::Starting)
        return true;
    if (phase == Phase::Returning)
        return true;
    if (!PromptVisible())
        return false;
    if (!Closing() && frame >= 4 && y >= 112 && y <= 158 && x >= 40 && x <= 280)
    {
        yes = x < 160;
        tapped = true;
    }
    return true;
}
bool CtrSelectionFlow::Update(MainMenu &menu)
{
    if (phase == Phase::Starting)
    {
        if (Practice::RunTransition::ExitPresented())
        {
            phase = Phase::Idle;
            startRequested = true;
            return false;
        }
        return true;
    }
    const bool selection = menu.gameState == STATE_DIFFICULTY_SELECT || menu.gameState == STATE_CHARACTER_SELECT ||
                           menu.gameState == STATE_SHOT_SELECT || menu.gameState == STATE_PRACTICE_LVL_SELECT;
    if (returnDelivered)
        returnDelivered = false;
    if (phase == Phase::Returning && CtrSelectionReturn::Source() == menu.gameState)
    {
        phase = Phase::Idle;
        CtrSelectionReturn::Reset();
    }
    if (phase == Phase::Returning)
    {
        CtrSelectionReturn::Advance();
        if (CtrSelectionReturn::Frame() >= CtrMenuTiming::Frames)
            phase = Phase::Idle;
        else
            return selection;
    }
    if (selection && !PromptVisible())
    {
        if (menu.stateTimer >= CtrMenuTiming::Frames && WAS_PRESSED(TH_BUTTON_RETURNMENU))
        {
            if (menu.gameState == STATE_DIFFICULTY_SELECT && !g_GameManager.isInPracticeMode)
                return false;
            CtrSelection::BeginReturn(menu);
            phase = Phase::Returning;
            returnDelivered = true;
            characterQueued = false;
            g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
            return false;
        }
    }

    if (menu.gameState == STATE_CHARACTER_SELECT)
    {
        if (characterQueued)
        {
            if (WAS_PRESSED(TH_BUTTON_RETURNMENU | TH_BUTTON_LEFT | TH_BUTTON_RIGHT))
            {
                characterQueued = false;
                return false;
            }
            if (!CharacterReady(menu))
                return true;
            characterQueued = false;
            CtrMenuInput::Press(TH_BUTTON_SELECTMENU);
        }
        else if (menu.stateTimer >= CtrMenuTiming::Frames && WAS_PRESSED(TH_BUTTON_SELECTMENU) && !CharacterReady(menu))
        {
            characterQueued = true;
            return true;
        }
        return false;
    }
    const bool canStart = (menu.gameState == STATE_SHOT_SELECT && !g_GameManager.isInPracticeMode) ||
                          (menu.gameState == STATE_PRACTICE_LVL_SELECT && !Practice::Current().Custom() &&
                           CtrPractice::Available(menu.cursor)) ||
                          CtrPracticeMenu::CanStart(menu);
    if (!canStart)
    {
        Reset();
        return false;
    }
    if (!PromptVisible())
    {
        if (menu.stateTimer >= CtrMenuTiming::Frames && WAS_PRESSED(TH_BUTTON_SELECTMENU))
        {
            Open();
            return true;
        }
        return false;
    }
    ++frame;
    if (Closing())
    {
        if (frame >= CtrMenuTiming::Frames)
        {
            const bool start = phase == Phase::ClosingAccept;
            Reset();
            if (start)
            {
                if (Practice::Current().Custom() && g_GameManager.isInPracticeMode)
                {
                    phase = Phase::Starting;
                    Practice::RunTransition::BeginExit();
                    return true;
                }
                startRequested = true;
                return false;
            }
        }
        return true;
    }
    if (frame >= 4)
    {
        if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
            Close(false);
        else
        {
            if (WAS_PRESSED_PERIODIC(TH_BUTTON_UP | TH_BUTTON_DOWN | TH_BUTTON_LEFT | TH_BUTTON_RIGHT))
            {
                yes = !yes;
                g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
            }
            if (tapped || WAS_PRESSED(TH_BUTTON_SELECTMENU))
                Close(yes);
        }
    }
    tapped = false;
    return true;
}
void CtrSelectionFlow::Draw()
{
    if (!PromptVisible())
        return;
    const float opacity = Opacity();
    const auto shade = unsigned(217 * opacity);
    CtrNative::ScreenBatch::Solid(0, 0, 0, 320, 240, shade << 24);
    const char *labels[] = {"Are you sure?", "Yes", "No"};
    for (int i = 0; i < 3; i++)
    {
        const bool highlight = i == 1 ? yes : i == 2 ? !yes : false;
        const float emphasis = highlight ? 1.08f : 1.f;
        CtrPresentation::DrawText(labels[i],
                                  i == 0   ? 160
                                  : i == 1 ? 100
                                           : 220,
                                  (i == 0 ? 76 : 128) - (highlight ? 2 : 0), highlight,
                                  unsigned((i == 0 || highlight ? 255 : 180) * opacity), true, emphasis, emphasis);
    }
}
