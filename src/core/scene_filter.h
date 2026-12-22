#pragma once
#include "core/zoom_filter.h"
#include <vector>

namespace obl::scene_filter {

// A conservative cross filter for low-contrast natural colours. Strong boundaries, fine contrasting
// details and the outermost row/column remain untouched. Only presentation pixels are changed.
template<bool rgb555>
inline uint16_t Soften(uint16_t c, uint16_t l, uint16_t r, uint16_t t, uint16_t b)
{
    if (c == l && c == r && c == t && c == b) return c;
    constexpr int shift = rgb555 ? 10 : 11;
    const int red = (c >> shift) & 31, green = (c >> (rgb555 ? 5 : 6)) & 31, blue = c & 31;
    // Greens and teal water, plus muted warm sand; leave strong reds, neutral greys and dark outlines alone.
    const bool natural = (green >= red + 2 && green >= 7) ||
            (blue >= red + 3 && green >= 7) || (red >= 17 && green >= 14 && red >= blue && green >= blue && red - blue <= 9);
    if (!natural || !zoom_filter::Near<rgb555>(c, l) || !zoom_filter::Near<rgb555>(c, r) ||
            !zoom_filter::Near<rgb555>(c, t) || !zoom_filter::Near<rgb555>(c, b)) return c;
    // Equal weight for the four neighbours and the original centre; round each channel independently.
    constexpr int mask = rgb555 ? 31 : 63;
    const auto channel = [&](int s, int m) {
        return (((c >> s) & m) * 4 + ((l >> s) & m) + ((r >> s) & m) + ((t >> s) & m) + ((b >> s) & m) + 4) / 8;
    };
    return static_cast<uint16_t>((channel(shift, 31) << shift) | (channel(5, mask) << 5) | channel(0, 31));
}

template<bool rgb555>
void Apply(uint16_t* pixels, int width, int height, int pitch)
{
    if (!pixels || width < 3 || height < 3 || pitch < width) return;
    // Preserve the original previous row; the next row is still unmodified. No full-frame copy.
    std::vector<uint16_t> above(pixels, pixels + width), current(static_cast<size_t>(width));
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
