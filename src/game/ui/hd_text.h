#pragma once

#include "core/zoom_filter.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <utility>
#include <cstdint>
#include <memory>
#include <vector>

// The native widget coordinates and advances remain authoritative. A scalable glyph is painted into the native cache
// as a fallback, then replayed at the final panel size if the cached pixels have not been changed by another widget.
namespace obl::hd_text {

constexpr int kOversample = 4;
struct CoverageEntry {
    int width, height;
    std::vector<uint8_t> alpha;
};
struct Mask {
    int width = 0, height = 0;
    std::vector<uint8_t> alpha;
    // Only the presentation thread paints masks. Keep a bounded set of derived, color-independent coverages.
    mutable std::vector<CoverageEntry> coverage;
};
using MaskPtr = std::shared_ptr<const Mask>;
MaskPtr Rasterize(unsigned codepoint, int width, int height, bool bold);

struct Stamp {
    int x = 0, y = 0, width = 0, height = 0;
    uint16_t color = 0;
    MaskPtr mask;
    std::vector<uint16_t> before, after;
};

inline std::vector<uint16_t> Read(const uint16_t* pixels, int pitch, const Stamp& s)
{
    std::vector<uint16_t> result;
    result.reserve(static_cast<size_t>(s.width) * s.height);
    for (int y = 0; y < s.height; ++y)
        result.insert(result.end(), pixels + (s.y + y) * pitch + s.x, pixels + (s.y + y) * pitch + s.x + s.width);
    return result;
}

inline bool Matches(const uint16_t* pixels, int pitch, const Stamp& s)
{
    for (int y = 0; y < s.height; ++y)
        if (!std::equal(s.after.begin() + y * s.width, s.after.begin() + (y + 1) * s.width,
                    pixels + (s.y + y) * pitch + s.x))
            return false;
    return true;
}

inline bool Fits(const Stamp& s, int width, int height)
{
    return s.x >= 0 && s.y >= 0 && s.width > 0 && s.height > 0 && s.x <= width - s.width && s.y <= height - s.height;
}

inline bool Overlaps(const Stamp& a, const Stamp& b)
{
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

inline void Restore(uint16_t* pixels, int pitch, const Stamp& s)
{
    for (int y = 0; y < s.height; ++y)
        std::copy_n(s.before.data() + y * s.width, s.width, pixels + (s.y + y) * pitch + s.x);
}

// Crop in native glyph coordinates before caching; this is also valid for a partially visible scrolling label.
inline MaskPtr Crop(const MaskPtr& mask, int x, int y, int width, int height)
{
    if (!mask || x < 0 || y < 0 || width <= 0 || height <= 0 ||
            x + width > mask->width / kOversample || y + height > mask->height / kOversample) return {};
    if (x == 0 && y == 0 && width * kOversample == mask->width && height * kOversample == mask->height) return mask;
    auto result = std::make_shared<Mask>();
    result->width = width * kOversample;
    result->height = height * kOversample;
    result->alpha.resize(static_cast<size_t>(result->width) * result->height);
    for (int row = 0; row < result->height; ++row)
        std::copy_n(mask->alpha.data() + (y * kOversample + row) * mask->width + x * kOversample,
                result->width, result->alpha.data() + row * result->width);
    return result;
}

// Integrate exact fractional pixel areas instead of rounding each sample rectangle to whole mask pixels.
// The result is symmetric at non-integer scales and preserves the brightness of narrow strokes.
inline int Coverage(const Mask& mask, int x, int y, int width, int height)
{
    if (mask.width <= 0 || mask.height <= 0 || width <= 0 || height <= 0 ||
            x < 0 || x >= width || y < 0 || y >= height) return 0;
    const int l = x * mask.width, r = l + mask.width;
    const int t = y * mask.height, b = t + mask.height;
    int64_t sum = 0;
    for (int yy = t / height; yy <= (b - 1) / height; ++yy) {
        const int wy = std::min(b, (yy + 1) * height) - std::max(t, yy * height);
        for (int xx = l / width; xx <= (r - 1) / width; ++xx) {
            const int wx = std::min(r, (xx + 1) * width) - std::max(l, xx * width);
            sum += static_cast<int64_t>(mask.alpha[yy * mask.width + xx]) * wx * wy;
        }
    }
    const int64_t total = static_cast<int64_t>(mask.width) * mask.height * 255;
    return static_cast<int>((sum * 100 + total / 2) / total);
}

inline const std::vector<uint8_t>* CachedCoverage(const Mask& mask, int width, int height)
{
    constexpr size_t kMaxEntries = 4;
    constexpr size_t kMaxPixels = 4096;
    if (width <= 0 || height <= 0 || static_cast<size_t>(width) > kMaxPixels / static_cast<size_t>(height)) return nullptr;
    for (const auto& entry : mask.coverage)
        if (entry.width == width && entry.height == height) return &entry.alpha;
    if (mask.coverage.size() == kMaxEntries) mask.coverage.erase(mask.coverage.begin());
    auto& entry = mask.coverage.emplace_back(CoverageEntry{width, height, {}});
    entry.alpha.resize(static_cast<size_t>(width) * height);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            entry.alpha[y * width + x] = static_cast<uint8_t>(Coverage(mask, x, y, width, height));
    return &entry.alpha;
}

// Slightly increase partial coverage for compact UI text without altering the glyph bounds,
// fully opaque strokes, transparent pixels, or the cached geometric coverage.
inline constexpr int LegibleCoverage(int alpha, int height)
{
    return height <= 24 ? alpha + (alpha * (100 - alpha) + 125) / 250 : alpha;
}

// Compact glyphs share the same contrast curve, regardless of color or background.
inline constexpr auto kCompactCoverage = [] {
    std::array<uint8_t, 101> values{};
    for (int i = 0; i <= 100; ++i) values[i] = static_cast<uint8_t>(LegibleCoverage(i, 24));
    return values;
}();

inline void Paint(const Stamp& s, uint16_t* dst, int pitch, int screenWidth, int screenHeight, int left, int top, int width, int height,
        bool rgb555, bool keyed = false, uint16_t key = 0)
{
    if (!dst || !s.mask || width <= 0 || height <= 0) return;
    const auto* coverage = CachedCoverage(*s.mask, width, height);
    for (int y = std::max(0, top); y < std::min(screenHeight, top + height); ++y)
        for (int x = std::max(0, left); x < std::min(screenWidth, left + width); ++x) {
            const int alpha = coverage ? (*coverage)[(y - top) * width + x - left] : Coverage(*s.mask, x - left, y - top, width, height);
            if (alpha == 0) continue;
            auto& pixel = dst[y * pitch + x];
            if (keyed && pixel == key) {
                if (alpha >= 50) pixel = s.color;
            } else {
                const int contrastAlpha = height <= 24 ? kCompactCoverage[alpha] : alpha;
                const uint16_t mixed = rgb555 ? zoom_filter::Blend<true>(pixel, s.color, contrastAlpha)
                                              : zoom_filter::Blend<false>(pixel, s.color, contrastAlpha);
                // A blended pixel must not accidentally become the transparent colour key.
                pixel = keyed && mixed == key ? s.color : mixed;
            }
        }
}

// Remove an existing identical native stamp before drawing it again, so static text does not accumulate in its own background.
inline void Begin(std::vector<Stamp>& stamps, Stamp& s, uint16_t* pixels, int pitch)
{
    for (auto it = stamps.begin(); it != stamps.end(); ++it) {
        if (it->x == s.x && it->y == s.y && it->width == s.width && it->height == s.height && Matches(pixels, pitch, *it)) {
            Restore(pixels, pitch, *it);
            stamps.erase(it);
            break;
        }
    }
    s.before = Read(pixels, pitch, s);
}

inline void End(std::vector<Stamp>& stamps, Stamp s, const uint16_t* pixels, int pitch)
{
    s.after = Read(pixels, pitch, s);
    std::erase_if(stamps, [&](const Stamp& other) { return Overlaps(other, s); });
    if (stamps.size() < 8192) stamps.push_back(std::move(s));
}

inline void Copy(std::vector<Stamp>& dst, const std::vector<Stamp>& src, int width, int height, int dx, int dy)
{
    for (const auto& s : src)
        if (Fits(s, width, height)) {
            dst.push_back(s);
            dst.back().x += dx;
            dst.back().y += dy;
        }
}

// Works only on a disposable compositing layer. If another widget painted across a glyph, keep the native pixels.
inline std::vector<const Stamp*> Prepare(const std::vector<Stamp>& stamps, uint16_t* pixels, int pitch, int width, int height)
{
    std::vector<const Stamp*> ready;
    for (auto it = stamps.rbegin(); it != stamps.rend(); ++it) {
        if (!Fits(*it, width, height) || !Matches(pixels, pitch, *it)) continue;
        if (std::any_of(ready.begin(), ready.end(), [&](const Stamp* s) { return Overlaps(*s, *it); })) continue;
        Restore(pixels, pitch, *it);
        ready.push_back(&*it);
    }
    return ready;
}

} // namespace obl::hd_text
