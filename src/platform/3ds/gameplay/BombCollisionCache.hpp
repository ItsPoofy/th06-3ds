#pragma once
#include <cstddef>
#include <touhou_ctr/CollisionBounds.hpp>

namespace CtrCollision
{
struct BombBounds : TouhouCtr::RectangleBands<16, 7, 64, 8>
{
    template <class Projectile, std::size_t N> void Prepare(const Projectile (&projectiles)[N])
    {
        static_assert(N <= 16);
        count = 0;
        for (const auto &p : projectiles)
            if (p.sizeX != 0)
            {
                active[count++] = {p.posX - p.sizeX / 2.f, p.posY - p.sizeY / 2.f, p.posX + p.sizeX / 2.f,
                                   p.posY + p.sizeY / 2.f};
            }
        Index();
    }
};
} // namespace CtrCollision
