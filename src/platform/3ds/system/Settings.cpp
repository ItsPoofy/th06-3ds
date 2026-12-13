#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include <atomic>
#include "platform/3ds/diagnostics/Performance.hpp"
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
    bool practiceStopAfterSection = true;
    unsigned char language = 1;
    unsigned char graphics = 0;
    unsigned char sound = 0;
    unsigned char sprites = 0;
    unsigned char bgm = 100;
    unsigned char sfx = 100;
};
Preferences preferences;
std::atomic_int bgmVolume{preferences.bgm};
std::atomic_int sfxVolume{preferences.sfx};
struct ReplayConfiguration
{
    bool autoCollect = false;
    std::optional<ContentPreferences> content;
};
std::optional<ReplayConfiguration> replay;
struct SettingsFile
{
    char magic[3];
    unsigned char version;
    unsigned char screen, bgm, sfx;
    unsigned char hitbox, focus, fire, quickInfo, autoCollect, fps;
    unsigned char language, graphics, sound, sprites, bossBar, rank, practiceStopAfterSection, performanceLog;
};
static_assert(sizeof(SettingsFile) == 21);
constexpr std::array<size_t, 10> FileSizes{0, 10, 11, 12, 13, 17, 18, 19, 20, 21};
SettingsFile Encode(const Preferences &value)
{
    SettingsFile file{};
    std::memcpy(file.magic, "THS", 3);
    file.version = 9;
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
    return file;
}
bool Valid(const SettingsFile &file, size_t size)
{
    if (std::memcmp(file.magic, "THS", 3) || file.version == 0 || file.version >= FileSizes.size() ||
        size != FileSizes[file.version])
        return false;
    const bool volumes = file.bgm <= 100 && file.sfx <= 100 && file.bgm % 10 == 0 && file.sfx % 10 == 0;
    const bool switches = file.hitbox < 2 && file.focus < 2 && file.fire < 2 && file.quickInfo < 2 &&
                          file.autoCollect < 2 && file.fps < 2 && file.rank < 2 && file.practiceStopAfterSection < 2 &&
                          file.performanceLog < 2;
    const bool content = file.language < 2 && file.graphics < 2 && file.sound < 4 && file.sprites < 2;
    return file.screen < int(ScreenMode::Count) && file.bossBar < 3 && volumes && switches && content;
}
bool &ToggleValue(Toggle setting)
{
    switch (setting)
    {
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
    CtrPerformance::SetEnabled(false);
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
    preference = std::clamp(volume.load() + direction * 10, 0, 100);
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
    if (setting == Toggle::PerformanceLog)
    {
        CtrPerformance::SetEnabled(value);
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
    replay = ReplayConfiguration{always, std::nullopt};
}
void CtrSettings::EndReplayCollection()
{
    replay.reset();
}
void CtrSettings::ReplayOptions(unsigned flags)
{
    replay =
        ReplayConfiguration{(flags & 1) != 0, ContentPreferences{(flags & 2) != 0, (flags & 4) != 0, (flags & 8) != 0}};
}
