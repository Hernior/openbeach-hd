#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <optional>
#include <string_view>
#include <vector>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

// Presentation-only 2x scaling of packed RGB samples. A 32-bit source word can carry unrelated high bits;
// only the low 16 bits are read. No source pixels are modified.
namespace obl::zoom_filter {

enum class Mode { Legacy, Nearest, Adaptive };

constexpr std::optional<Mode> Parse(std::string_view value)
{
    if (value == "legacy") return Mode::Legacy;
    if (value == "nearest") return Mode::Nearest;
    if (value == "adaptive") return Mode::Adaptive;
    return std::nullopt;
}

constexpr const char* Name(Mode mode)
{
    switch (mode) {
    case Mode::Nearest: return "nearest";
    case Mode::Legacy: return "legacy";
    default: return "adaptive";
    }
}

template<bool rgb555> inline uint16_t Average(uint16_t a, uint16_t b)
{
    constexpr uint16_t mask = rgb555 ? 0x7bde : 0xf7de;
    // Average without carries between packed color channels.
    return static_cast<uint16_t>((a & b) + (((a ^ b) & mask) >> 1));
}

template<bool rgb555> inline bool Near(uint16_t a, uint16_t b)
{
    if (a == b) return true;
    constexpr int redShift = rgb555 ? 10 : 11;
    constexpr int greenShift = rgb555 ? 5 : 6;
    const int red = std::abs(static_cast<int>((a >> redShift) & 31) - static_cast<int>((b >> redShift) & 31));
    const int green = std::abs(static_cast<int>((a >> greenShift) & 31) - static_cast<int>((b >> greenShift) & 31));
    const int blue = std::abs(static_cast<int>(a & 31) - static_cast<int>(b & 31));
    // Compare on a common five-bit scale: small gradients may be mixed but distinct objects stay separate.
    return red + green + blue <= 6;
}

template<bool rgb555> inline uint16_t Corner(uint16_t center, uint16_t a, uint16_t b, bool nearA, bool nearB, bool diagonal)
{
    if (nearA && nearB) return Average<rgb555>(center, Average<rgb555>(a, b));
    if (nearA) return Average<rgb555>(center, a);
    if (nearB) return Average<rgb555>(center, b);
    // Two matching neighbors on a diagonal can soften a stair-step without blurring the whole edge.
    if (diagonal && Near<rgb555>(a, b)) return Average<rgb555>(center, Average<rgb555>(a, b));
    return center;
}

#if defined(__SSE2__) || defined(_M_X64)
// Eight packed samples at a time. Channel differences fit in signed 16-bit lanes.
template<bool rgb555> inline __m128i Near8(__m128i a, __m128i b)
{
    const auto delta = [=](int shift) {
        const auto mask = _mm_set1_epi16(31);
        const auto x = _mm_and_si128(_mm_srl_epi16(a, _mm_cvtsi32_si128(shift)), mask);
        const auto y = _mm_and_si128(_mm_srl_epi16(b, _mm_cvtsi32_si128(shift)), mask);
        return _mm_sub_epi16(_mm_max_epi16(x, y), _mm_min_epi16(x, y));
    };
    const auto sum = _mm_add_epi16(delta(0), _mm_add_epi16(delta(rgb555 ? 10 : 11), delta(rgb555 ? 5 : 6)));
    return _mm_cmplt_epi16(sum, _mm_set1_epi16(7));
}

inline __m128i Select8(__m128i mask, __m128i yes, __m128i no)
{
    return _mm_or_si128(_mm_and_si128(mask, yes), _mm_andnot_si128(mask, no));
}

template<bool rgb555> inline __m128i Corner8(__m128i e, __m128i a, __m128i b, __m128i na, __m128i nb, __m128i blocked)
{
    const auto average = [](__m128i x, __m128i y) {
        const auto mask = _mm_set1_epi16(static_cast<short>(rgb555 ? 0x7bde : 0xf7de));
        return _mm_add_epi16(_mm_and_si128(x, y), _mm_srli_epi16(_mm_and_si128(_mm_xor_si128(x, y), mask), 1));
    };
    const auto both = _mm_or_si128(_mm_and_si128(na, nb), _mm_andnot_si128(blocked, Near8<rgb555>(a, b)));
    const auto single = Select8(na, a, Select8(nb, b, e));
    return average(e, Select8(_mm_xor_si128(na, nb), single, Select8(both, average(a, b), e)));
}
#endif

template<bool rgb555, bool adaptive, class Pixel>
void Upscale(const Pixel* src, int srcStride, uint8_t* dst, size_t pitchBytes, int outWidth, int outHeight)
{
    const int width = outWidth / 2, height = outHeight / 2;
    for (int y = 0; y < height; ++y) {
        const auto* row = src + static_cast<ptrdiff_t>(y) * srcStride;
        const auto* above = y > 0 ? row - srcStride : row;
        const auto* below = y + 1 < height ? row + srcStride : row;
        auto* out0 = dst + static_cast<size_t>(y) * 2 * pitchBytes;
        auto* out1 = out0 + pitchBytes;
        for (int x = 0; x < width; ++x) {
#if defined(__SSE2__) || defined(_M_X64)
            if constexpr (adaptive && sizeof(Pixel) == 2) {
                if (x > 0 && width - x > 8) {
                    const auto read = [](const Pixel* p) { return _mm_loadu_si128(reinterpret_cast<const __m128i*>(p)); };
                    const auto e = read(row + x), b = read(above + x), h = read(below + x);
                    const auto d = read(row + x - 1), f = read(row + x + 1);
                    const auto nd = Near8<rgb555>(e, d), nf = Near8<rgb555>(e, f);
                    const auto blocked = _mm_or_si128(Near8<rgb555>(b, h), Near8<rgb555>(d, f));
                    const auto write = [&](uint8_t* dest, __m128i v) {
                        const auto nv = Near8<rgb555>(e, v);
                        const auto l = Corner8<rgb555>(e, v, d, nv, nd, blocked);
                        const auto r = Corner8<rgb555>(e, v, f, nv, nf, blocked);
                        auto* ptr = reinterpret_cast<__m128i*>(dest + static_cast<size_t>(x) * 4);
                        _mm_storeu_si128(ptr, _mm_unpacklo_epi16(l, r));
                        _mm_storeu_si128(ptr + 1, _mm_unpackhi_epi16(l, r));
                    };
                    write(out0, b);
                    write(out1, h);
                    x += 7;
                    continue;
                }
            }
#endif
            const uint16_t e = static_cast<uint16_t>(row[x]);
            uint16_t top[2] = {e, e}, bottom[2] = {e, e};
            if constexpr (adaptive) {
                const uint16_t b = static_cast<uint16_t>(above[x]), h = static_cast<uint16_t>(below[x]);
                const uint16_t d = static_cast<uint16_t>(row[x > 0 ? x - 1 : x]);
                const uint16_t f = static_cast<uint16_t>(row[x + 1 < width ? x + 1 : x]);
                if (b != e || d != e || f != e || h != e) {
                    const bool nb = Near<rgb555>(e, b), nd = Near<rgb555>(e, d), nf = Near<rgb555>(e, f), nh = Near<rgb555>(e, h);
                    const bool diagonal = !Near<rgb555>(b, h) && !Near<rgb555>(d, f);
                    top[0] = Corner<rgb555>(e, b, d, nb, nd, diagonal);
                    top[1] = Corner<rgb555>(e, b, f, nb, nf, diagonal);
                    bottom[0] = Corner<rgb555>(e, h, d, nh, nd, diagonal);
                    bottom[1] = Corner<rgb555>(e, h, f, nh, nf, diagonal);
                }
            }
            std::memcpy(out0 + static_cast<size_t>(x) * 4, top, sizeof(top));
            std::memcpy(out1 + static_cast<size_t>(x) * 4, bottom, sizeof(bottom));
        }
        // An odd viewport can leave a single column after the doubled source. Extend the last sample, never the next row.
        if (outWidth & 1) {
            std::memcpy(out0 + static_cast<size_t>(outWidth - 1) * 2, out0 + static_cast<size_t>(outWidth - 2) * 2, 2);
            std::memcpy(out1 + static_cast<size_t>(outWidth - 1) * 2, out1 + static_cast<size_t>(outWidth - 2) * 2, 2);
        }
    }
    if (outHeight & 1)
        std::memcpy(dst + static_cast<size_t>(outHeight - 1) * pitchBytes, dst + static_cast<size_t>(outHeight - 2) * pitchBytes,
                static_cast<size_t>(outWidth) * 2);
}

// The source contains floor(outWidth/2) by floor(outHeight/2) native pixels. Strides and pitch can include padding.
// Legacy rendering is handled by the caller; the non-adaptive branch is a plain, full-color nearest-neighbor copy.
template<class Pixel>
void Upscale2x(const Pixel* src, int srcStride, uint8_t* dst, size_t pitchBytes, int outWidth, int outHeight, bool rgb555, Mode mode)
{
    if (!src || !dst || outWidth < 2 || outHeight < 2 || srcStride < outWidth / 2 ||
            pitchBytes < static_cast<size_t>(outWidth) * 2)
        return;
    if (mode == Mode::Adaptive) {
        if (rgb555)
            Upscale<true, true>(src, srcStride, dst, pitchBytes, outWidth, outHeight);
        else
            Upscale<false, true>(src, srcStride, dst, pitchBytes, outWidth, outHeight);
    } else {
        Upscale<true, false>(src, srcStride, dst, pitchBytes, outWidth, outHeight);
    }
}

// Blend packed channels independently; no carries between channels or transparent-key interpolation.
template<bool rgb555> inline uint16_t Blend(uint16_t a, uint16_t b, int weight)
{
    constexpr int redShift = rgb555 ? 10 : 11;
    constexpr int greenMask = rgb555 ? 31 : 63;
    const auto mix = [weight](int x, int y) { return (x * (100 - weight) + y * weight + 50) / 100; };
    return static_cast<uint16_t>((mix((a >> redShift) & 31, (b >> redShift) & 31) << redShift) |
            (mix((a >> 5) & greenMask, (b >> 5) & greenMask) << 5) | mix(a & 31, b & 31));
}

struct AxisSample {
    int first, next, weight;
};

// The horizontal transform is identical on every row and from frame to frame at the same size.
inline const std::vector<AxisSample>& HorizontalSamples(int width, int percent, int sourceWidth)
{
    thread_local std::vector<AxisSample> samples;
    thread_local int lastWidth = 0, lastPercent = 0, lastSourceWidth = 0;
    if (width != lastWidth || percent != lastPercent || sourceWidth != lastSourceWidth) {
        samples.resize(static_cast<size_t>(width));
        for (int x = 0; x < width; ++x) {
            const int sx = x * 100 / percent;
            samples[x] = {sx, std::min(sx + 1, sourceWidth - 1), x * 100 % percent * 100 / percent};
        }
        lastWidth = width;
        lastPercent = percent;
        lastSourceWidth = sourceWidth;
    }
    return samples;
}

// A connected, similarly colored neighborhood may contribute to the anchor pixel. A lone
// diagonal is not enough: this prevents color leaking across thin objects and checkerboard patterns.
template<bool rgb555>
inline uint16_t AdaptiveCell(uint16_t a, uint16_t b, uint16_t c, uint16_t d, int fx, int fy)
{
    const bool nb = Near<rgb555>(a, b), nc = Near<rgb555>(a, c);
    const bool nd = Near<rgb555>(a, d) && ((nb && Near<rgb555>(b, d)) || (nc && Near<rgb555>(c, d)));
    if (!nb && !nc) {
        // Three coherent neighbors describe a diagonal corner, not a vertical/horizontal edge.
        if (fx + fy > 100 && Near<rgb555>(b, c) && Near<rgb555>(b, d) && Near<rgb555>(c, d))
            return Blend<rgb555>(a, Average<rgb555>(b, c), (fx + fy - 100) / 2);
        return a;
    }
    // Substitute the anchor for disconnected samples; unpack and round once, symmetrically in X/Y.
    if (!nb) b = a;
    if (!nc) c = a;
    if (!nd) d = a;
    const int wa = (100 - fx) * (100 - fy), wb = fx * (100 - fy), wc = (100 - fx) * fy, wd = fx * fy;
    const auto channel = [&](int shift, int mask) {
        return (((a >> shift) & mask) * wa + ((b >> shift) & mask) * wb +
                ((c >> shift) & mask) * wc + ((d >> shift) & mask) * wd + 5000) / 10000;
    };
    constexpr int redShift = rgb555 ? 10 : 11;
    return static_cast<uint16_t>((channel(redShift, 31) << redShift) |
            (channel(5, rgb555 ? 31 : 63) << 5) | channel(0, 31));
}

// Native world pixels enlarged at non-integer ratios. Coordinates match the camera's inverse transform.
// Adaptive mode softens small gradients only; high-contrast edges stay crisp.
template<bool rgb555, class Pixel>
void ScaleFractional(const Pixel* src, int stride, uint16_t* dst, int pitch, int width, int height, int percent, bool adaptive)
{
    if (!src || !dst || width <= 0 || height <= 0 || percent <= 100 || percent >= 200 || pitch < width) return;
    const int sw = (width * 100 + percent - 1) / percent, sh = (height * 100 + percent - 1) / percent;
    if (stride < sw) return;
    const auto& samples = HorizontalSamples(width, percent, sw);
    for (int y = 0; y < height; ++y) {
        const int sy = y * 100 / percent, ny = std::min(sy + 1, sh - 1);
        const int fy = y * 100 % percent * 100 / percent;
        for (int x = 0; x < width; ++x) {
            const auto [sx, nx, fx] = samples[x];
            const uint16_t a = static_cast<uint16_t>(src[sy * stride + sx]);
            uint16_t result = a;
            if (adaptive) {
                const uint16_t b = static_cast<uint16_t>(src[sy * stride + nx]);
                const uint16_t c = static_cast<uint16_t>(src[ny * stride + sx]);
                const uint16_t d = static_cast<uint16_t>(src[ny * stride + nx]);
                result = AdaptiveCell<rgb555>(a, b, c, d, fx, fy);
            }
            dst[y * pitch + x] = result;
        }
    }
}

// A narrow transition at a fractional UI pixel edge, while exact integer scales keep pixel-art crisp.
// A transparent neighbor is never mixed with the glyph or panel background.
inline uint16_t SmoothKeyed(uint16_t a, uint16_t b, int weight, uint16_t key, bool rgb555)
{
    if (a == key || b == key || a == b || weight == 0) return a;
    // Limit transition width at high-contrast text and icon edges, but keep gentle gradients smooth.
    weight = std::clamp(weight, 0, 100);
    if (!(rgb555 ? Near<true>(a, b) : Near<false>(a, b))) weight = std::min(weight, 25);
    const uint16_t result = rgb555 ? Blend<true>(a, b, weight) : Blend<false>(a, b, weight);
    return result == key ? a : result;
}

} // namespace obl::zoom_filter
