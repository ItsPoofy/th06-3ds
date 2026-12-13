#pragma once
#include <bit>
#include <cstddef>
#include <cstdint>

namespace CtrBullets
{
// The sprite script and height select a fixed layer for the lifetime of a bullet.
// Visit set bits from low to high to preserve blending order within each layer.
template <std::size_t Capacity> class DrawOrder
{
    static_assert(Capacity % 32 == 0);
    std::uint32_t layers[4][Capacity / 32];

  public:
    void Add(int group, unsigned index)
    {
        if (group >= 0)
            layers[group][index / 32] |= 1u << (index % 32);
    }

    void Remove(int group, unsigned index)
    {
        if (group >= 0)
            layers[group][index / 32] &= ~(1u << (index % 32));
    }

    template <class Draw> void Each(Draw draw) const
    {
        for (const auto &layer : layers)
        {
            for (unsigned word = 0; word < Capacity / 32; word++)
            {
                auto bits = layer[word];
                while (bits)
                {
                    draw(word * 32 + std::countr_zero(bits));
                    bits &= bits - 1;
                }
            }
        }
    }
};
}
