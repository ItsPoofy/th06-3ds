#include "platform/3ds/menu/OptionActions.hpp"
#include "platform/3ds/system/Settings.hpp"
#include "platform/3ds/system/DisplaySettings.hpp"
#include "platform/3ds/menu/SelectionArt.hpp"
#include "platform/3ds/menu/Presentation.hpp"
#include "audio/SoundPlayer.hpp"
#include "platform/3ds/audio/SfxVoices.hpp"
#include "core/Supervisor.hpp"
#include "menu/MainMenu.hpp"
#include "animation/AnmManager.hpp"
#include "graphics/AsciiManager.hpp"
#include "core/FileSystem.hpp"
#include "core/i18n.hpp"
#include <cstring>
namespace
{
bool artworkChanged = false;
bool ReloadSounds()
{
    if (!g_SoundPlayer.audioDev)
        return true;
    if (!CtrSfx::BeginReload())
        return false;
    return g_SoundPlayer.InitSoundBuffers() == ZUN_SUCCESS && CtrSfx::Initialize(CtrSettings::SfxVolume());
}
} // namespace
bool CtrOptionActions::ChangeSound(int direction)
{
    CtrSettings::ChangeContent(CtrSettings::Content::Sound, direction);
    return ReloadSounds();
}
void CtrOptionActions::ChangeLanguage(int direction)
{
    CtrSettings::ChangeContent(CtrSettings::Content::Language, direction);
    CtrSelectionArt::RefreshLanguage();
    artworkChanged = true;
}
bool CtrOptionActions::ChangeGraphics(int direction)
{
    CtrSettings::ChangeContent(CtrSettings::Content::Graphics, direction);
    g_Supervisor.cfg.colorMode16bit = 0;
    artworkChanged = true;
    return CtrPresentation::RefreshMaterial();
}
void CtrOptionActions::ChangeScreenMode(int direction)
{
    CtrSettings::ChangeMode(direction);
    // OG mode selects different ASCII sheets under the retexture.
    artworkChanged = true;
}
bool CtrOptionActions::ResetDefaults()
{
    CtrSettings::Reset();
    if (!CtrPresentation::RefreshMaterial())
        return false;
    artworkChanged = true;
    CtrSelectionArt::RefreshLanguage();
    if (!ReloadSounds())
        return false;
    g_Supervisor.cfg.lifeCount = 2;
    g_Supervisor.cfg.bombCount = 3;
    g_Supervisor.cfg.colorMode16bit = 0;
    g_Supervisor.cfg.defaultDifficulty = NORMAL;
    return true;
}
void CtrOptionActions::OpenKeys(MainMenu &menu)
{
    menu.gameState = STATE_KEYCONFIG;
    menu.stateTimer = 0;
    menu.cursor = 0;
    for (auto &vm : menu.vm)
        vm.pendingInterrupt = 5;
    std::memcpy(menu.controlMapping, &g_ControllerMapping, sizeof(ControllerMapping));
    g_ControllerMapping.upButton = g_ControllerMapping.downButton = -1;
}
bool CtrOptionActions::Leave(MainMenu &menu)
{
    if (artworkChanged)
    {
        if (MainMenu::LoadTitleAnm(&menu) != ZUN_SUCCESS)
            return false;
        if (g_AnmManager->LoadAnm(ANM_FILE_ASCII, "data/ascii.anm", ANM_OFFSET_ASCII) != ZUN_SUCCESS ||
            g_AnmManager->LoadAnm(ANM_FILE_ASCIIS, "data/asciis.anm", ANM_OFFSET_ASCIIS) != ZUN_SUCCESS)
            return false;
        g_AsciiManager.InitializeVms();
        artworkChanged = false;
    }
    CtrSettings::Save();
    g_Supervisor.cfg.musicMode = WAV;
    g_Supervisor.cfg.playSounds = true;
    FileSystem::WriteDataToFile(TH_CONFIG_FILE, &g_Supervisor.cfg, sizeof(g_Supervisor.cfg));
    menu.gameState = STATE_MAIN_MENU;
    menu.stateTimer = 0;
    menu.cursor = 6;
    for (auto &vm : menu.vm)
        vm.pendingInterrupt = 2;
    return true;
}
