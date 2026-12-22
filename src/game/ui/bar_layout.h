#pragma once

#include "core/zoom_filter.h"

#include <algorithm>
#include <array>
#include <vector>
#include <cstdint>
#include <optional>
#include <string>

// Where a presentation mod put the bottom bar (obl.gui.set_bar_offset, set_bar_visible and set_bar_width). The bar's widgets
// keep their layout positions when only offset is set: the picture is moved when it is drawn, and the pointer is moved back
// before the bar reads it. When width is set, MainItem's anchors are resolved for that width (clamped to the screen width).
// With nothing set, every function here leaves the game as it is. Presentation only; the simulation never reads it.
namespace obl::bar_layout {

struct State {
    int dx = 0, dy = 0;
    int width = 0; // 0: screen width; > 0: anchor width for MainItem (clamped to screen width)
    bool hidden = false;
    std::string owner; // the mod that set it last; the bar returns when that mod stops
};

inline State& Current()
{
    static State state;
    return state;
}

inline void Reset()
{
    Current() = {};
}

inline bool Overridden()
{
    const State& state = Current();
    return state.dx || state.dy || state.hidden || state.width > 0;
}

// The width MainItem's anchors resolve against: the requested width (never wider than the screen) or the screen width.
inline int LayoutWidth(int screenWidth)
{
    const int w = Current().width;
    return w > 0 ? std::min(w, screenWidth) : screenWidth;
}

// Presentation preference, independent of world zoom and mod ownership.
inline int& HudScale()
{
    static int percent = 100;
    return percent;
}

inline int& MenuScale()
{
    static int percent = -1;
    return percent;
}

struct HudGeometry {
    int width, height, nativeWidth, nativeHeight, scaledHeight, percent;
    int Top() const { return height - scaledHeight; }
    int NativeTop() const { return height - nativeHeight; }
    int SourceX(int x) const { return x * nativeWidth / width; }
    int SourceY(int y) const { return y * nativeHeight / scaledHeight; }
};

inline int ResolveScale(int scale, int height)
{
    if (scale != 0) return scale;
    return height >= 2160 ? 250 : height >= 1440 ? 200 : height >= 1080 ? 150 : height >= 900 ? 125 : 100;
}

inline int HudPreferredScale(int height)
{
    return ResolveScale(HudScale(), height);
}

inline int PreferredScale(int height)
{
    return ResolveScale(MenuScale() < 0 ? HudScale() : MenuScale(), height);
}

inline HudGeometry Hud(int width, int height)
{
    const int nativeHeight = width >= 800 ? 94 : 75;
    // A wide Full HD viewport has space for a larger HUD without reducing dialog or world space unnecessarily.
    const int scale = HudScale() == 0 && width >= 1920 && height >= 1080 && height < 1440 ? 175 : HudPreferredScale(height);
    // Preserve the wide legacy layout and avoid consuming more than a quarter of the viewport.
    for (int candidate : {250, 200, 175, 150, 125}) {
        if (candidate <= scale && width * 100 / candidate >= 800 && (nativeHeight * candidate + 99) / 100 <= height / 4)
            return {width, height, width * 100 / candidate, nativeHeight, (nativeHeight * candidate + 99) / 100, candidate};
    }
    return {width, height, width, nativeHeight, nativeHeight, 100};
}

inline int LayoutWidth(int width, int height)
{
    return LayoutWidth(Hud(width, height).nativeWidth);
}

inline int ScaledTrim(int width, int height, int trim)
{
    return (trim * Hud(width, height).percent + 99) / 100;
}

// Nearest sampling with the renderer's transparent color key. Pitches are in 16-bit pixels.
inline void ScalePixels(const HudGeometry& g, const uint16_t* src, int srcPitch, uint16_t* dst, int dstPitch, uint16_t key,
        int dx, int dy, bool smooth = false, bool rgb555 = false)
{
    if (!src || !dst) return;
    const int64_t left = dx, top = static_cast<int64_t>(g.Top()) + dy;
    const int x0 = static_cast<int>(std::clamp<int64_t>(left, 0, g.width));
    const int x1 = static_cast<int>(std::clamp<int64_t>(left + g.width, 0, g.width));
    const int y0 = static_cast<int>(std::clamp<int64_t>(top, 0, g.height));
    const int y1 = static_cast<int>(std::clamp<int64_t>(top + g.scaledHeight, 0, g.height));
    for (int y = y0; y < y1; ++y) {
        const uint16_t* row = src + g.SourceY(static_cast<int>(y - top)) * srcPitch;
        for (int x = x0; x < x1; ++x) {
            const int sx = g.SourceX(static_cast<int>(x - left));
            uint16_t pixel = row[sx];
            if (smooth && g.percent % 100 != 0) {
                const int fx = static_cast<int>((x - left) * g.nativeWidth % g.width * 100 / g.width);
                const int fy = static_cast<int>((y - top) * g.nativeHeight % g.scaledHeight * 100 / g.scaledHeight);
                const int nx = std::min(sx + 1, g.nativeWidth - 1);
                const int ny = std::min(g.SourceY(static_cast<int>(y - top)) + 1, g.nativeHeight - 1);
                const auto* next = src + ny * srcPitch;
                pixel = zoom_filter::SmoothKeyed(pixel, row[nx], std::max(0, fx - 50), key, rgb555);
                const uint16_t bottom = zoom_filter::SmoothKeyed(next[sx], next[nx], std::max(0, fx - 50), key, rgb555);
                pixel = zoom_filter::SmoothKeyed(pixel, bottom, std::max(0, fy - 50), key, rgb555);
            }
            if (pixel != key) dst[y * dstPitch + x] = pixel;
        }
    }
}

// A panel keeps its native widget coordinates. Painting and input share the same inverse transform.
// Unlike the bottom strip, the requested size is capped by both screen dimensions.
struct PanelRect {
    int left, top, right, bottom;
    int Width() const { return right - left; }
    int Height() const { return bottom - top; }
};

inline int FloorDivide(int n, int d)
{
    return n / d - (n % d < 0);
}

inline int CeilDivide(int n, int d)
{
    return n / d + (n % d > 0);
}

struct PanelGeometry {
    PanelRect native;
    int x, y, percent;
    int NativeX(int screenX) const { return native.left + FloorDivide((screenX - x) * 100, percent); }
    int NativeY(int screenY) const { return native.top + FloorDivide((screenY - y) * 100, percent); }
    int ScreenX(int nativeX) const { return x + CeilDivide((nativeX - native.left) * percent, 100); }
    int ScreenY(int nativeY) const { return y + CeilDivide((nativeY - native.top) * percent, 100); }
    void ToNative(int& screenX, int& screenY) const
    {
        // Preserve the engine's off-window mouse sentinel.
        if (screenX == -300 || screenY == -300 || percent == 100) return;
        screenX = NativeX(screenX);
        screenY = NativeY(screenY);
    }
};

inline PanelGeometry Panel(PanelRect native, int screenWidth, int screenHeight, int requested, bool center)
{
    PanelGeometry g{native, native.left, native.top, 100};
    if (requested <= 100 || native.Width() <= 0 || native.Height() <= 0) return g;
    g.percent = std::max(100, std::min({requested, screenWidth * 100 / native.Width(), screenHeight * 100 / native.Height()}));
    const int width = CeilDivide(native.Width() * g.percent, 100), height = CeilDivide(native.Height() * g.percent, 100);
    if (center) {
        g.x -= (width - native.Width()) / 2;
        g.y -= (height - native.Height()) / 2;
    }
    // Leave sliding or partly off-screen windows free to animate; fully visible ones must still fit.
    if (native.left >= 0 && native.right <= screenWidth) g.x = std::clamp(g.x, 0, std::max(0, screenWidth - width));
    if (native.top >= 0 && native.bottom <= screenHeight) g.y = std::clamp(g.y, 0, std::max(0, screenHeight - height));
    return g;
}

// The progress panel uses exactly the same dimensions as the cached sprite surface.
inline PanelRect ProgressNativeRect(int x, int y, int width, int height)
{
    return {x, y, x + width, y + height};
}

// The goal panel grows upwards from its native bottom edge, not into the enlarged HUD.
inline PanelGeometry ProgressPanel(PanelRect native, int width, int height)
{
    const auto hud = Hud(width, height);
    auto g = Panel(native, width, height, HudPreferredScale(height), false);
    if (g.percent > 100) {
        const int bottom = std::min(native.bottom, hud.Top());
        if (bottom > 0 && native.Height() > 0)
            g.percent = std::max(100, std::min(g.percent, bottom * 100 / native.Height()));
        if (g.percent == 100) return Panel(native, width, height, 100, false);
        g.y = std::max(0, bottom - CeilDivide(native.Height() * g.percent, 100));
    }
    return g;
}

inline constexpr int kProgressCollapsedOffset = 0x41;

inline PanelRect ProgressVisibleRect(const PanelGeometry& geometry, bool expanded)
{
    auto bounds = geometry.native;
    if (!expanded && geometry.percent > 100)
        bounds.top = std::min(bounds.bottom, bounds.top + kProgressCollapsedOffset);
    return bounds;
}

inline PanelRect Union(PanelRect a, PanelRect b)
{
    return {std::min(a.left, b.left), std::min(a.top, b.top), std::max(a.right, b.right), std::max(a.bottom, b.bottom)};
}

// The layer may include a drop-down extending outside the original panel.
inline void ScalePanelPixels(const PanelGeometry& g, PanelRect layer, const uint16_t* src, int srcPitch, uint16_t* dst,
        int dstPitch, int screenWidth, int screenHeight, uint16_t key, bool smooth = false, bool rgb555 = false)
{
    if (!src || !dst) return;
    const int left = std::clamp(g.ScreenX(layer.left), 0, screenWidth);
    const int right = std::clamp(g.ScreenX(layer.right), 0, screenWidth);
    const int top = std::clamp(g.ScreenY(layer.top), 0, screenHeight);
    const int bottom = std::clamp(g.ScreenY(layer.bottom), 0, screenHeight);
    if (right <= left || bottom <= top) return;

    // Cache the keyed layer, never the background or the destination surface.
    struct PanelCache {
        std::array<int, 11> layout{};
        std::vector<uint16_t> source, scaled;
    };
    thread_local PanelCache cache;
    const int w = right - left, h = bottom - top;
    constexpr int limit = 1024 * 1024;
    const bool reuse = smooth && g.percent % 100 != 0 && layer.Height() > 0 && layer.Width() > 0 &&
            layer.Width() <= limit / layer.Height() && w <= limit / h && srcPitch >= layer.Width();
    if (reuse) {
        const std::array<int, 11> layout{w, h, layer.Width(), layer.Height(), g.percent, left - g.x, top - g.y,
                g.native.left - layer.left, g.native.top - layer.top, key, rgb555};
        bool hit = cache.layout == layout;
        for (int y = 0; hit && y < layer.Height(); ++y)
            hit = std::equal(src + y * srcPitch, src + y * srcPitch + layer.Width(), cache.source.data() + y * layer.Width());
        if (hit) {
            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x) {
                    const auto pixel = cache.scaled[y * w + x];
                    if (pixel != key) dst[(top + y) * dstPitch + left + x] = pixel;
                }
            return;
        }
        cache.layout = {};
        cache.source.resize(layer.Width() * layer.Height());
        cache.scaled.resize(w * h);
        for (int y = 0; y < layer.Height(); ++y)
            std::copy_n(src + y * srcPitch, layer.Width(), cache.source.data() + y * layer.Width());
        cache.layout = layout;
    }
    for (int y = top; y < bottom; ++y) {
        const uint16_t* row = src + (g.NativeY(y) - layer.top) * srcPitch;
        for (int x = left; x < right; ++x) {
            const int sx = g.NativeX(x) - layer.left;
            uint16_t pixel = row[sx];
            if (smooth && g.percent % 100 != 0) {
                // Recover the exact fractional position from the same floor transform used for hit testing.
                const int fx = ((x - g.x) * 100 - (g.NativeX(x) - g.native.left) * g.percent) * 100 / g.percent;
                const int fy = ((y - g.y) * 100 - (g.NativeY(y) - g.native.top) * g.percent) * 100 / g.percent;
                const int nx = std::min(sx + 1, layer.Width() - 1);
                const int ny = std::min(g.NativeY(y) - layer.top + 1, layer.Height() - 1);
                const auto* next = src + ny * srcPitch;
                pixel = zoom_filter::SmoothKeyed(pixel, row[nx], std::max(0, fx - 25), key, rgb555);
                const uint16_t bottomPixel = zoom_filter::SmoothKeyed(next[sx], next[nx], std::max(0, fx - 25), key, rgb555);
                pixel = zoom_filter::SmoothKeyed(pixel, bottomPixel, std::max(0, fy - 25), key, rgb555);
            }
            if (reuse) cache.scaled[(y - top) * w + x - left] = pixel;
            if (pixel != key) dst[y * dstPitch + x] = pixel;
        }
    }
}

// How far a message balloon follows the ticker strip when a new width moves it: a scrolling one keeps its distance to the
// edge it entered from, a resting one stays at the left edge.
inline int BalloonShift(int oldLeft, int oldRight, int newLeft, int newRight, bool scrolling)
{
    return scrolling ? newRight - oldRight : newLeft - oldLeft;
}

// A point no widget of the bar contains.
inline constexpr int kNowhere = -(1 << 24);

// A screen point in the bar's layout coordinates; a hidden bar is nowhere under the pointer.
inline void ToBar(int& x, int& y)
{
    const State& state = Current();
    if (state.hidden) {
        x = y = kNowhere;
        return;
    }
    x -= state.dx;
    y -= state.dy;
}

inline void ToBar(int& x, int& y, const HudGeometry& g)
{
    if (g.percent == 100) {
        ToBar(x, y);
        return;
    }
    const State& state = Current();
    const int64_t localX = static_cast<int64_t>(x) - state.dx;
    const int64_t localY = static_cast<int64_t>(y) - state.dy - g.Top();
    if (state.hidden || localX < 0 || localX >= g.width || localY < 0 || localY >= g.scaledHeight) {
        x = y = kNowhere;
        return;
    }
    x = g.SourceX(static_cast<int>(localX));
    y = g.NativeTop() + g.SourceY(static_cast<int>(localY));
}

// The rows at the bottom of the screen the map leaves to the bar: none once the bar was moved or hidden, so the map shows
// wherever the bar is not.
inline int MapTrim(int barTrim)
{
    return Overridden() ? 0 : barTrim;
}

struct Blit {
    int dst[2]; // the screen point
    int src[4]; // left, top, right, bottom (exclusive) in a screen-sized picture of the bar
};

// The part of a screen-sized picture that stays on the screen when moved by (dx, dy); nullopt when none does.
inline std::optional<Blit> Clip(int width, int height, int dx, int dy)
{
    if (dx <= -width || dx >= width || dy <= -height || dy >= height) return std::nullopt;
    return Blit{{std::max(0, dx), std::max(0, dy)},
            {std::max(0, -dx), std::max(0, -dy), std::min(width, width - dx), std::min(height, height - dy)}};
}

} // namespace obl::bar_layout
