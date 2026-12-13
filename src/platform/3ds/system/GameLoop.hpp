#pragma once
#include "core/GameWindow.hpp"
namespace CtrGameLoop
{
void ResetClock();
void RequestClockReset();
RenderResult Render(GameWindow &window);
}
