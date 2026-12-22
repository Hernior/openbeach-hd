#include "day_night_present.h"

#include <cstddef>
#include <cstring>
#include <vector>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

namespace obl::day_night {
namespace {

// Table lookup of one pixel. `shift` is the light level (level * 0x80 entries) added to every index with 16-bit wrap, as the game
// adds it in AX/SI/DX. The indices are not masked above the channel width (a set top bit of an RGB555 pixel reads the next run).
struct Tone {
    uint16_t r, g, b;
    uint16_t Sum() const { return static_cast<uint16_t>(r + g + b); }
};

template<bool k555> Tone Lookup(const uint16_t* tones, uint16_t pixel, uint16_t shift)
{
    const uint16_t ri = static_cast<uint16_t>((k555 ? pixel >> 10 : pixel >> 11) + shift);
    const uint16_t gi = static_cast<uint16_t>(((pixel >> 5) & (k555 ? 0x1f : 0x3f)) + shift);
    const uint16_t bi = static_cast<uint16_t>((pixel & 0x1f) + shift);
    return {tones[ri], tones[0x20 + gi], tones[(k555 ? 0x40 : 0x60) + bi]};
}

// Average of a pixel and its left neighbour, per channel, kept in 16-bit registers like the game: RGB555 adds the entries and halves
// the sum, RGB565 halves each red entry first.
template<bool k555> uint16_t Blend(const Tone& a, const Tone& b)
{
    uint16_t red;
    if (k555) {
        red = static_cast<uint16_t>(static_cast<uint16_t>(a.r + b.r) >> 1) & 0x7c00;
    } else {
        red = static_cast<uint16_t>((a.r >> 1) + (b.r >> 1)) & 0xf800;
    }
    const uint16_t blue = static_cast<uint16_t>(static_cast<uint16_t>(a.b + b.b) >> 1) & 0x1f;
    const uint16_t green = static_cast<uint16_t>(static_cast<uint16_t>(a.g + b.g) >> 1) & (k555 ? 0x3e0 : 0x7e0);
    return static_cast<uint16_t>(red + blue + green);
}

// Ease one- or two-level light transitions on similar surface colours. Use the centre pixel's colour
// for every tone lookup so no texture or shadow outline is copied across an edge.
template<bool k555> uint16_t SmoothLit(const Frame& f, const uint32_t* src, const uint8_t* light, int x, int width, int bias)
{
    const uint16_t color = static_cast<uint16_t>(src[x]);
    const int level = light[x + bias];
    const uint16_t center = Lookup<k555>(f.tones, color, static_cast<uint16_t>(level << 7)).Sum();
    if ((x == 0 || light[x+bias-1] == level) && (x+1 >= width || light[x+bias+1] == level)) return center;
    uint16_t nearby[2]{};
    int count = 0;
    for (int step : {-1, 1}) {
        const int n = x + step;
        if (n < 0 || n >= width) continue;
        const int diff = std::abs(static_cast<int>(light[n + bias]) - level);
        if (diff == 0 || diff > 2 || !zoom_filter::Near<k555>(color, static_cast<uint16_t>(src[n]))) continue;
        const uint16_t tone = Lookup<k555>(f.tones, color, static_cast<uint16_t>(light[n + bias] << 7)).Sum();
        if (zoom_filter::Near<k555>(center, tone)) nearby[count++] = tone;
    }
    if (!count) return center;
    const uint16_t target = count == 2 ? zoom_filter::Blend<k555>(nearby[0], nearby[1], 50) : nearby[0];
    return zoom_filter::Blend<k555>(center, target, 35);
}

inline void Store(uint8_t* row, int pixel, uint16_t value)
{
    std::memcpy(row + pixel * 2, &value, 2);
}

inline uint16_t Color(const uint32_t* p)
{
    return static_cast<uint16_t>(*p & 0xffff);
}

// A flat light run (including its two neighbours) needs no edge blending.
inline bool FlatLight(const uint8_t* light, int x, int width)
{
#if defined(__SSE2__) || defined(_M_X64)
    if (width - x < 16) return false;
    const auto levels = _mm_loadu_si128(reinterpret_cast<const __m128i*>(light + x));
    return _mm_movemask_epi8(_mm_cmpeq_epi8(levels, _mm_set1_epi8(static_cast<char>(light[x])))) == 0xffff &&
            (!x || light[x - 1] == light[x]) && (x + 16 == width || light[x + 16] == light[x]);
#else
    (void)light;
    (void)x;
    (void)width;
    return false;
#endif
}

// Zoom 0: one scene pixel becomes two columns (the blend with its left neighbour, then the plain tone) written to two rows.
// `shimmer` null: no horizontal jitter. `light` null: level 0.
template<bool k555> void PresentDoubled(const Frame& f, const uint8_t* shimmer, bool useLight, uint8_t* dest, uint32_t pitch)
{
    const int halfWidth = static_cast<int>(static_cast<uint32_t>(f.width) >> 1);
    const int rows = PresentedRows(f);
    const int stride = halfWidth * 2;
    int shimmerRow = 0;
    for (int y = 0; y < rows; ++y) {
        const uint32_t* src = f.scene + static_cast<std::ptrdiff_t>(y) * stride;
        const uint8_t* lightRow = useLight ? f.light + static_cast<std::ptrdiff_t>(y) * stride : nullptr;
        uint8_t* out0 = dest + static_cast<size_t>(y) * 2 * pitch;
        uint8_t* out1 = out0 + pitch;
        uint16_t lastBlended = 0;
        for (int x = 0; x < halfWidth; ++x) {
            int index = x;
            if (shimmer) index += shimmer[shimmerRow + ((x - halfWidth) & 0x1f)];
            // The light byte of the pixel itself colours its left neighbour's lookup and the next byte colours the pixel (the loop reads
            // the pair as one word at the pixel's own column).
            const uint16_t cur = Color(src + index);
            // The first scene pixel has no left neighbour: the cell before it is outside the buffer and differs per host. Other rows
            // start by blending with the end of the row above.
            const uint16_t prev = Color(y == 0 && index == 0 ? src : src + index - 1);
            const uint16_t curShift = useLight ? static_cast<uint16_t>(lightRow[x + 1] << 7) : 0;
            const uint16_t prevShift = useLight ? static_cast<uint16_t>(lightRow[x] << 7) : 0;
            const Tone c = Lookup<k555>(f.tones, cur, curShift);
            const Tone p = Lookup<k555>(f.tones, prev, prevShift);
            const uint16_t blended = Blend<k555>(c, p);
            const uint16_t plain = c.Sum();
            Store(out0, x * 2, blended);
            Store(out0, x * 2 + 1, plain);
            Store(out1, x * 2, blended);
            Store(out1, x * 2 + 1, plain);
            lastBlended = blended;
        }
        // The RGB565 light loop ends each row with a store of BX where the other loops store BX >> 16 (a slip in the game): the last
        // column of the first of the two rows shows the blended value instead of the plain tone.
        if (!k555 && useLight) Store(out0, halfWidth * 2 - 1, lastBlended);
        if (shimmer) {
            shimmerRow += kShimmerRowBytes;
            if (shimmerRow >= kShimmerBytes) shimmerRow = 0;
        }
    }
}

// Apply the same weather, heat shimmer and light lookup used by the plain column of the old doubled loop,
// then scale the tinted native image in both dimensions. The filter never sees depth or the HUD.
template<bool k555> void PresentFiltered(const Frame& f, const uint8_t* shimmer, bool useLight, uint8_t* dest, uint32_t pitch)
{
    const int halfWidth = f.width / 2, rows = PresentedRows(f);
    thread_local std::vector<uint16_t> native;
    native.resize(static_cast<size_t>(halfWidth) * rows);
    int shimmerRow = 0;
    for (int y = 0; y < rows; ++y) {
        const uint32_t* src = f.scene + static_cast<std::ptrdiff_t>(y) * f.width;
        const uint8_t* lightRow = useLight ? f.light + static_cast<std::ptrdiff_t>(y) * f.width : nullptr;
        auto* out = native.data() + static_cast<size_t>(y) * halfWidth;
        for (int x = 0; x < halfWidth; ++x) {
            if (useLight && f.smoothLighting && (x & 15) == 0 && FlatLight(lightRow + 1, x, halfWidth)) {
                const auto* table = f.tones + (lightRow[x + 1] << 7);
                for (int j = 0; j < 16; ++j)
                    out[x + j] = Lookup<k555>(table, Color(src + x + j), 0).Sum();
                x += 15;
                continue;
            }
            int index = x;
            if (shimmer) index += shimmer[shimmerRow + ((x - halfWidth) & 0x1f)];
            const uint16_t shift = useLight ? static_cast<uint16_t>(lightRow[x + 1] << 7) : 0;
            out[x] = useLight && f.smoothLighting ? SmoothLit<k555>(f, src, lightRow, x, halfWidth, 1)
                                                    : Lookup<k555>(f.tones, Color(src + index), shift).Sum();
        }
        if (shimmer) {
            shimmerRow += kShimmerRowBytes;
            if (shimmerRow >= kShimmerBytes) shimmerRow = 0;
        }
    }
    zoom_filter::Upscale2x(native.data(), halfWidth, dest, pitch, f.width, f.height - f.bottomTrim, k555, f.zoomFilter);
}

// Other zoom levels: 1:1, two scene pixels per loop pass. HeatWave jitters the pair's pixels independently (the first one reads shimmer
// entry `column + 1`, the second `column`).
template<bool k555> void PresentScaled(const Frame& f, const uint8_t* shimmer, bool useLight, uint8_t* dest, uint32_t pitch)
{
    const int rows = PresentedRows(f);
    int shimmerRow = 0;
    for (int y = 0; y < rows; ++y) {
        const uint32_t* src = f.scene + static_cast<std::ptrdiff_t>(y) * f.width;
        const uint8_t* lightRow = useLight ? f.light + static_cast<std::ptrdiff_t>(y) * f.width : nullptr;
        uint8_t* out = dest + static_cast<size_t>(y) * pitch;
        for (int x = 0; x < f.width; x += 2) {
            if (useLight && f.smoothLighting && (x & 15) == 0 && FlatLight(lightRow, x, f.width)) {
                const auto* table = f.tones + (lightRow[x] << 7);
                for (int j = 0; j < 16; ++j)
                    Store(out, x + j, Lookup<k555>(table, Color(src + x + j), 0).Sum());
                x += 14;
                continue;
            }
            int first = x, second = x + 1;
            if (shimmer) {
                first += shimmer[shimmerRow + (((x - f.width) & 0x1f) + 1)];
                second += shimmer[shimmerRow + ((x - f.width) & 0x1f)];
            }
            const uint16_t firstShift = useLight ? static_cast<uint16_t>(lightRow[x] << 7) : 0;
            const uint16_t secondShift = useLight ? static_cast<uint16_t>(lightRow[x + 1] << 7) : 0;
            if (useLight && f.smoothLighting) {
                Store(out, x, SmoothLit<k555>(f, src, lightRow, x, f.width, 0));
                Store(out, x + 1, SmoothLit<k555>(f, src, lightRow, x + 1, f.width, 0));
            } else {
                Store(out, x, Lookup<k555>(f.tones, Color(src + first), firstShift).Sum());
                Store(out, x + 1, Lookup<k555>(f.tones, Color(src + second), secondShift).Sum());
            }
        }
        if (shimmer) {
            shimmerRow += kShimmerRowBytes;
            if (shimmerRow >= kShimmerBytes) shimmerRow = 0;
        }
    }
}

} // namespace

Variant ChooseVariant(uint32_t curWeather, bool lightEffects)
{
    if (curWeather == 0) return Variant::NormalWeather;
    return lightEffects ? Variant::Lightmap : Variant::Plain;
}

int PresentedRows(const Frame& f)
{
    const int rows = f.height - f.bottomTrim;
    if (rows <= 0 || f.width <= 0) return 0;
    return f.doubled ? rows / 2 : rows;
}

bool ClearsLightBuffer(Variant variant, bool doubled)
{
    switch (variant) {
    case Variant::Lightmap: return true;
    case Variant::NormalWeather: return doubled;
    case Variant::Plain: return false;
    }
    return false;
}

void Present(Variant variant, const Frame& frame, uint8_t* dest, uint32_t pitchBytes)
{
    if (PresentedRows(frame) == 0 || (frame.doubled && (static_cast<uint32_t>(frame.width) >> 1) == 0)) return;
    const uint8_t* shimmer = variant == Variant::NormalWeather ? frame.shimmer : nullptr;
    const bool useLight = variant == Variant::Lightmap;
    if (frame.doubled && frame.zoomFilter != zoom_filter::Mode::Legacy) {
        if (frame.rgb555)
            PresentFiltered<true>(frame, shimmer, useLight, dest, pitchBytes);
        else
            PresentFiltered<false>(frame, shimmer, useLight, dest, pitchBytes);
    } else if (frame.doubled) {
        if (frame.rgb555)
            PresentDoubled<true>(frame, shimmer, useLight, dest, pitchBytes);
        else
            PresentDoubled<false>(frame, shimmer, useLight, dest, pitchBytes);
    } else {
        if (frame.rgb555)
            PresentScaled<true>(frame, shimmer, useLight, dest, pitchBytes);
        else
            PresentScaled<false>(frame, shimmer, useLight, dest, pitchBytes);
    }
}

} // namespace obl::day_night
