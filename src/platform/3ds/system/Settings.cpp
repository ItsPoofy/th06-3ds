#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include <atomic>
#include "platform/3ds/diagnostics/Diagnostics.hpp"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <optional>
namespace
{
using namespace CtrSettings;
struct Preferences
{
    ScreenMode screen = ScreenMode::TopOnly;
    BossBarStyle bossBar = BossBarStyle::Modern;
    bool hitbox = true;
    bool focus = false;
    bool fire = false;
    bool quickInfo = true;
    bool autoCollect = false;
    bool fps = true;
    bool rank = false;
    bool performanceLog = false;
    bool allowBoost = false;
    bool catchUp = false;
    bool gameplayBugFixes = true;
    bool practiceStopAfterSection = true;
    unsigned char language = 1;
    unsigned char graphics = 0;
    unsigned char sound = 0;
    unsigned char sprites = 0;
    unsigned char bgm = 100;
    unsigned char sfx = 100;
    unsigned short logCategories = TouhouCtr::Log::DefaultCategories;
};
Preferences preferences;
std::atomic_int bgmVolume{preferences.bgm};
std::atomic_int sfxVolume{preferences.sfx};
struct ReplayConfiguration
{
    bool autoCollect = false;
    std::optional<ContentPreferences> content;
    bool gameplayBugFixes = false;
    bool correctedDialogueWait = false;
};
std::optional<ReplayConfiguration> replay;
bool runGameplayBugFixes = false;
struct SettingsFile
{
    char magic[3];
    unsigned char version;
    unsigned char screen, bgm, sfx;
    unsigned char hitbox, focus, fire, quickInfo, autoCollect, fps;
    unsigned char language, graphics, sound, sprites, bossBar, rank, practiceStopAfterSection, performanceLog;
    unsigned char allowBoost, catchUp;
    unsigned char logCategories[2];
    unsigned char gameplayBugFixes;
};
static_assert(sizeof(SettingsFile) == 26);
constexpr std::array<size_t, 14> FileSizes{0, 10, 11, 12, 13, 17, 18, 19, 20, 21, 22, 23, 25, 26};
SettingsFile Encode(const Preferences &value)
{
    SettingsFile file{};
    std::memcpy(file.magic, "THS", 3);
    file.version = 13;
    file.screen = static_cast<unsigned char>(value.screen);
    file.bgm = value.bgm;
    file.sfx = value.sfx;
    file.hitbox = value.hitbox;
    file.focus = value.focus;
    file.fire = value.fire;
    file.quickInfo = value.quickInfo;
    file.autoCollect = value.autoCollect;
    file.fps = value.fps;
    file.rank = value.rank;
    file.language = value.language;
    file.graphics = value.graphics;
    file.sound = value.sound;
    file.sprites = value.sprites;
    file.bossBar = static_cast<unsigned char>(value.bossBar);
    file.practiceStopAfterSection = value.practiceStopAfterSection;
    file.performanceLog = value.performanceLog;
    file.allowBoost = value.allowBoost;
    file.catchUp = value.catchUp;
    file.logCategories[0] = value.logCategories & 0xff;
    file.logCategories[1] = value.logCategories >> 8;
    file.gameplayBugFixes = value.gameplayBugFixes;
    return file;
}
bool Valid(const SettingsFile &file, size_t size)
{
    if (std::memcmp(file.magic, "THS", 3) || file.version == 0 || file.version >= FileSizes.size() ||
        size != FileSizes[file.version])
        return false;
    const int limit = file.allowBoost ? 200 : 100;
    const bool volumes = file.allowBoost <= 1 && file.bgm <= limit && file.sfx <= limit &&
                         file.bgm % 10 == 0 && file.sfx % 10 == 0;
    const bool switches = file.hitbox < 2 && file.focus < 2 && file.fire < 2 && file.quickInfo < 2 &&
                          file.autoCollect < 2 && file.fps < 2 && file.rank < 2 && file.practiceStopAfterSection < 2 &&
                          file.performanceLog < 2 && file.catchUp < 2 && file.gameplayBugFixes < 2;
    const bool content = file.language < 2 && file.graphics < 2 && file.sound < 4 && file.sprites < 2;
    return file.screen < int(ScreenMode::Count) && file.bossBar < 3 && volumes && switches && content;
}
bool &ToggleValue(Toggle setting)
{
    switch (setting)
    {
    case Toggle::CatchUp:
        return preferences.catchUp;
    case Toggle::GameplayBugFixes:
        return preferences.gameplayBugFixes;
    case Toggle::AllowBoost:
        return preferences.allowBoost;
    case Toggle::Hitbox:
        return preferences.hitbox;
    case Toggle::Focus:
        return preferences.focus;
    case Toggle::Fire:
        return preferences.fire;
    case Toggle::QuickInfo:
        return preferences.quickInfo;
    case Toggle::AutoCollect:
        return preferences.autoCollect;
    case Toggle::Fps:
        return preferences.fps;
    case Toggle::Rank:
        return preferences.rank;
    case Toggle::PerformanceLog:
        return preferences.performanceLog;
    }
    __builtin_unreachable();
}
unsigned char &ContentValue(Content setting)
{
    switch (setting)
    {
    case Content::Language:
        return preferences.language;
    case Content::Graphics:
        return preferences.graphics;
    case Content::Sound:
        return preferences.sound;
    case Content::Sprites:
        return preferences.sprites;
    }
    __builtin_unreachable();
}
} // namespace
void CtrSettings::Load()
{
    FILE *input = fopen("settings3ds.cfg", "rb");
    if (!input)
        return;
    auto file = Encode(Preferences{});
    const size_t size = fread(&file, 1, sizeof(file), input);
    const bool trailing = fgetc(input) != EOF;
    fclose(input);
    if (trailing || !Valid(file, size))
        return;
    preferences.screen = static_cast<ScreenMode>(file.screen);
    preferences.bossBar = static_cast<BossBarStyle>(file.bossBar);
    preferences.hitbox = file.hitbox;
    preferences.focus = file.focus;
    preferences.fire = file.fire;
    preferences.quickInfo = file.quickInfo;
    preferences.autoCollect = file.autoCollect;
    preferences.fps = file.fps;
    preferences.rank = file.rank;
    preferences.practiceStopAfterSection = file.practiceStopAfterSection;
    preferences.performanceLog = file.performanceLog;
    preferences.language = file.language;
    preferences.graphics = file.graphics;
    preferences.sound = file.sound;
    preferences.sprites = file.sprites;
    preferences.allowBoost = file.allowBoost;
    preferences.catchUp = file.catchUp;
    preferences.gameplayBugFixes = file.gameplayBugFixes;
    preferences.logCategories =
        (file.logCategories[0] | file.logCategories[1] << 8) & ((1u << unsigned(TouhouCtr::Log::Category::Count)) - 1);
    TouhouCtr::Log::SetCategories(preferences.logCategories);
    preferences.bgm = file.bgm;
    preferences.sfx = file.sfx;
    bgmVolume = file.bgm;
    sfxVolume = file.sfx;
}
void CtrSettings::Save()
{
    const auto file = Encode(preferences);
    if (FILE *output = fopen("settings3ds.cfg", "wb"))
    {
        fwrite(&file, 1, sizeof(file), output);
        fclose(output);
    }
    CtrDisplay::Save();
}
void CtrSettings::Reset()
{
    preferences = Preferences{};
    CtrDiagnostics::SetPerformanceLog(false);
    TouhouCtr::Log::SetCategories(preferences.logCategories);
    bgmVolume = preferences.bgm;
    sfxVolume = preferences.sfx;
    CtrDisplay::Reset();
}
CtrSettings::BossBarStyle CtrSettings::BossBar()
{
    return preferences.bossBar;
}
void CtrSettings::ChangeBossBar(int direction, bool modernAvailable)
{
    constexpr BossBarStyle choices[] = {BossBarStyle::OG, BossBarStyle::Classic, BossBarStyle::Modern};
    int index = 0;
    for (int i = 0; i < 3; i++)
        if (choices[i] == preferences.bossBar)
            index = i;
    do
    {
        index = (index + direction + 3) % 3;
    } while (!modernAvailable && choices[index] == BossBarStyle::Modern);
    preferences.bossBar = choices[index];
}
CtrSettings::ContentPreferences CtrSettings::PreferredContent()
{
    return {preferences.language != 0, preferences.graphics != 0, preferences.sprites != 0};
}
CtrSettings::ContentPreferences CtrSettings::EffectiveContent()
{
    return replay && replay->content ? *replay->content : PreferredContent();
}
bool CtrSettings::English()
{
    return EffectiveContent().english;
}
bool CtrSettings::Retexture()
{
    return EffectiveContent().retexture;
}
bool CtrSettings::NewSprites()
{
    return EffectiveContent().newSprites;
}
int CtrSettings::SoundPack()
{
    return preferences.sound;
}
const char *CtrSettings::SoundPackName()
{
    constexpr const char *names[] = {"Original", "PCB", "IN", "SA"};
    return names[preferences.sound];
}
void CtrSettings::ChangeContent(Content setting, int direction)
{
    auto &value = ContentValue(setting);
    const int count = setting == Content::Sound ? 4 : 2;
    value = (value + direction + count) % count;
}
CtrSettings::ScreenMode CtrSettings::Mode()
{
    return preferences.screen;
}
const char *CtrSettings::ScreenModeName(ScreenMode mode)
{
    switch (mode)
    {
    case ScreenMode::Split:
        return "Split";
    case ScreenMode::TopOnly:
        return "Top Only";
    case ScreenMode::Original:
        return "OG";
    case ScreenMode::Count:
        break;
    }
    return "";
}
void CtrSettings::ChangeMode(int direction)
{
    constexpr int count = int(ScreenMode::Count);
    preferences.screen = static_cast<ScreenMode>((int(preferences.screen) + direction + count) % count);
}
int CtrSettings::BgmVolume()
{
    return bgmVolume.load(std::memory_order_relaxed);
}
int CtrSettings::SfxVolume()
{
    return sfxVolume.load(std::memory_order_relaxed);
}
void CtrSettings::ChangeVolume(bool music, int direction)
{
    auto &volume = music ? bgmVolume : sfxVolume;
    auto &preference = music ? preferences.bgm : preferences.sfx;
    preference = std::clamp(volume.load() + direction * 10, 0, preferences.allowBoost ? 200 : 100);
    volume = preference;
}
bool CtrSettings::Enabled(Toggle setting)
{
    return ToggleValue(setting);
}
void CtrSettings::ChangeToggle(Toggle setting)
{
    auto &value = ToggleValue(setting);
    value = !value;
    if (setting == Toggle::AllowBoost && !value)
    {
        ChangeVolume(true, 0);
        ChangeVolume(false, 0);
    }
    if (setting == Toggle::PerformanceLog)
    {
        CtrDiagnostics::SetPerformanceLog(value);
        Save();
    }
}
bool CtrSettings::PracticeStopAfterSection()
{
    return preferences.practiceStopAfterSection;
}
void CtrSettings::SetPracticeStopAfterSection(bool enabled)
{
    preferences.practiceStopAfterSection = enabled;
    Save();
}
bool CtrSettings::CollectAtTop(int power, float y)
{
    return y < 128.f && (power >= 128 || (replay ? replay->autoCollect : preferences.autoCollect));
}
void CtrSettings::ReplayCollection(bool always)
{
    // POC identifies an early native replay. Otherwise the unmarked file
    // uses retail defaults; early native Full Power files have no distinct marker.
    std::optional<ContentPreferences> content;
    if (!always)
        content = ContentPreferences{false, false, false};
    replay = ReplayConfiguration{always, content, false, !always};
}
void CtrSettings::EndReplayCollection()
{
    replay.reset();
}
void CtrSettings::ReplayOptions(unsigned flags)
{
    replay = ReplayConfiguration{(flags & 1) != 0,
                                 ContentPreferences{(flags & 2) != 0, (flags & 4) != 0, (flags & 8) != 0},
                                 (flags & ReplayGameplayBugFixes) != 0,
                                 (flags & ReplayCorrectedDialogueWait) != 0};
}
bool CtrSettings::CorrectedDialogueWait()
{
    return !replay || replay->correctedDialogueWait;
}
bool CtrSettings::RequiresCorrectedDialogueAsset()
{
    return replay && replay->correctedDialogueWait && replay->content && replay->content->english;
}
void CtrSettings::BeginRun(bool automatic)
{
    runGameplayBugFixes = !automatic && preferences.gameplayBugFixes;
}
bool CtrSettings::GameplayBugFixes()
{
    return replay ? replay->gameplayBugFixes : runGameplayBugFixes;
}
bool CtrSettings::LogCategory(unsigned category)
{
    return preferences.logCategories & (1u << category);
}
void CtrSettings::ToggleLogCategory(unsigned category)
{
    preferences.logCategories ^= 1u << category;
    TouhouCtr::Log::SetCategories(preferences.logCategories);
    Save();
}
