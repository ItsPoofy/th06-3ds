#pragma once
#include "core/ZunMath.hpp"
#include "platform/3ds/rendering/SpriteVertex.hpp"
#include <touhou_ctr/PixelMath.hpp>

namespace CtrSpriteTransform
{
using TouhouCtr::RotationFor;
using TouhouCtr::RoundPixel;
using PixelGrid = TouhouCtr::PixelGrid<RoundPixel>;

// Only for viewport-sized positions whose four edges are nonnegative.
inline void RoundPositiveEdges(const ZunVec3 &pos, float halfWidth, float halfHeight, float &left, float &right,
                               float &top, float &bottom)
{
    constexpr float bias = 0x1p23f;
    left = (pos.x - halfWidth + bias) - bias;
    right = (pos.x + halfWidth + bias) - bias;
    top = (pos.y - halfHeight + bias) - bias;
    bottom = (pos.y + halfHeight + bias) - bias;
}


// A bullet usually keeps its heading and dimensions while moving. Cache
// just the local corners, leaving translation and clipping live each draw.
struct BulletShape
{
    float angle, width, height;
    ZunVec2 corners[4];

    void Update(float heading, float scaledWidth, float scaledHeight)
    {
        // Only nonzero rotations use this path, so zero initialization is invalid.
        if (angle == heading && width == scaledWidth && height == scaledHeight)
            return;
        angle = heading;
        width = scaledWidth;
        height = scaledHeight;
        const auto rotation = RotationFor(angle);
        const float halfWidth = RoundPixel(width * 0.5f);
        const float halfHeight = RoundPixel(height * 0.5f);
        const auto corner = [&](float x, float y) {
            x -= 0.5f;
            y -= 0.5f;
            return ZunVec2(x * rotation.cosine + y * rotation.sine, -x * rotation.sine + y * rotation.cosine);
        };
        corners[0] = corner(-halfWidth, -halfHeight);
        corners[1] = corner(halfWidth, -halfHeight);
        corners[2] = corner(-halfWidth, halfHeight);
        corners[3] = corner(halfWidth, halfHeight);
    }
};

// The engine's centered quad has corners (+/-halfSize.x,+/-halfSize.y,0).
// Reuse its two transformed axes across all four corners.
inline void QuadCorners(const ZunMatrix &matrix, const ZunVec3 &halfSize, ZunVec3 *corners)
{
    const ZunVec3 x(matrix.m[0][0] * halfSize.x, matrix.m[0][1] * halfSize.x, matrix.m[0][2] * halfSize.x);
    const ZunVec3 y(matrix.m[1][0] * halfSize.y, matrix.m[1][1] * halfSize.y, matrix.m[1][2] * halfSize.y);
    const ZunVec3 left = x * -1.f;
    corners[0] = left - y;
    corners[1] = x - y;
    corners[2] = left + y;
    corners[3] = x + y;
}

inline void TransformQuad(const ZunMatrix &matrix, const ZunVec3 &halfSize, CtrGraphics::SpriteVertex *vertices)
{
    ZunVec3 corners[4];
    QuadCorners(matrix, halfSize, corners);
    const ZunVec3 origin(matrix.m[3][0], matrix.m[3][1], matrix.m[3][2]);
    for (unsigned i = 0; i < 4; ++i)
        vertices[i].position = corners[i] + origin;
}

// Rendering-only specialization of ZunMatrix::Rotate(angle,0,0,1).
// Avoid building and multiplying a general 4x4 matrix for every bullet.
inline void RotateZ(ZunMatrix &matrix, float angle)
{
    const auto rotation = RotationFor(angle);
    const float c = rotation.cosine;
    const float s = rotation.sine;
    const float z = (1 - c) + c;
    for (auto &column : matrix.m)
    {
        const float x = column[0], y = column[1];
        column[0] = c * x - s * y;
        column[1] = s * x + c * y;
        column[2] *= z;
    }
}
}
