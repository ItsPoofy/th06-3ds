#pragma once
#include "core/Supervisor.hpp"
namespace CtrMenuInput
{
inline void Press(unsigned button)
{
    g_CurFrameInput |= button;
    g_LastFrameInput &= ~button;
}
} // namespace CtrMenuInput
