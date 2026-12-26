#include <bunbunmaru.hpp>
#include "platform/3ds/menu/MenuTiming.hpp"
#include "platform/3ds/menu/OptionsMenu.hpp"
#include "platform/3ds/menu/OptionActions.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include "platform/3ds/gameplay/BossHealthBar.hpp"
#include "menu/MainMenu.hpp"
#include "core/Supervisor.hpp"
#include "audio/SoundPlayer.hpp"
#include "core/utils.hpp"
#include <array>
#include "platform/3ds/diagnostics/Diagnostics.hpp"
#include <algorithm>
#include <span>
#include <cassert>
namespace
{
using namespace CtrSettings;
int page = -1;
// The first shown row of a scrolled page.
int firstShown = 0;
enum class Item
{
    Lives,
    Bombs,
    Collect,
    CatchUp,
    GameplayBugFixes,
    Fire,
    Focus,
    Keys,
    Screen,
    Alignment,
    Hitbox,
    QuickInfo,
    Fps,
    Rank,
    PerformanceLog,
    LogError,
    LogStartup,
    LogLifecycle,
    LogScene,
    LogFrame,
    LogGpu,
    LogTexture,
    LogMemory,
    LogAudio,
    LogInput,
    LogReplay,
    LogTiming,
    BossBar,
    Bgm,
    Sfx,
    AllowBoost,
    Sound,
    Language,
    Graphics,
    Sprites,
    Reset
};
struct Option
{
    Item id;
    const char *label;
    std::string (*value)();
    bool (*adjust)(int);
};
template <unsigned category> constexpr Option LogOption(Item id, const char *label)
{
    return {id, label, []() -> std::string { return LogCategory(category) ? "On" : "Off"; },
            [](int) {
                ToggleLogCategory(category);
                return true;
            }};
}
static_assert(unsigned(TouhouCtr::Log::Category::Count) == 12);
const Option options[] = {
    {Item::Lives, "Player", []() -> std::string { return std::to_string(g_Supervisor.cfg.lifeCount + 1); },
     [](int d) {
         g_Supervisor.cfg.lifeCount = (g_Supervisor.cfg.lifeCount + d + 5) % 5;
         return true;
     }},
    {Item::Bombs, "Bomb", []() -> std::string { return std::to_string(g_Supervisor.cfg.bombCount); },
     [](int d) {
         g_Supervisor.cfg.bombCount = (g_Supervisor.cfg.bombCount + d + 4) % 4;
         return true;
     }},
    {Item::Collect, "PoC", []() -> std::string { return Enabled(Toggle::AutoCollect) ? "Always" : "Max Power Only"; },
     [](int d) {
         ChangeToggle(Toggle::AutoCollect);
         return true;
     }},
    {Item::CatchUp, "Catch Up", []() -> std::string { return Enabled(Toggle::CatchUp) ? "On" : "Off"; },
     [](int) {
         ChangeToggle(Toggle::CatchUp);
         return true;
     }},
    {Item::GameplayBugFixes, "Gameplay Bug Fixes",
     []() -> std::string { return Enabled(Toggle::GameplayBugFixes) ? "On" : "Off"; },
     [](int) {
         ChangeToggle(Toggle::GameplayBugFixes);
         return true;
     }},
    {Item::Fire, "Toggle Fire", []() -> std::string { return Enabled(Toggle::Fire) ? "On" : "Off"; },
     [](int d) {
         ChangeToggle(Toggle::Fire);
         return true;
     }},
    {Item::Focus, "Toggle Focus", []() -> std::string { return Enabled(Toggle::Focus) ? "On" : "Off"; },
     [](int d) {
         ChangeToggle(Toggle::Focus);
         return true;
     }},
    {Item::Keys, "Key Config", nullptr, nullptr},
    {Item::Screen, "Screen Mode", []() -> std::string { return ScreenModeName(Mode()); },
     [](int d) {
         CtrOptionActions::ChangeScreenMode(d);
         return true;
     }},
    {Item::Alignment, "Alignment", []() -> std::string { return CtrDisplay::AlignmentName(); },
     [](int d) {
         CtrDisplay::Cycle(d);
         return true;
     }},
    {Item::Hitbox, "Focus Hitbox", []() -> std::string { return Enabled(Toggle::Hitbox) ? "On" : "Off"; },
     [](int d) {
         ChangeToggle(Toggle::Hitbox);
         return true;
     }},
    {Item::QuickInfo, "Quick Info", []() -> std::string { return Enabled(Toggle::QuickInfo) ? "On" : "Off"; },
     [](int d) {
         ChangeToggle(Toggle::QuickInfo);
         return true;
     }},
    {Item::Fps, "FPS Counter", []() -> std::string { return Enabled(Toggle::Fps) ? "On" : "Off"; },
     [](int d) {
         ChangeToggle(Toggle::Fps);
         return true;
     }},
    {Item::Rank, "Rank Display", []() -> std::string { return Enabled(Toggle::Rank) ? "On" : "Off"; },
     [](int d) {
         ChangeToggle(Toggle::Rank);
         return true;
     }},
    {Item::PerformanceLog, "Performance Log",
     []() -> std::string {
         if (!Enabled(Toggle::PerformanceLog))
             return "Off";
         return TouhouCtr::Profiler::Failed() ? "Error" : "On";
     },
     [](int) {
         ChangeToggle(Toggle::PerformanceLog);
         return true;
     }},
    LogOption<0>(Item::LogError, "Error Log"),
    LogOption<1>(Item::LogStartup, "Startup Log"),
    LogOption<2>(Item::LogLifecycle, "Lifecycle Log"),
    LogOption<3>(Item::LogScene, "Scene Log"),
    LogOption<4>(Item::LogFrame, "Frame Log"),
    LogOption<5>(Item::LogGpu, "GPU Log"),
    LogOption<6>(Item::LogTexture, "Texture Log"),
    LogOption<7>(Item::LogMemory, "Memory Log"),
    LogOption<8>(Item::LogAudio, "Audio Log"),
    LogOption<9>(Item::LogInput, "Input Log"),
    LogOption<10>(Item::LogReplay, "Replay Log"),
    LogOption<11>(Item::LogTiming, "Timing Log"),
    {Item::BossBar, "Boss Bar",
     []() -> std::string {
         return BossBar() == BossBarStyle::Classic                                   ? "Classic"
                : BossBar() == BossBarStyle::Modern && CtrBossHealthBar::Available() ? "Modern"
                                                                                     : "OG";
     },
     [](int d) {
         ChangeBossBar(d, CtrBossHealthBar::Available());
         return true;
     }},
    {Item::Bgm, "BGM", []() -> std::string { return std::to_string(BgmVolume()) + "%"; },
     [](int d) {
         ChangeVolume(true, d);
         return true;
     }},
    {Item::Sfx, "SFX", []() -> std::string { return std::to_string(SfxVolume()) + "%"; },
     [](int d) {
         ChangeVolume(false, d);
         return true;
     }},
    {Item::AllowBoost, "Allow 200%", []() -> std::string { return Enabled(Toggle::AllowBoost) ? "On" : "Off"; },
     [](int) {
         ChangeToggle(Toggle::AllowBoost);
         return true;
     }},
    {Item::Sound, "Sound Set", []() -> std::string { return SoundPackName(); },
     [](int d) { return CtrOptionActions::ChangeSound(d); }},
    {Item::Language, "Language", []() -> std::string { return English() ? "English" : "日本語"; },
     [](int d) {
         CtrOptionActions::ChangeLanguage(d);
         return true;
     }},
    {Item::Graphics, "Graphic", []() -> std::string { return Retexture() ? "Retexture" : "OG"; },
     [](int d) { return CtrOptionActions::ChangeGraphics(d); }},
    {Item::Sprites, "Player Sprites", []() -> std::string { return NewSprites() ? "New" : "Old"; },
     [](int d) {
         ChangeContent(Content::Sprites, d);
         return true;
     }},
    {Item::Reset, "Reset Defaults", nullptr, nullptr},
};
constexpr Item gameplay[] = {Item::Lives, Item::Bombs, Item::Collect, Item::CatchUp, Item::GameplayBugFixes};
constexpr Item controls[] = {Item::Fire, Item::Focus, Item::Keys};
constexpr Item display[] = {Item::Screen,  Item::Alignment, Item::Hitbox, Item::QuickInfo,
                            Item::BossBar, Item::Fps,       Item::Rank};
constexpr Item audio[] = {Item::Bgm, Item::Sfx, Item::Sound, Item::AllowBoost};
constexpr Item content[] = {Item::Language, Item::Graphics, Item::Sprites, Item::Reset};
constexpr Item diagnostics[] = {Item::PerformanceLog, Item::LogError, Item::LogStartup, Item::LogLifecycle,
                                Item::LogScene,       Item::LogFrame, Item::LogGpu,     Item::LogTexture,
                                Item::LogMemory,      Item::LogAudio, Item::LogInput,   Item::LogReplay,
                                Item::LogTiming};
struct Page
{
    const char *heading;
    std::span<const Item> items;
};
constexpr Page pages[] = {{"Gameplay", gameplay}, {"Controls", controls}, {"Display", display},
                          {"Audio", audio},       {"Content", content},   {"Diagnostics", diagnostics}};
Item At(int row)
{
    return pages[page].items[row];
}
const Option &Definition(Item id)
{
    for (const auto &option : options)
        if (option.id == id)
            return option;
    assert(false);
    __builtin_unreachable();
}
} // namespace
int CtrOptions::Page()
{
    return page;
}
void CtrOptions::Open()
{
    page = -1;
}
int CtrOptions::PageCount()
{
    return std::size(pages);
}
int CtrOptions::ControlsRow()
{
    for (int i = 0; i < RowCount(); i++)
        if (At(i) == Item::Keys)
            return i;
    return 0;
}
int CtrOptions::FirstShownRow(int cursor)
{
    const int count = RowCount();
    if (page < 0 || count <= VisibleRows)
        return firstShown = 0;
    if (cursor < firstShown)
        firstShown = cursor;
    else if (cursor >= firstShown + VisibleRows)
        firstShown = cursor - VisibleRows + 1;
    return firstShown = std::clamp(firstShown, 0, count - VisibleRows);
}
int CtrOptions::RowCount()
{
    return page < 0 ? PageCount() + 1 : pages[page].items.size();
}
const char *CtrOptions::Heading(int index)
{
    return index < 0 ? "Options" : pages[index].heading;
}
const char *CtrOptions::Label(int row)
{
    return page < 0 ? (row < PageCount() ? Heading(row) : "Check for Updates") : Definition(At(row)).label;
}
std::string CtrOptions::Value(int row)
{
    if (page < 0)
        return {};
    const auto read = Definition(At(row)).value;
    return read ? read() : std::string{};
}
bool CtrOptions::Adjustable(int row)
{
    if (page < 0)
        return false;
    const auto &option = Definition(At(row));
    if (Mode() == ScreenMode::Original &&
        (option.id == Item::Hitbox || option.id == Item::QuickInfo ||
         option.id == Item::BossBar || option.id == Item::Rank))
        return false;
    return option.adjust && !(option.id == Item::Alignment && Mode() != ScreenMode::Split);
}
int CtrOptions::Update(MainMenu &menu)
{
    if (Bunbunmaru::Active())
    {
        Bunbunmaru::Input();
        return 0;
    }
    const int count = RowCount();
    MainMenu::MoveCursor(&menu, count);
    if (menu.stateTimer < CtrMenuTiming::Frames)
        return 0;
    if (WAS_PRESSED(TH_BUTTON_RETURNMENU))
    {
        if (page >= 0)
        {
            menu.cursor = page;
            page = -1;
            menu.stateTimer = 0;
        }
        else if (!CtrOptionActions::Leave(menu))
            return -1;
        g_SoundPlayer.PlaySoundByIdx(SOUND_BACK);
        return 0;
    }
    int direction = WAS_PRESSED_PERIODIC(TH_BUTTON_LEFT) ? -1 : WAS_PRESSED_PERIODIC(TH_BUTTON_RIGHT) ? 1 : 0;
    const bool select = WAS_PRESSED(TH_BUTTON_SELECTMENU);
    if (page < 0 && menu.cursor == PageCount() && select)
    {
        Bunbunmaru::Check();
        return 0;
    }
    if (page < 0 && menu.cursor < PageCount())
    {
        if (select)
        {
            page = menu.cursor;
            firstShown = 0;
            menu.cursor = 0;
            menu.stateTimer = 0;
            g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
        }
        return 0;
    }
    if (!direction && select && Adjustable(menu.cursor))
        direction = 1;
    if (direction && Adjustable(menu.cursor))
    {
        if (!Definition(At(menu.cursor)).adjust(direction))
            return -1;
        g_SoundPlayer.PlaySoundByIdx(SOUND_MOVE_MENU);
    }
    if (!select)
        return 0;
    if (page >= 0 && At(menu.cursor) == Item::Reset)
    {
        if (!CtrOptionActions::ResetDefaults())
            return -1;
        g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
    }
    else if (page >= 0 && At(menu.cursor) == Item::Keys)
    {
        CtrOptionActions::OpenKeys(menu);
        g_SoundPlayer.PlaySoundByIdx(SOUND_SELECT);
    }
    return 0;
}
