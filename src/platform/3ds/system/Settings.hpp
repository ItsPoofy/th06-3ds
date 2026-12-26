#pragma once
namespace CtrSettings
{
enum class ScreenMode
{
    Split,
    TopOnly,
    // The PC 640x480 frame at half scale on the top screen.
    Original,
    Count
};
enum class Toggle
{
    Hitbox,
    Focus,
    Fire,
    QuickInfo,
    AutoCollect,
    Fps,
    Rank,
    PerformanceLog,
    AllowBoost,
    CatchUp,
    GameplayBugFixes
};
enum class BossBarStyle
{
    OG = 0,
    Modern = 1,
    Classic = 2
};
BossBarStyle BossBar();
void ChangeBossBar(int direction, bool modernAvailable);
enum class Content
{
    Language,
    Graphics,
    Sound,
    Sprites
};
struct ContentPreferences
{
    bool english, retexture, newSprites;
};
ContentPreferences PreferredContent();
ContentPreferences EffectiveContent();
bool English();
bool Retexture();
bool NewSprites();
int SoundPack();
const char *SoundPackName();
void ChangeContent(Content setting, int direction);
void Load();
void Save();
void Reset();
ScreenMode Mode();
const char *ScreenModeName(ScreenMode mode);
void ChangeMode(int direction);
int BgmVolume();
int SfxVolume();
void ChangeVolume(bool bgm, int direction);
bool Enabled(Toggle setting);
void ChangeToggle(Toggle setting);
bool PracticeStopAfterSection();
void SetPracticeStopAfterSection(bool enabled);
bool CollectAtTop(int power, float y);
void ReplayCollection(bool always);
void EndReplayCollection();
void ReplayOptions(unsigned flags);
// Immutable for the duration of a run, overridden by replay metadata.
void BeginRun(bool automatic);
bool GameplayBugFixes();
constexpr unsigned ReplayGameplayBugFixes = 1u << 4;
constexpr unsigned ReplayCorrectedDialogueWait = 1u << 5;
bool CorrectedDialogueWait();
bool RequiresCorrectedDialogueAsset();
// The debug log categories, one bit per TouhouCtr::Log::Category.
bool LogCategory(unsigned category);
void ToggleLogCategory(unsigned category);
}
