#pragma once
#include "core/zoom_filter.h"
#include <vector>

namespace obl::scene_filter {

// Work only with nearby colours, on a five-bit scale independent of 555/565 packing.
template<bool rgb555>
inline int Distance(uint16_t a, uint16_t b)
{
    constexpr int redShift = rgb555 ? 10 : 11;
    constexpr int greenShift = rgb555 ? 5 : 6;
    return std::abs(static_cast<int>((a >> redShift) & 31) - static_cast<int>((b >> redShift) & 31)) +
            std::abs(static_cast<int>((a >> greenShift) & 31) - static_cast<int>((b >> greenShift) & 31)) +
            std::abs(static_cast<int>(a & 31) - static_cast<int>(b & 31));
}

// Smooth subtle natural-colour variation along the more coherent axis; enhance mid-contrast structural details without halos.
// Strong boundaries and uniform areas do not change. Only presentation pixels are modified.
template<bool rgb555>
inline uint16_t Soften(uint16_t c, uint16_t l, uint16_t r, uint16_t t, uint16_t b)
{
    if (c == l && c == r && c == t && c == b) return c;
    constexpr int shift = rgb555 ? 10 : 11;
    const int red = (c >> shift) & 31, green = (c >> (rgb555 ? 5 : 6)) & 31, blue = c & 31;
    const bool natural = (green >= red + 2 && green >= 7) ||
            (blue >= red + 3 && green >= 7) || (red >= 17 && green >= 14 && red >= blue && green >= blue && red - blue <= 9);
    if (!natural && std::max({red, green, blue}) < 7) return c;
    const int contrast = std::max({Distance<rgb555>(c, l), Distance<rgb555>(c, r), Distance<rgb555>(c, t), Distance<rgb555>(c, b)});
    constexpr int mask = rgb555 ? 31 : 63;
    if (natural) {
        if (contrast > 6) return c;
        // Directional weighting preserves coherent sand, foliage and water detail better than an isotropic box blur.
        const int horizontal = Distance<rgb555>(l, r), vertical = Distance<rgb555>(t, b);
        const int wx = horizontal + 2 < vertical ? 2 : 1;
        const int wy = vertical + 2 < horizontal ? 2 : 1;
        const int weight = 2 * (wx + wy);
        const auto channel = [&](int s, int m) {
            return (((c >> s) & m) * weight + (((l >> s) & m) + ((r >> s) & m)) * wx +
                    (((t >> s) & m) + ((b >> s) & m)) * wy + weight) / (weight * 2);
        };
        return static_cast<uint16_t>((channel(shift, 31) << shift) | (channel(5, mask) << 5) | channel(0, 31));
    }
    // Local contrast enhancement on muted structural colors. Avoid changing deep shadows or strong edges.
    if (contrast < 3 || contrast > 10) return c;
    const auto channel = [&](int s, int m) {
        const int center = (c >> s) & m;
        const int left = (l >> s) & m, right = (r >> s) & m, top = (t >> s) & m, bottom = (b >> s) & m;
        const int lo = std::min({center, left, right, top, bottom});
        const int hi = std::max({center, left, right, top, bottom});
        const int limit = m == 63 ? 2 : 1;
        const int residual = (center * 4 - left - right - top - bottom) / 4;
        // Never invent a new channel extremum; this avoids halos on building edges and thin dark outlines.
        return std::clamp(center + std::clamp(residual, -limit, limit), lo, hi);
    };
    return static_cast<uint16_t>((channel(shift, 31) << shift) | (channel(5, mask) << 5) | channel(0, 31));
}

template<bool rgb555>
void Apply(uint16_t* pixels, int width, int height, int pitch)
{
    if (!pixels || width < 3 || height < 3 || pitch < width) return;
    // Preserve the original previous row; the next row is still unmodified. No full-frame copy.
    // The render thread reuses row storage across frames; no allocation at a steady resolution.
    thread_local std::vector<uint16_t> above, current;
    above.assign(pixels, pixels + width);
    current.resize(static_cast<size_t>(width));
    for (int y = 1; y < height - 1; ++y) {
        auto* row = pixels + y * pitch;
        const auto* below = row + pitch;
        std::copy_n(row, width, current.data());
        for (int x = 1; x < width - 1; ++x)
            row[x] = Soften<rgb555>(current[x], current[x - 1], current[x + 1], above[x], below[x]);
        above.swap(current);
    }
}

inline void Apply(uint16_t* pixels, int width, int height, int pitch, bool rgb555)
{
    if (rgb555) Apply<true>(pixels, width, height, pitch);
    else Apply<false>(pixels, width, height, pitch);
}
} // namespace obl::scene_filter
