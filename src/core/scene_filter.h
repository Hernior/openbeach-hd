#pragma once
#include "core/zoom_filter.h"
#include <vector>
#if defined(__SSE2__) || defined(_M_X64)
#include <emmintrin.h>
#endif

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

#if defined(__SSE2__) || defined(_M_X64)
// Eight independent packed pixels. All intermediate channel values fit signed 16 bits.
template<bool rgb555>
inline void Filter8(const uint16_t* row, const uint16_t* above, const uint16_t* below, uint16_t* dst)
{
    using V = __m128i;
    const auto load = [](const uint16_t* p) { return _mm_loadu_si128(reinterpret_cast<const V*>(p)); };
    const auto val = [](short n) { return _mm_set1_epi16(n); };
    const auto add = [](V x, V y) { return _mm_add_epi16(x,y); };
    const auto sub = [](V x, V y) { return _mm_sub_epi16(x,y); };
    const auto hi = [](V x, V y) { return _mm_max_epi16(x,y); };
    const auto lo = [](V x, V y) { return _mm_min_epi16(x,y); };
    const auto gt = [](V x, V y) { return _mm_cmpgt_epi16(x,y); };
    const auto both = [](V x, V y) { return _mm_and_si128(x,y); };
    const auto either = [](V x, V y) { return _mm_or_si128(x,y); };
    const auto select = [&](V mask,V yes,V no) { return either(both(mask,yes),_mm_andnot_si128(mask,no)); };
    struct RGB { V r,g,b; };
    const auto unpack = [&](V x) {
        return RGB{both(_mm_srli_epi16(x,rgb555 ? 10 : 11),val(31)),
                both(_mm_srli_epi16(x,5),val(rgb555 ? 31 : 63)),both(x,val(31))};
    };
    const auto green = [](V x) { return _mm_srli_epi16(x,rgb555 ? 0 : 1); };
    const auto diff = [&](V x,V y) { return sub(hi(x,y),lo(x,y)); };
    const auto distance = [&](RGB x,RGB y) {
        return add(diff(x.r,y.r),add(diff(green(x.g),green(y.g)),diff(x.b,y.b)));
    };
    const V raw = load(row);
    const RGB c=unpack(raw), l=unpack(load(row-1)), r=unpack(load(row+1)), t=unpack(load(above)), b=unpack(load(below));
    const V contrast=hi(hi(distance(c,l),distance(c,r)),hi(distance(c,t),distance(c,b)));
    const V g=green(c.g);
    const V warm=both(both(gt(c.r,val(16)),gt(g,val(13))),
            both(gt(val(10),sub(c.r,c.b)),gt(add(lo(c.r,g),val(1)),c.b)));
    const V natural=either(warm,both(gt(g,val(6)),either(gt(sub(g,c.r),val(1)),gt(sub(c.b,c.r),val(2)))));
    const V smooth=both(natural,gt(val(7),contrast));
    const V sharpen=_mm_andnot_si128(natural,both(gt(hi(c.r,hi(g,c.b)),val(6)),both(gt(contrast,val(2)),gt(val(11),contrast))));
    if (!_mm_movemask_epi8(either(smooth,sharpen))) {
        _mm_storeu_si128(reinterpret_cast<V*>(dst),raw);
        return;
    }
    const V dx=distance(l,r), dy=distance(t,b);
    const V wx=gt(sub(dy,dx),val(2)), wy=gt(sub(dx,dy),val(2));
    const auto channel = [&](V center,V left,V right,V top,V bottom,short limit) {
        const V x=add(left,right), y=add(top,bottom), sum=add(x,y);
        const V four=_mm_slli_epi16(center,2);
        const V residual=sub(four,sum);
        const V delta=_mm_srai_epi16(add(residual,both(gt(val(0),residual),val(3))),2);
        const V low=lo(center,lo(lo(left,right),lo(top,bottom)));
        const V high=hi(center,hi(hi(left,right),hi(top,bottom)));
        const V detail=lo(high,hi(low,add(center,lo(val(limit),hi(val(static_cast<short>(-limit)),delta)))));
        const V base=add(four,sum);
        const V weighted=add(add(base,add(center,center)),add(both(wx,x),both(wy,y)));
        // floor(n/12) is exact for n <= 762 using the rounded-up reciprocal.
        const V soft=select(either(wx,wy),_mm_mulhi_epu16(add(weighted,val(6)),val(5462)),
                _mm_srli_epi16(add(base,val(4)),3));
        return select(smooth,soft,detail);
    };
    const V result=either(_mm_slli_epi16(channel(c.r,l.r,r.r,t.r,b.r,1),rgb555 ? 10 : 11),
            either(_mm_slli_epi16(channel(c.g,l.g,r.g,t.g,b.g,rgb555 ? 1 : 2),5),channel(c.b,l.b,r.b,t.b,b.b,1)));
    const V same=both(both(_mm_cmpeq_epi16(raw,load(row-1)),_mm_cmpeq_epi16(raw,load(row+1))),
            both(_mm_cmpeq_epi16(raw,load(above)),_mm_cmpeq_epi16(raw,load(below))));
    _mm_storeu_si128(reinterpret_cast<V*>(dst),select(_mm_andnot_si128(same,either(smooth,sharpen)),result,raw));
}
#endif

template<bool rgb555>
void Apply(uint16_t* pixels, int width, int height, int pitch)
{
    if (!pixels || width < 3 || height < 3 || pitch < width) return;
    // Preserve the original previous row; the next row is still unmodified. No full-frame copy.
    // The render thread reuses row storage across frames; no allocation at a steady resolution.
    thread_local std::vector<uint16_t> above, current;
    // Compare original rows including the one-pixel halo before reusing a filtered span.
    thread_local std::vector<uint16_t> previous, filtered;
    thread_local int lastWidth=0, lastHeight=0;
    const bool cache = static_cast<size_t>(width) * height <= 9000000u;
    const bool reuse = cache && width == lastWidth && height == lastHeight;
    if (cache) {
        previous.resize(static_cast<size_t>(width)*height);
        filtered.resize(previous.size());
    }
    lastWidth = cache ? width : 0;
    lastHeight = height;
    above.assign(pixels, pixels + width);
    current.resize(static_cast<size_t>(width));
    for (int y = 1; y < height - 1; ++y) {
        auto* row = pixels + y * pitch;
        const auto* below = row + pitch;
        std::copy_n(row, width, current.data());
        const size_t offset = static_cast<size_t>(y)*width;
        for (int start=1; start<width-1; start+=32) {
            const int end=std::min(start+32,width-1);
            const size_t bytes=static_cast<size_t>(end-start)*sizeof(uint16_t);
            if (reuse && !std::memcmp(current.data()+start-1,previous.data()+offset+start-1,bytes+4) &&
                    !std::memcmp(above.data()+start,previous.data()+offset-width+start,bytes) &&
                    !std::memcmp(below+start,previous.data()+offset+width+start,bytes)) {
                std::memcpy(row+start,filtered.data()+offset+start,bytes);
                continue;
            }
            int x=start;
#if defined(__SSE2__) || defined(_M_X64)
            for (; x+8<=end; x+=8) Filter8<rgb555>(current.data()+x,above.data()+x,below+x,row+x);
#endif
            for (; x<end; ++x)
                row[x] = Soften<rgb555>(current[x], current[x - 1], current[x + 1], above[x], below[x]);
            if (cache) std::memcpy(filtered.data()+offset+start,row+start,bytes);
        }
        if (cache) std::copy_n(above.data(),width,previous.data()+offset-width);
        above.swap(current);
    }
    if (cache) {
        std::copy_n(above.data(),width,previous.data()+static_cast<size_t>(height-2)*width);
        std::copy_n(pixels+(height-1)*pitch,width,previous.data()+static_cast<size_t>(height-1)*width);
    }
}

inline void Apply(uint16_t* pixels, int width, int height, int pitch, bool rgb555)
{
    if (rgb555) Apply<true>(pixels, width, height, pitch);
    else Apply<false>(pixels, width, height, pitch);
}
} // namespace obl::scene_filter
