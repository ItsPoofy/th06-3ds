#pragma once
#include <touhou_ctr/LayeredSlots.hpp>

namespace CtrBullets
{
template <std::size_t Capacity> using DrawOrder = TouhouCtr::LayeredSlots<Capacity, 4>;
}
