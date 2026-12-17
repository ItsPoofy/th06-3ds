#pragma once
#include <citro3d.h>

namespace TouhouCtr
{
class FrameLifecycle;
}

struct AnmRawEntry;
struct AnmLoadedSprite;

namespace CtrGraphics
{
void PadBulletAtlas(C3D_Tex &texture, const AnmRawEntry &sheet, AnmLoadedSprite *sprites, bool reuse);
// Queue texture uploads before the first draw of a new frame.
void PromoteHotTextures(TouhouCtr::FrameLifecycle &frames);
}
