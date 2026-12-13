#pragma once
struct MainMenu;
namespace CtrOptionActions
{
bool ChangeSound(int direction);
void ChangeLanguage(int direction);
bool ChangeGraphics(int direction);
void ChangeScreenMode(int direction);
bool ResetDefaults();
void OpenKeys(MainMenu &menu);
bool Leave(MainMenu &menu);
} // namespace CtrOptionActions
