
#include "unit_test.h"

#include "game/ui/day_night_present.h"
#include "core/scene_filter.h"
#include "core/frame_meter.h"
#include "core/config.h"

#include <array>
#include <cstring>
#include <vector>

using namespace obl;
using namespace obl::day_night;

namespace {

constexpr int kLevels = 3;

// Level 0 is the identity (every channel entry is its own value, already shifted into place); level 1 turns every channel to 0;
// level 2 maps every channel to its maximum.
struct Tones {
    std::vector<uint16_t> words = std::vector<uint16_t>(kLevels * kToneTableWords);
    explicit Tones(bool rgb555)
    {
        const int greenBits = rgb555 ? 5 : 6;
        const int redShift = greenBits + 5;
        for (int level = 0; level < kLevels; ++level) {
            uint16_t* t = words.data() + level * kToneTableWords;
            for (int i = 0; i < 32; ++i) {
                t[i] = static_cast<uint16_t>(level == 0 ? i << redShift : level == 1 ? 0 : 31 << redShift);
                t[(rgb555 ? 0x40 : 0x60) + i] = static_cast<uint16_t>(level == 0 ? i : level == 1 ? 0 : 31);
            }
            for (int i = 0; i < (1 << greenBits); ++i) t[0x20 + i] = static_cast<uint16_t>(level == 0 ? i << 5 : level == 1 ? 0 : ((1 << greenBits) - 1) << 5);
        }
    }
};

// Scene words with one pixel of slack on each side (the loops read the left neighbour) and room for shimmer offsets.
struct Scene {
    std::vector<uint32_t> words;
    int width, height;
    Scene(int w, int h) : words(static_cast<size_t>(w) * h + 600, 0), width(w), height(h) {}
    uint32_t* Base() { return words.data() + 1; }
    uint32_t& At(int x, int y) { return Base()[y * width + x]; }
};

Frame MakeFrame(Scene& scene, const Tones& tones, bool rgb555, bool doubled)
{
    Frame f;
    f.width = scene.width;
    f.height = scene.height;
    f.rgb555 = rgb555;
    f.doubled = doubled;
    f.scene = scene.Base();
    f.tones = tones.words.data();
    return f;
}

uint16_t Out(const std::vector<uint8_t>& bytes, int x, int y, uint32_t pitch)
{
    uint16_t v;
    std::memcpy(&v, bytes.data() + y * pitch + x * 2, 2);
    return v;
}

} // namespace

OBL_TEST_CASE("day-night: plain tone is the identity with the identity table, 555 and 565")
{
    for (bool rgb555 : {true, false}) {
        const Tones tones(rgb555);
        Scene scene(4, 2);
        const uint16_t pixels[8] = {0x0000, 0x7fff, 0x1234, 0x0421, 0x03e0, 0x7c00, 0x001f, 0x0abc};
        for (int i = 0; i < 8; ++i) scene.Base()[i] = (0xdead0000u) | pixels[i]; // the depth half never reaches the output
        std::vector<uint8_t> out(2 * 4 * 2 + 16, 0xee);
        Present(Variant::Plain, MakeFrame(scene, tones, rgb555, false), out.data(), 8);
        for (int i = 0; i < 8; ++i) OBL_CHECK(Out(out, i % 4, i / 4, 8) == pixels[i]);
    }
}

OBL_TEST_CASE("day-night: the light buffer byte picks the tone level, pixel by pixel")
{
    const Tones tones(true);
    Scene scene(4, 1);
    for (int i = 0; i < 4; ++i) scene.Base()[i] = 0x7fff;
    const uint8_t light[8] = {0, 1, 0, 2, 0, 0, 0, 0};
    Frame f = MakeFrame(scene, tones, true, false);
    f.light = light;
    std::vector<uint8_t> out(8 + 8, 0);
    Present(Variant::Lightmap, f, out.data(), 8);
    OBL_CHECK(Out(out, 0, 0, 8) == 0x7fff);
    OBL_CHECK(Out(out, 1, 0, 8) == 0x0000);
    OBL_CHECK(Out(out, 2, 0, 8) == 0x7fff);
    OBL_CHECK(Out(out, 3, 0, 8) == 0x7fff); // level 2 maps to the maximum
}

OBL_TEST_CASE("day-night: zoom 0 doubles each pixel, blends with the left neighbour and repeats the row")
{
    const Tones tones(true);
    Scene scene(4, 2); // the first two scene columns of each row are used
    scene.Base()[-1] = 0x7fff; // outside the scene: must not reach the output
    scene.Base()[0] = 0x7c00; // red
    scene.Base()[1] = 0x001f; // blue
    Frame f = MakeFrame(scene, tones, true, true);
    std::vector<uint8_t> out(2 * 8 + 16, 0);
    Present(Variant::Plain, f, out.data(), 8);
    // Column 0: the first pixel has no left neighbour, so it blends with itself; the plain tone follows.
    OBL_CHECK(Out(out, 0, 0, 8) == 0x7c00);
    OBL_CHECK(Out(out, 1, 0, 8) == 0x7c00);
    // Column 1: half red of the left neighbour plus half blue.
    OBL_CHECK(Out(out, 2, 0, 8) == 0x3c0f);
    OBL_CHECK(Out(out, 3, 0, 8) == 0x001f);
    for (int x = 0; x < 4; ++x) OBL_CHECK(Out(out, x, 1, 8) == Out(out, x, 0, 8));
    OBL_CHECK(PresentedRows(f) == 1);
}

OBL_TEST_CASE("day-night: zoom 0 lightmap lights the pixel with the next byte and its neighbour with its own")
{
    const Tones tones(true);
    Scene scene(2, 2);
    scene.Base()[-1] = 0x7fff;
    scene.Base()[0] = 0x7fff;
    const uint8_t light[4] = {0, 1, 0, 0}; // pixel 0 sees byte 1 (black), its left neighbour byte 0
    Frame f = MakeFrame(scene, tones, true, true);
    f.light = light;
    std::vector<uint8_t> out(2 * 4 + 16, 0);
    Present(Variant::Lightmap, f, out.data(), 4);
    OBL_CHECK(Out(out, 1, 0, 4) == 0x0000); // plain tone of the black pixel
    OBL_CHECK(Out(out, 0, 0, 4) == 0x3def); // half of the lit left neighbour, 0x7fff halved per channel
}

OBL_TEST_CASE("day-night: the heat shimmer offsets the two pixels of a pair independently and the row advances and wraps")
{
    const Tones tones(true);
    Scene scene(4, 25);
    for (int y = 0; y < 25; ++y)
        for (int x = 0; x < 4; ++x) scene.At(x, y) = static_cast<uint32_t>(y * 4 + x + 1) << 4 & 0x7fff;
    std::vector<uint8_t> shimmer(kShimmerBytes, 0);
    for (int i = 0; i < 32; ++i) shimmer[i] = static_cast<uint8_t>(i % 3);
    Frame f = MakeFrame(scene, tones, true, false);
    f.shimmer = shimmer.data();
    std::vector<uint8_t> out(25 * 8 + 16, 0);
    Present(Variant::NormalWeather, f, out.data(), 8);
    // x = 0: column (0 - 4) & 31 = 28; the first pixel uses entry 29 (29 % 3 = 2) and reads scene pixel 2, the second entry 28 (1) and reads pixel 1 + 1.
    OBL_CHECK(Out(out, 0, 0, 8) == (scene.At(2, 0) & 0xffff));
    OBL_CHECK(Out(out, 1, 0, 8) == (scene.Base()[1 + 1] & 0xffff));
    // Row 24 reuses the first shimmer row after 24 advances (0x300 / 0x20).
    OBL_CHECK(Out(out, 0, 24, 8) == (scene.Base()[24 * 4 + 2] & 0xffff));
}

OBL_TEST_CASE("day-night: variant choice, presented rows and light buffer clean-up")
{
    OBL_CHECK(ChooseVariant(0, false) == Variant::NormalWeather);
    OBL_CHECK(ChooseVariant(0, true) == Variant::NormalWeather);
    OBL_CHECK(ChooseVariant(1, true) == Variant::Lightmap);
    OBL_CHECK(ChooseVariant(5, false) == Variant::Plain);
    OBL_CHECK(ClearsLightBuffer(Variant::Lightmap, false));
    OBL_CHECK(ClearsLightBuffer(Variant::Lightmap, true));
    OBL_CHECK(ClearsLightBuffer(Variant::NormalWeather, true));
    OBL_CHECK(!ClearsLightBuffer(Variant::NormalWeather, false));
    OBL_CHECK(!ClearsLightBuffer(Variant::Plain, true));
    Frame f;
    f.width = 8;
    f.height = 11;
    f.bottomTrim = 1;
    OBL_CHECK(PresentedRows(f) == 10);
    f.doubled = true;
    OBL_CHECK(PresentedRows(f) == 5);
    f.bottomTrim = 20;
    OBL_CHECK(PresentedRows(f) == 0);
    f.bottomTrim = 0;
    f.width = 0;
    OBL_CHECK(PresentedRows(f) == 0);
}

OBL_TEST_CASE("zoom filter: nearest preserves color, depth, odd edges and destination padding")
{
    for (bool rgb555 : {true, false}) {
        const uint16_t red = rgb555 ? 0x7c00 : 0xf800;
        const uint16_t green = rgb555 ? 0x03e0 : 0x07e0;
        const uint32_t src[]{0xdead0000u | red, 0xbeef0000u | green, 0xffffffffu, 0x1234001fu, 0x88880000u, 0xffffffffu};
        std::vector<uint8_t> out(6 * 12, 0xab);
        zoom_filter::Upscale2x(src, 3, out.data(), 12, 5, 5, rgb555, zoom_filter::Mode::Nearest);
        for (int y = 0; y < 5; ++y) {
            for (int x = 0; x < 5; ++x)
                OBL_CHECK(Out(out, x, y, 12) == static_cast<uint16_t>(src[(y < 2 ? 0 : 3) + (x < 2 ? 0 : 1)]));
            OBL_CHECK(out[y * 12 + 10] == 0xab && out[y * 12 + 11] == 0xab);
        }
        OBL_CHECK(out[60] == 0xab && src[0] == (0xdead0000u | red));
    }
}

OBL_TEST_CASE("zoom filter: adaptive reduces diagonal stair steps while keeping straight edges sharp")
{
    for (bool rgb555 : {true, false}) {
        const uint16_t white = rgb555 ? 0x7fff : 0xffff;
        const uint16_t red = rgb555 ? 0x7c00 : 0xf800;
        const uint16_t half = rgb555 ? 0x3def : 0x7bef;
        const uint16_t diagonal[]{white, white, 0, white, 0, 0, 0, 0, 0};
        std::vector<uint8_t> out(6 * 12, 0);
        zoom_filter::Upscale2x(diagonal, 3, out.data(), 12, 6, 6, rgb555, zoom_filter::Mode::Adaptive);
        OBL_CHECK(Out(out, 2, 2, 12) == half);
        OBL_CHECK(Out(out, 3, 3, 12) == 0);
        const uint16_t vertical[]{red, 0, red, 0};
        zoom_filter::Upscale2x(vertical, 2, out.data(), 12, 4, 4, rgb555, zoom_filter::Mode::Adaptive);
        for (int y = 0; y < 4; ++y)
            for (int x = 0; x < 4; ++x) OBL_CHECK(Out(out, x, y, 12) == (x < 2 ? red : 0));
        const uint16_t gradient[]{red, static_cast<uint16_t>(red - (rgb555 ? 0x800 : 0x1000))};
        zoom_filter::Upscale2x(gradient, 2, out.data(), 12, 4, 2, rgb555, zoom_filter::Mode::Adaptive);
        OBL_CHECK(Out(out, 1, 0, 12) != Out(out, 0, 0, 12));
    }
}

OBL_TEST_CASE("day-night: filtered zoom uses tinted native pixels in all weather variants")
{
    for (bool rgb555 : {true, false}) {
        const Tones tones(rgb555);
        const uint16_t white = rgb555 ? 0x7fff : 0xffff;
        for (const auto mode : {zoom_filter::Mode::Nearest, zoom_filter::Mode::Adaptive}) {
            Scene scene(4, 4);
            for (int i = 0; i < 16; ++i) scene.Base()[i] = 0xdead0000u | white;
            const uint8_t light[16] = {0, 1, 1, 0, 0, 1, 1, 0};
            std::vector<uint8_t> shimmer(kShimmerBytes, 0);
            auto f = MakeFrame(scene, tones, rgb555, true);
            f.zoomFilter = mode;
            f.light = light;
            f.shimmer = shimmer.data();
            f.bottomTrim = 2;
            std::vector<uint8_t> out(4 * 10, 0xab);
            for (auto variant : {Variant::Plain, Variant::NormalWeather, Variant::Lightmap}) {
                Present(variant, f, out.data(), 10);
                for (int y = 0; y < 2; ++y)
                    for (int x = 0; x < 4; ++x) OBL_CHECK(Out(out, x, y, 10) == (variant == Variant::Lightmap ? 0 : white));
                OBL_CHECK(out[8] == 0xab && out[20] == 0xab);
            }
        }
    }
    OBL_CHECK(zoom_filter::Parse("adaptive") == zoom_filter::Mode::Adaptive);
    OBL_CHECK(zoom_filter::Parse("nearest") == zoom_filter::Mode::Nearest);
    OBL_CHECK(zoom_filter::Parse("legacy") == zoom_filter::Mode::Legacy);
    OBL_CHECK(!zoom_filter::Parse("unknown"));
}

OBL_TEST_CASE("day-night: filtered nearest retains nonuniform light and shimmer sampling")
{
    const Tones tones(true);
    Scene scene(4, 2);
    scene.At(0, 0) = 0x7c00;
    scene.At(1, 0) = 0x001f;
    scene.At(2, 0) = 0x03e0;
    auto f = MakeFrame(scene, tones, true, true);
    f.zoomFilter = zoom_filter::Mode::Nearest;
    const uint8_t light[8] = {0, 1, 0};
    f.light = light;
    std::vector<uint8_t> out(16, 0);
    Present(Variant::Lightmap, f, out.data(), 8);
    OBL_CHECK(Out(out, 0, 0, 8) == 0 && Out(out, 1, 1, 8) == 0);
    OBL_CHECK(Out(out, 2, 0, 8) == 0x001f && Out(out, 3, 1, 8) == 0x001f);
    std::vector<uint8_t> shimmer(kShimmerBytes, 0);
    shimmer[30] = 2; // first native pixel reads the green sample
    f.shimmer = shimmer.data();
    Present(Variant::NormalWeather, f, out.data(), 8);
    OBL_CHECK(Out(out, 0, 0, 8) == 0x03e0 && Out(out, 1, 1, 8) == 0x03e0);
    OBL_CHECK(Out(out, 2, 0, 8) == 0x001f && Out(out, 3, 1, 8) == 0x001f);
}

OBL_TEST_CASE("zoom filter: fractional nearest matches map offsets and leaves padding intact")
{
    const uint32_t source[] = {0x1234001f, 0x1234f800, 0x123407e0, 0x1234ffff};
    for (const int percent : {125, 150, 175}) {
        uint16_t dest[12];
        for (auto& pixel : dest) pixel = 0xbeef;
        zoom_filter::ScaleFractional<false>(source, 2, dest, 4, 2, 2, percent, false);
        OBL_CHECK(dest[0] == 0x001f && dest[1] == 0x001f);
        OBL_CHECK(dest[4] == 0x001f && dest[5] == 0x001f);
        OBL_CHECK(dest[2] == 0xbeef && dest[6] == 0xbeef && dest[8] == 0xbeef);
        zoom_filter::ScaleFractional<false>(source, 2, dest, 4, 2, 2, percent, true);
        OBL_CHECK(dest[0] == 0x001f && dest[1] == 0x001f);
    }
}

OBL_TEST_CASE("scene_filter.softens_low_contrast_but_preserves_edges_and_padding")
{
    constexpr uint16_t green = (10 << 11) | (40 << 5) | 12;
    constexpr uint16_t nearby = (12 << 11) | (44 << 5) | 12;
    uint16_t pixels[12] = {nearby,nearby,nearby,0x1234, nearby,green,nearby,0x1234, nearby,nearby,nearby,0x1234};
    obl::scene_filter::Apply(pixels, 3, 3, 4, false);
    OBL_CHECK(pixels[5] != green && pixels[5] != nearby);
    OBL_CHECK(pixels[0] == nearby && pixels[3] == 0x1234 && pixels[7] == 0x1234 && pixels[11] == 0x1234);
    pixels[5] = green;
    pixels[6] = 0xf800;
    obl::scene_filter::Apply(pixels, 3, 3, 4, false);
    OBL_CHECK(pixels[5] == green && pixels[6] == 0xf800);
}

OBL_TEST_CASE("scene_filter.enhances_structural_midtones_without_overshoot")
{
    const auto gray = [](int v) { return static_cast<uint16_t>((v << 11) | (v * 2 << 5) | v); };
    const auto center = gray(15), low = gray(12), high = gray(16);
    const auto detail = obl::scene_filter::Soften<false>(center, low, low, low, high);
    OBL_CHECK(detail != center && detail <= high && detail >= low);
    OBL_CHECK(obl::scene_filter::Soften<false>(center, low, low, low, 0xffff) == center);
    const auto gray555 = [](int v) { return static_cast<uint16_t>((v << 10) | (v << 5) | v); };
    const auto detail555 = obl::scene_filter::Soften<true>(gray555(15), gray555(12), gray555(12), gray555(12), gray555(16));
    OBL_CHECK(detail555 != gray555(15) && detail555 <= gray555(16));
}

OBL_TEST_CASE("zoom filter: cached horizontal transform follows resolution and zoom changes")
{
    for (int width : {7, 9, 7}) {
        for (int percent : {125, 175, 150, 125}) {
            const int sw = (width * 100 + percent - 1) / percent;
            const auto& samples = zoom_filter::HorizontalSamples(width, percent, sw);
            OBL_CHECK_EQ(samples.size(), static_cast<size_t>(width));
            for (int x = 0; x < width; ++x) {
                OBL_CHECK_EQ(samples[x].first, x * 100 / percent);
                OBL_CHECK(samples[x].next == std::min(x * 100 / percent + 1, sw - 1));
                OBL_CHECK_EQ(samples[x].weight, x * 100 % percent * 100 / percent);
            }
        }
    }
}

OBL_TEST_CASE("frame_meter.reports_intervals_and_cpu_render_time")
{
    obl::frame_meter::Meter meter;
    meter.Update(10.0, 4.0);
    for (int i = 1; i < 5; ++i) meter.Update(10.0 + i * 0.125, 4.0);
    auto sample = meter.Update(10.625, 8.0);
    OBL_CHECK_EQ(sample.fps, 8.0);
    OBL_CHECK_EQ(sample.frameMs, 125.0);
    OBL_CHECK_EQ(sample.renderMs, 4.0);
    sample = meter.Update(14.0, 2.0);
    OBL_CHECK_EQ(sample.fps, 0.0);
}

OBL_TEST_CASE("presenter.backend_selection_rejects_unknown_drivers")
{
    OBL_CHECK(obl::config::ValidRendererBackend("auto"));
    OBL_CHECK(obl::config::ValidRendererBackend("direct3d11"));
    OBL_CHECK(obl::config::ValidRendererBackend("software"));
    OBL_CHECK(!obl::config::ValidRendererBackend("invalid"));
}

OBL_TEST_CASE("day-night: HD lighting eases subtle transitions but leaves hard edges")
{
    Tones tones(true);
    // The second tone is two five-bit levels darker per channel, a gentle light transition.
    for (int i = 0; i < 32; ++i) {
        const int v = std::max(0, i - 2);
        tones.words[128 + i] = static_cast<uint16_t>(v << 10);
        tones.words[128 + 32 + i] = static_cast<uint16_t>(v << 5);
        tones.words[128 + 64 + i] = static_cast<uint16_t>(v);
    }
    Scene scene(4, 1);
    for (int i = 0; i < 4; ++i) scene.Base()[i] = 0x4210;
    const uint8_t light[4]{0, 1, 1, 0};
    auto f = MakeFrame(scene, tones, true, false);
    f.light = light;
    std::vector<uint8_t> out(8), legacy(8);
    Present(Variant::Lightmap, f, legacy.data(), 8);
    f.smoothLighting = true;
    Present(Variant::Lightmap, f, out.data(), 8);
    OBL_CHECK(Out(out, 0, 0, 8) < Out(legacy, 0, 0, 8));
    OBL_CHECK(Out(out, 1, 0, 8) > Out(legacy, 1, 0, 8));
    scene.Base()[1] = 0x001f;
    Present(Variant::Lightmap, f, out.data(), 8);
    OBL_CHECK_EQ(Out(out, 0, 0, 8), Out(legacy, 0, 0, 8));
}

OBL_TEST_CASE("zoom filter: fractional reconstruction is symmetric and rejects isolated diagonal colors")
{
    using namespace zoom_filter;
    const uint16_t a = 0x4208, b = 0x4a08, c = 0x4209, d = 0x4a09;
    OBL_CHECK(AdaptiveCell<false>(a, b, c, d, 20, 70) == AdaptiveCell<false>(a, c, b, d, 70, 20));
    OBL_CHECK(AdaptiveCell<false>(0, 0, 0, 0xffff, 90, 90) == 0);
    OBL_CHECK(AdaptiveCell<false>(0, 0xffff, 0xffff, 0, 90, 90) == 0);
    OBL_CHECK(AdaptiveCell<false>(0, 0xffff, 0xffff, 0xffff, 90, 90) != 0);
    OBL_CHECK(AdaptiveCell<true>(0, 0x7fff, 0x7fff, 0x7fff, 0, 0) == 0);
    OBL_CHECK(AdaptiveCell<true>(0x1234, 0x1234, 0x1234, 0x1234, 99, 99) == 0x1234);
}

OBL_TEST_CASE("scene detail: vector lanes and reused spans match scalar across halo changes")
{
    for (bool rgb555 : {true,false}) {
        constexpr int pitch=75, height=9;
        std::vector<uint16_t> pixels(pitch*height);
        for (int i=0; i<pitch*height; ++i) pixels[i]=static_cast<uint16_t>(0x3400 + i%5 + (i%4)*32);
        for (int width : {67,67,67,69,69,32,33,34,35}) {
            pixels[pitch*4+33] ^= 0x20;
            auto expected=pixels, out=pixels;
            for (int y=1;y<height-1;++y) for (int x=1;x<width-1;++x) {
                const auto* v=pixels.data()+y*pitch+x;
                expected[y*pitch+x]=rgb555 ? scene_filter::Soften<true>(*v,v[-1],v[1],v[-pitch],v[pitch])
                                           : scene_filter::Soften<false>(*v,v[-1],v[1],v[-pitch],v[pitch]);
            }
            scene_filter::Apply(out.data(),width,height,pitch,rgb555);
            OBL_CHECK(out==expected);
        }
    }
}

OBL_TEST_CASE("day_night.flat_light_blocks_match_direct_tones")
{
    std::array<uint32_t, 34> scene{};
    std::array<uint8_t, 34> light{};
    std::vector<uint16_t> tones(32768);
    for (unsigned i = 0; i < tones.size(); ++i) tones[i] = static_cast<uint16_t>(i * 31);
    for (unsigned i = 0; i < scene.size(); ++i) scene[i] = i * 997;
    light.fill(255);
    light[32] = 2;
    for (bool rgb555 : {false, true}) {
        Frame frame{34, 1, 0, rgb555, false, scene.data(), light.data(), tones.data()};
        std::array<uint8_t, 68> a{}, b{};
        Present(Variant::Lightmap, frame, a.data(), 68);
        frame.smoothLighting = true;
        Present(Variant::Lightmap, frame, b.data(), 68);
        OBL_CHECK(a == b);
    }
}

OBL_TEST_CASE("zoom_filter.adaptive_packed_matches_wide_source_with_odd_edges")
{
    std::array<uint16_t, 111> packed{};
    std::array<uint32_t, 111> wide{};
    for (unsigned i = 0; i < packed.size(); ++i) {
        packed[i] = static_cast<uint16_t>((i % 5 ? 0x8200 : i * 7123) + i % 11);
        wide[i] = 0x12340000u | packed[i];
    }
    for (bool rgb555 : {false, true}) {
        std::array<uint8_t, 153 * 7> a{}, b{};
        zoom_filter::Upscale2x(packed.data(), 37, a.data(), 153, 75, 7, rgb555, zoom_filter::Mode::Adaptive);
        zoom_filter::Upscale2x(wide.data(), 37, b.data(), 153, 75, 7, rgb555, zoom_filter::Mode::Adaptive);
        OBL_CHECK(a == b);
    }
}
