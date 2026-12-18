#include "graphics/LinearStretch.hpp"
#include <vector>
#ifdef __ARM_FEATURE_SIMD32
#include <arm_acle.h>
#endif

namespace
{
// SDL steps through the source in 16.16 fixed point and blends with 7-bit weights.
constexpr int PositionBits = 16;
constexpr int WeightBits = 7;
constexpr Uint32 WeightOne = 1u << WeightBits;
constexpr Uint32 HalfWeight = WeightOne / 2;
constexpr Uint32 EvenBytes = 0x00ff00ffu;

struct Sample
{
    int index;
    Uint32 weight; // Toward index + 1; zero never reads that pixel.
};

Uint32 Average(Uint32 a, Uint32 b)
{
#ifdef __ARM_FEATURE_SIMD32
    return __uhadd8(a, b);
#else
    return (a & b) + ((a ^ b) >> 1 & 0x7f7f7f7fu);
#endif
}

// Two channels share each multiply: a weighted channel stays below 1 << 15.
Uint32 Blend(Uint32 a, Uint32 b, Uint32 weight)
{
    if (weight == HalfWeight)
        return Average(a, b);
    const Uint32 keep = WeightOne - weight;
    const Uint32 even = ((a & EvenBytes) * keep + (b & EvenBytes) * weight) >> WeightBits & EvenBytes;
    const Uint32 odd = ((a >> 8 & EvenBytes) * keep + (b >> 8 & EvenBytes) * weight) >> WeightBits & EvenBytes;
    return even | odd << 8;
}

// Matches SDL's get_scaler_datas: positions before the first source pixel clamp to it,
// and positions past the second-to-last pixel clamp to the last one.
void PlaceSamples(int sourceCount, int count, std::vector<Sample> &samples)
{
    const int step = int((Uint32(sourceCount) << PositionBits) / Uint32(count));
    const Sint64 halfPixel = Sint64(1) << (PositionBits - 1);
    Sint64 position = ((Sint64(step) * halfPixel + halfPixel) >> PositionBits) - halfPixel;
    samples.resize(count);
    for (auto &sample : samples)
    {
        const int index = int(Uint32(position) >> PositionBits);
        if (position < 0)
            sample = {0, 0};
        else if (index > sourceCount - 2)
            sample = {sourceCount - 1, 0};
        else
            sample = {index, Uint32(position >> (PositionBits - WeightBits)) & (WeightOne - 1)};
        position += step;
    }
}

bool SupportedRect(const SDL_Surface &surface, const SDL_Rect &rect)
{
    return rect.x >= 0 && rect.y >= 0 && rect.x + rect.w <= surface.w && rect.y + rect.h <= surface.h;
}
}

int LinearStretch(SDL_Surface *source, const SDL_Rect *sourceRect, SDL_Surface *destination,
                  const SDL_Rect *destinationRect)
{
    const SDL_Rect from = sourceRect ? *sourceRect : SDL_Rect{0, 0, source->w, source->h};
    const SDL_Rect to = destinationRect ? *destinationRect : SDL_Rect{0, 0, destination->w, destination->h};
    // SDL handles errors, locking and single-pixel sources.
    if (source->format->format != destination->format->format || source->format->BytesPerPixel != 4 ||
        source->format->format == SDL_PIXELFORMAT_ARGB2101010 || SDL_MUSTLOCK(source) ||
        SDL_MUSTLOCK(destination) || !SupportedRect(*source, from) || !SupportedRect(*destination, to) ||
        from.w < 2 || from.h < 2 || from.w > SDL_MAX_UINT16 || from.h > SDL_MAX_UINT16 ||
        to.w > SDL_MAX_UINT16 || to.h > SDL_MAX_UINT16)
        return SDL_SoftStretchLinear(source, sourceRect, destination, destinationRect);
    if (to.w <= 0 || to.h <= 0)
        return 0;

    static std::vector<Sample> columns, rows;
    PlaceSamples(from.w, to.w, columns);
    PlaceSamples(from.h, to.h, rows);
    const auto *sourcePixels = static_cast<const Uint8 *>(source->pixels) + from.y * source->pitch + from.x * 4;
    auto *destinationRow = static_cast<Uint8 *>(destination->pixels) + to.y * destination->pitch + to.x * 4;
    for (const auto &row : rows)
    {
        const auto *upper = reinterpret_cast<const Uint32 *>(sourcePixels + row.index * source->pitch);
        const auto *lower = row.weight ? upper + source->pitch / 4 : upper;
        auto *output = reinterpret_cast<Uint32 *>(destinationRow);
        destinationRow += destination->pitch;
        // A source exactly twice as wide samples column pairs at weight one half.
        if (from.w == 2 * to.w)
        {
            if (row.weight == HalfWeight)
                for (int x = 0; x < 2 * to.w; x += 2)
                    *output++ = Average(Average(upper[x], lower[x]), Average(upper[x + 1], lower[x + 1]));
            else if (row.weight == 0)
                for (int x = 0; x < 2 * to.w; x += 2)
                    *output++ = Average(upper[x], upper[x + 1]);
            else
                for (int x = 0; x < 2 * to.w; x += 2)
                    *output++ = Average(Blend(upper[x], lower[x], row.weight),
                                        Blend(upper[x + 1], lower[x + 1], row.weight));
            continue;
        }
        for (const auto &column : columns)
        {
            const int x = column.index;
            Uint32 left = upper[x];
            if (row.weight)
                left = Blend(left, lower[x], row.weight);
            if (column.weight)
            {
                Uint32 right = upper[x + 1];
                if (row.weight)
                    right = Blend(right, lower[x + 1], row.weight);
                left = Blend(left, right, column.weight);
            }
            *output++ = left;
        }
    }
    return 0;
}
