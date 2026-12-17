#pragma once
#include "core/ZunMath.hpp"
#include <touhou_ctr/StageVisibility.hpp>

namespace CtrStageVisibility
{
using Frustum = TouhouCtr::Frustum<ZunVec3>;
inline bool Visible(const ZunMatrix &clip, ZunVec3 origin, ZunVec3 size)
{
    return Frustum(clip).Visible(origin, size);
}
}
