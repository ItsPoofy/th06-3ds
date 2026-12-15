#pragma once
#include "core/ZunMath.hpp"
#include <touhou_ctr/SpriteVertex.hpp>

namespace CtrGraphics
{
// Shared by the sprite batch and PICA's linear vertex arena.
using SpriteVertex = TouhouCtr::BasicSpriteVertex<ZunVec3, ZunVec2, u32>;
static_assert(TouhouCtr::IsSpriteVertex<SpriteVertex>());

inline void WriteRectangle(SpriteVertex *out, float left, float right, float top, float bottom, float z,
                           const ZunVec2 &uvStart, const ZunVec2 &uvEnd, u32 color)
{
    TouhouCtr::WriteRectangle(out, left, right, top, bottom, z, uvStart.x, uvStart.y, uvEnd.x, uvEnd.y, color);
}

// Vertex colors are swizzled on the CPU for the RGBA sprite shader.
inline u32 SpriteColor(u32 color)
{
    return TouhouCtr::SwapRedBlue(color);
}

template <class SourceVertex> inline void PackQuad(SpriteVertex *output, const SourceVertex *input, u32 color)
{
    const u32 rgba = SpriteColor(color);
    for (unsigned i = 0; i < 4; i++)
    {
        const auto &vertex = input[i];
        output[i] = {ZunVec3(vertex.position.x, vertex.position.y, vertex.position.z), vertex.textureUV, rgba};
    }
}
}
