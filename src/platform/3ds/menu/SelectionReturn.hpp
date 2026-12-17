#pragma once
#include <touhou_ctr/ScreenTypes.hpp>
struct MainMenu;
namespace CtrSelectionReturn
{
void Begin(const MainMenu &menu, float infoX, float infoY);
void Advance();
int Frame();
int Source();
void Reset();
bool From(int state);
float Progress();
void DrawTopScene();
void DrawWeapons();
void DrawStageChoices();
void DrawTop(C3D_RenderTarget *top);
void DrawBottom(C3D_RenderTarget *bottom);
} // namespace CtrSelectionReturn
