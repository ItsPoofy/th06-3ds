#pragma once
struct MainMenu;
namespace CtrSelectionFlow
{
bool Update(MainMenu &menu);
void BeginTitleReturn(MainMenu &menu, int cursor);
bool UpdateTitleReturn(MainMenu &menu);
float TitleReturnOpacity();
bool ReturningToTitle();
bool TakeStartRequest();
bool Touch(int x, int y);
bool Confirming();
bool ReturnDelivered();
void Draw();
void Reset();
float ReturnProgress();
bool CharacterReady(const MainMenu &menu);
} // namespace CtrSelectionFlow
