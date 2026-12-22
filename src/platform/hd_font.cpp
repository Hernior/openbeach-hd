#include "game/ui/hd_text.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <map>
#include <tuple>

namespace obl::hd_text {
namespace {
using Key = std::tuple<unsigned, int, int, bool>;

// GDI uses a locally installed outline font. No font files, game artwork or platform fonts are distributed.
MaskPtr Build(unsigned codepoint, int width, int height, bool bold)
{
    if (codepoint > 0xffff || width <= 0 || height <= 0 || width > 64 || height > 64) return {};
    HDC dc = CreateCompatibleDC(nullptr);
    if (!dc) return {};
    const int w = width * kOversample, h = height * kOversample;
    HFONT font = CreateFontW(h, 0, 0, 0, bold ? FW_BOLD : FW_NORMAL, FALSE, FALSE, FALSE,
            DEFAULT_CHARSET, OUT_TT_ONLY_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Segoe UI");
    if (!font) {
        DeleteDC(dc);
        return {};
    }
    HGDIOBJ old = SelectObject(dc, font);
    MAT2 matrix{};
    matrix.eM11.value = matrix.eM22.value = 1;
    GLYPHMETRICS glyph{};
    TEXTMETRICW metrics{};
    const DWORD size = GetGlyphOutlineW(dc, codepoint, GGO_GRAY8_BITMAP, &glyph, 0, nullptr, &matrix);
    MaskPtr result;
    if (size != GDI_ERROR && size > 0 && GetTextMetricsW(dc, &metrics) && glyph.gmCellIncX > 0) {
        std::vector<uint8_t> coverage(size);
        if (GetGlyphOutlineW(dc, codepoint, GGO_GRAY8_BITMAP, &glyph, size, coverage.data(), &matrix) != GDI_ERROR) {
            auto mask = std::make_shared<Mask>();
            mask->width = w;
            mask->height = h;
            mask->alpha.resize(static_cast<size_t>(w) * h);
            const int pitch = (static_cast<int>(glyph.gmBlackBoxX) + 3) & ~3;
            const int top = metrics.tmAscent - glyph.gmptGlyphOrigin.y;
            const int sourceLeft = std::min<int>(0, glyph.gmptGlyphOrigin.x);
            const int sourceWidth = std::max<int>(glyph.gmCellIncX, glyph.gmptGlyphOrigin.x + static_cast<int>(glyph.gmBlackBoxX)) -
                    sourceLeft;
            const int sourceHeight = std::max<int>(1, metrics.tmHeight);
            for (int y = 0; y < h; ++y) {
                const int sy = y * sourceHeight / h - top;
                if (sy < 0 || sy >= static_cast<int>(glyph.gmBlackBoxY)) continue;
                for (int x = 0; x < w; ++x) {
                    const int sx = x * sourceWidth / w + sourceLeft - glyph.gmptGlyphOrigin.x;
                    if (sx < 0 || sx >= static_cast<int>(glyph.gmBlackBoxX)) continue;
                    const size_t index = static_cast<size_t>(sy) * pitch + sx;
                    if (index < coverage.size())
                        mask->alpha[y * w + x] = static_cast<uint8_t>(std::min(64, static_cast<int>(coverage[index])) * 255 / 64);
                }
            }
            result = std::move(mask);
        }
    }
    SelectObject(dc, old);
    DeleteObject(font);
    DeleteDC(dc);
    return result;
}
} // namespace

MaskPtr Rasterize(unsigned codepoint, int width, int height, bool bold)
{
    static std::map<Key, MaskPtr> cache;
    const Key key{codepoint, width, height, bold};
    if (const auto it = cache.find(key); it != cache.end()) return it->second;
    if (cache.size() >= 4096) cache.clear();
    return cache.emplace(key, Build(codepoint, width, height, bold)).first->second;
}

} // namespace obl::hd_text
#else
namespace obl::hd_text {
MaskPtr Rasterize(unsigned, int, int, bool) { return {}; }
} // namespace obl::hd_text
#endif
