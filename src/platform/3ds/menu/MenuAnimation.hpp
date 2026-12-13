#pragma once
#include "platform/3ds/menu/MenuTiming.hpp"
struct AnmVm;
namespace CtrMenuAnimation
{
inline constexpr float MainRestX(int row)
{
    return 448.f - row * 10;
}
void Advance(AnmVm &vm, CtrMenuTiming::Clock &clock, int fallbackFrames = 30);
}
