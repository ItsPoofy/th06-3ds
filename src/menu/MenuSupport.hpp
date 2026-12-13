#pragma once
#include "gameplay/GameManager.hpp"
#ifdef __3DS__
#include "platform/3ds/menu/MenuTiming.hpp"
#include "practice/Session.hpp"
#endif
inline constexpr int MenuDuration(int nativeFrames)
{
#ifdef __3DS__
    return nativeFrames > CtrMenuTiming::Frames ? CtrMenuTiming::Frames : nativeFrames;
#else
    return nativeFrames;
#endif
}
inline bool CustomPracticeSelection()
{
#ifdef __3DS__
    return g_GameManager.isInPracticeMode && Practice::Current().Custom();
#else
    return false;
#endif
}
