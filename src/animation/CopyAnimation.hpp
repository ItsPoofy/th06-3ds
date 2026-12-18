#pragma once
#include "animation/AnmVm.hpp"
#include <touhou_ctr/BulletSpawn.hpp>

inline void CopyAnimation(AnmVm &destination, const AnmVm &source)
{
    TouhouCtr::CopySpriteAnimation<sizeof(AnmVm), sizeof(AnmVm)>(destination, source);
}
