#pragma once
#include <touhou_ctr/ScreenTypes.hpp>
namespace CtrSelectionArt
{
void RefreshLanguage();
bool Initialize();
void Shutdown();
const char *DifficultyName(int difficulty);
unsigned DifficultyColor(int difficulty, unsigned opacity = 255);
void Draw(const char *name, float x, float y, unsigned tint = 0xffffffff, bool centered = false, float scale = 1);
void DrawDigit(unsigned digit, float x, float y, float scale = 1, unsigned tint = 0xffffffff);
void DrawStage(int stage, int difficulty, float x, float y, bool centered = false);
void DrawStatus(const char *name, float x, float y, unsigned tint = 0xffffffff, bool centered = false,
                bool verticallyCentered = false);
void DrawStatusText(const char *text, int size, float x, float y, bool rightAligned = false, unsigned tint = 0xffffffff,
                    int fixedAdvance = 0);
void DrawStretched(const char *name, float x, float y, float width, float height, unsigned tint = 0xffffffff);
}
