#pragma once
#include "animation/AnmVm.hpp"
#include <cstring>
#include <type_traits>

inline void CopyAnimation(AnmVm &destination, const AnmVm &source)
{
#if defined(__3DS__) && defined(__arm__) && !defined(__thumb__)
    // Bursts clone hundreds of animation VMs. Transfer eight aligned
    // words at a time on ARM11, then copy the remaining fields.
    static_assert(std::is_trivially_copyable_v<AnmVm> && alignof(AnmVm) >= 4);
    constexpr size_t chunk = 8 * sizeof(u32);
    auto *output = reinterpret_cast<unsigned char *>(&destination);
    const auto *input = reinterpret_cast<const unsigned char *>(&source);
    for (size_t i = 0; i < sizeof(AnmVm) / chunk; ++i)
    {
        asm volatile("ldmia %0!, {r2-r8, ip}\n\t"
                     "stmia %1!, {r2-r8, ip}"
                     : "+&r"(input), "+&r"(output)
                     :
                     : "r2", "r3", "r4", "r5", "r6", "r7", "r8", "ip", "memory");
    }
    std::memcpy(output, input, sizeof(AnmVm) % chunk);
#else
    destination = source;
#endif
}
