#include "game/ui/bar_layout.h"
#include "game/ui/hd_text.h"
#include "game/ui/gui_script.h"

#include "unit_test.h"

#include <utility>

namespace {

namespace bar = obl::bar_layout;

struct Restore {
    ~Restore() { bar::Reset(); bar::HudScale() = 100; }
};

} // namespace

OBL_TEST_CASE("bar_layout.nothing_set_changes_nothing")
{
    const Restore restore;
    int x = 50, y = 60;
    bar::ToBar(x, y);
    OBL_CHECK(!bar::Overridden() && x == 50 && y == 60 && bar::MapTrim(88) == 88);
}

OBL_TEST_CASE("bar_layout.an_offset_moves_the_pointer_back_and_gives_the_map_the_whole_screen")
{
    const Restore restore;
    bar::Current().dx = 240;
    bar::Current().dy = -10;
    int x = 298, y = 679;
    bar::ToBar(x, y);
    OBL_CHECK(bar::Overridden() && x == 58 && y == 689 && bar::MapTrim(88) == 0);
}

OBL_TEST_CASE("bar_layout.a_hidden_bar_is_nowhere_under_the_pointer")
{
    const Restore restore;
    bar::Current().hidden = true;
    int x = 298, y = 689;
    bar::ToBar(x, y);
    OBL_CHECK(bar::Overridden() && x == bar::kNowhere && y == bar::kNowhere && bar::MapTrim(88) == 0);
}

OBL_TEST_CASE("bar_layout.the_moved_picture_is_clipped_to_the_screen")
{
    const auto right = bar::Clip(1280, 720, 240, 44);
    OBL_REQUIRE(right.has_value());
    OBL_CHECK(right->dst[0] == 240 && right->dst[1] == 44);
    OBL_CHECK(right->src[0] == 0 && right->src[1] == 0 && right->src[2] == 1040 && right->src[3] == 676);
    const auto left = bar::Clip(1280, 720, -100, -20);
    OBL_REQUIRE(left.has_value());
    OBL_CHECK(left->dst[0] == 0 && left->dst[1] == 0);
    OBL_CHECK(left->src[0] == 100 && left->src[1] == 20 && left->src[2] == 1280 && left->src[3] == 720);
    OBL_CHECK(!bar::Clip(1280, 720, 1280, 0) && !bar::Clip(1280, 720, -1280, 0));
    OBL_CHECK(!bar::Clip(1280, 720, 0, 720) && !bar::Clip(1280, 720, 0, -720));
}

OBL_TEST_CASE("bar_layout.width_overrides_layout_width_and_map_trim")
{
    const Restore restore;
    OBL_CHECK(bar::LayoutWidth(1280) == 1280 && !bar::Overridden() && bar::MapTrim(88) == 88);
    bar::Current().width = 800;
    OBL_CHECK(bar::LayoutWidth(1280) == 800 && bar::Overridden() && bar::MapTrim(88) == 0);
    // Clamped to the screen width on narrower displays.
    OBL_CHECK(bar::LayoutWidth(640) == 640);
    bar::Reset();
    OBL_CHECK(bar::LayoutWidth(1280) == 1280 && !bar::Overridden() && bar::MapTrim(88) == 88);
}

OBL_TEST_CASE("bar_layout.a_balloon_follows_the_ticker_strip")
{
    // Scrolling: the right edge moved from 900 to 420; resting: the left edge moved from 300 to 200.
    OBL_CHECK(bar::BalloonShift(300, 900, 200, 420, true) == -480);
    OBL_CHECK(bar::BalloonShift(300, 900, 200, 420, false) == -100);
    OBL_CHECK(bar::BalloonShift(300, 900, 300, 900, true) == 0);
}

OBL_TEST_CASE("bar_layout.gui_script_anchors_follow_bar_width")
{
    const Restore restore;
    const auto resolve = [](const char* spec, int screenW, int screenH) {
        obl::gui_script::Cursor cursor{spec, 0};
        obl::gui_script::Bounds out{};
        OBL_REQUIRE(obl::gui_script::ReadBounds(cursor, out, bar::LayoutWidth(screenW), screenH) == obl::gui_script::BoundsResult::Ok);
        return out;
    };
    // At 1280x720 without override, BR anchors to 1280 and BS stretches across the gap.
    const auto wideRight = resolve("BR108, 32, 8, 8)", 1280, 720);
    OBL_CHECK(wideRight.x0 == 1172 && wideRight.x1 == 1272 && wideRight.y0 == 688 && wideRight.y1 == 712);
    const auto wideFiller = resolve("BS568, 94, 232, 0)", 1280, 720);
    OBL_CHECK(wideFiller.x0 == 568 && wideFiller.x1 == 1048 && wideFiller.y0 == 626 && wideFiller.y1 == 720);

    // At 800 wide, BR pulls in to 800 and BS collapses to zero width.
    bar::Current().width = 800;
    const auto naturalRight = resolve("BR108, 32, 8, 8)", 1280, 720);
    OBL_CHECK(naturalRight.x0 == 692 && naturalRight.x1 == 792 && naturalRight.y0 == 688 && naturalRight.y1 == 712);
    const auto naturalFiller = resolve("BS568, 94, 232, 0)", 1280, 720);
    OBL_CHECK(naturalFiller.x0 == 568 && naturalFiller.x1 == 568 && naturalFiller.y0 == 626 && naturalFiller.y1 == 720);
}

OBL_TEST_CASE("bar_layout.hud_scale_geometry_and_input")
{
    const Restore restore;
    bar::HudScale() = 0;
    const auto hud = bar::Hud(1920, 1080);
    OBL_CHECK(hud.percent == 175 && hud.nativeWidth == 1097 && hud.scaledHeight == 165);
    OBL_CHECK(bar::Hud(2560, 1440).percent == 200);
    OBL_CHECK(bar::Hud(800, 600).percent == 100);
    OBL_CHECK(bar::Hud(1024, 1080).percent == 125);
    int x = 150, y = hud.Top() + 30;
    bar::ToBar(x, y, hud);
    OBL_CHECK(x == 85 && y == hud.NativeTop() + 17);
    x = 150;
    y = hud.Top() - 1;
    bar::ToBar(x, y, hud);
    OBL_CHECK(x == bar::kNowhere && y == bar::kNowhere);
    bar::Current().dx = 15;
    bar::Current().dy = -10;
    x = 165;
    y = hud.Top() + 20;
    bar::ToBar(x, y, hud);
    OBL_CHECK(x == 85 && y == hud.NativeTop() + 17);
}

OBL_TEST_CASE("bar_layout.hud_scale_keyed_pixels")
{
    const bar::HudGeometry hud{4, 4, 2, 2, 4, 200};
    const uint16_t source[] = {1, 99, 2, 3};
    uint16_t dest[16] = {};
    bar::ScalePixels(hud, source, 2, dest, 4, 99, -1, 0);
    OBL_CHECK(dest[0] == 1 && dest[1] == 0 && dest[3] == 0);
    OBL_CHECK(dest[8] == 2 && dest[9] == 3 && dest[10] == 3 && dest[11] == 0);
}

OBL_TEST_CASE("bar_layout.panel_scaling_preserves_alignment_and_fits")
{
    const auto g = bar::Panel({800, 400, 1200, 600}, 1920, 1080, 150, true);
    OBL_CHECK(g.percent == 150 && g.x == 700 && g.y == 350);
    OBL_CHECK(g.ScreenX(1200) == 1300 && g.ScreenY(600) == 650);
    for (int n = 800; n < 1200; ++n)
        OBL_CHECK(g.NativeX(g.ScreenX(n)) == n);
    OBL_CHECK(g.NativeX(g.x - 1) == 799);
    const auto edge = bar::Panel({1700, 900, 1900, 1060}, 1920, 1080, 200, true);
    OBL_CHECK(edge.ScreenX(1900) == 1920 && edge.ScreenY(1060) == 1080);
    const auto limited = bar::Panel({0, 0, 1600, 1000}, 1920, 1080, 200, true);
    OBL_CHECK(limited.percent == 108 && limited.ScreenY(1000) == 1080);
    const auto original = bar::Panel({0, 0, 20, 20}, 1920, 1080, 100, true);
    OBL_CHECK(original.percent == 100 && original.NativeX(50) == 50);
    int x = -300, y = 25;
    g.ToNative(x, y);
    OBL_CHECK(x == -300 && y == 25);
}

OBL_TEST_CASE("bar_layout.panel_scaling_clips_overlay_and_preserves_key")
{
    const bar::PanelGeometry g{{1, 1, 3, 3}, 0, 0, 150};
    const bar::PanelRect layer{0, 0, 3, 3};
    const uint16_t src[]{7, 8, 9, 10, 11, 99, 12, 13, 14};
    uint16_t dst[16]{};
    bar::ScalePanelPixels(g, layer, src, 3, dst, 4, 4, 4, 99);
    OBL_CHECK(dst[0] == 11 && dst[1] == 11 && dst[2] == 0);
    OBL_CHECK(dst[8] == 13 && dst[10] == 14 && dst[15] == 0);
}

OBL_TEST_CASE("bar_layout.panels_fit_independently_of_the_bottom_bar")
{
    const Restore restore;
    bar::HudScale() = 250;
    OBL_CHECK_EQ(bar::Hud(1920, 1080).percent, 200);
    OBL_CHECK_EQ(bar::PreferredScale(1080), 250);
    const auto dialog = bar::Panel({800, 400, 1120, 600}, 1920, 1080, bar::PreferredScale(1080), true);
    OBL_CHECK_EQ(dialog.percent, 250);
    OBL_CHECK_EQ(dialog.NativeX(dialog.ScreenX(900)), 900);
    const auto large = bar::Panel({0, 0, 1600, 1000}, 1920, 1080, bar::PreferredScale(1080), true);
    OBL_CHECK_EQ(large.percent, 108);
    bar::HudScale() = 0;
    OBL_CHECK_EQ(bar::PreferredScale(1080), 150);
    OBL_CHECK_EQ(bar::PreferredScale(2160), 250);
}

OBL_TEST_CASE("bar_layout.fractional_smoothing_does_not_mix_the_transparent_key")
{
    constexpr uint16_t key = 0x07e0;
    OBL_CHECK(obl::zoom_filter::SmoothKeyed(0, key, 50, key, false) == 0);
    OBL_CHECK(obl::zoom_filter::SmoothKeyed(key, 0xffff, 50, key, false) == key);
    const uint16_t gray = obl::zoom_filter::SmoothKeyed(0, 0xffff, 50, key, false);
    OBL_CHECK(gray != 0 && gray != 0xffff && gray != key);
}

OBL_TEST_CASE("hd_text.replays_a_cached_glyph_only_on_unchanged_background")
{
    using namespace obl::hd_text;
    auto mask = std::make_shared<Mask>();
    mask->width = 4;
    mask->height = 4;
    mask->alpha = {0,255,255,0, 0,255,255,0, 0,255,255,0, 0,255,255,0};
    uint16_t pixels[4] = {0xffff,0xffff,0xffff,0xffff};
    std::vector<Stamp> stamps;
    Stamp stamp{0,0,1,1,0,mask,{},{}};
    Begin(stamps, stamp, pixels, 2);
    Paint(stamp, pixels, 2, 2, 2, 0, 0, 1, 1, false);
    OBL_CHECK(pixels[0] != 0xffff);
    End(stamps, stamp, pixels, 2);
    auto matches = Prepare(stamps, pixels, 2, 2, 2);
    OBL_CHECK(matches.size() == 1 && pixels[0] == 0xffff);
    Paint(stamps.front(), pixels, 2, 2, 2, 0, 0, 2, 2, false);
    OBL_CHECK(pixels[0] != 0xffff && pixels[1] != 0xffff);
    pixels[0] = 0xf800;
    OBL_CHECK(Prepare(stamps, pixels, 2, 2, 2).empty() && pixels[0] == 0xf800);
}

OBL_TEST_CASE("bar_layout.progress_panel_preserves_rectangular_surface_and_hud_gap")
{
    const Restore restore;
    bar::HudScale() = 0;
    for (const auto& size : {std::pair{1280, 720}, std::pair{1920, 1080}, std::pair{2560, 1440}, std::pair{3840, 2160}}) {
        const auto hud = bar::Hud(size.first, size.second);
        const auto native = bar::ProgressNativeRect(9, hud.Top() - 96, 112, 84);
        const auto g = bar::ProgressPanel(native, size.first, size.second);
        OBL_CHECK(g.native.Width() == 112 && g.native.Height() == 84);
        OBL_CHECK(g.ScreenY(native.bottom) == hud.Top() - 12);
        OBL_CHECK(g.NativeX(g.ScreenX(native.right - 1)) == native.right - 1);
        OBL_CHECK(g.NativeY(g.ScreenY(native.bottom - 1)) == native.bottom - 1);
        const auto collapsed = bar::ProgressVisibleRect(g, false);
        OBL_CHECK(collapsed.top == native.top + (g.percent > 100 ? bar::kProgressCollapsedOffset : 0));
    }
}

OBL_TEST_CASE("bar_layout.progress_panel_copies_last_column_and_row")
{
    const Restore restore;
    bar::HudScale() = 150;
    constexpr int width = 200, height = 200;
    const auto native = bar::ProgressNativeRect(9, 110, 6, 4);
    const auto g = bar::ProgressPanel(native, width, height);
    const uint16_t source[] = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24};
    std::vector<uint16_t> dest(width * height);
    bar::ScalePanelPixels(g, native, source, 6, dest.data(), width, width, height, 99);
    const int right = g.ScreenX(native.right) - 1;
    const int bottom = g.ScreenY(native.bottom) - 1;
    OBL_CHECK(dest[bottom * width + right] == 24);
    OBL_CHECK(dest[g.y * width + right] == 6);
    OBL_CHECK(dest[bottom * width + g.x] == 19);
    OBL_CHECK(dest[bottom * width + right + 1] == 0);
}

OBL_TEST_CASE("hd_text.fractional_sampling_is_symmetric_and_crops_at_native_edges")
{
    using namespace obl::hd_text;
    auto mask = std::make_shared<Mask>();
    mask->width = 8;
    mask->height = 4;
    mask->alpha.resize(32);
    for (int y = 0; y < 4; ++y)
        for (int x = 2; x <= 5; ++x) mask->alpha[y * 8 + x] = 255;
    OBL_CHECK(Coverage(*mask, 0, 0, 3, 2) == 25);
    OBL_CHECK(Coverage(*mask, 1, 0, 3, 2) == 100);
    OBL_CHECK(Coverage(*mask, 2, 0, 3, 2) == 25);
    const auto cropped = Crop(mask, 1, 0, 1, 1);
    OBL_REQUIRE(cropped != nullptr);
    OBL_CHECK(cropped->width == 4 && cropped->height == 4);
    OBL_CHECK(Coverage(*cropped, 0, 0, 1, 1) == 50);
    OBL_CHECK(Crop(mask, 0, 0, 2, 1) == mask);
    OBL_CHECK(!Crop(mask, 2, 0, 1, 1));
}

OBL_TEST_CASE("bar_layout.menu_scale_can_differ_from_hud_scale")
{
    struct RestoreMenu {
        int saved = bar::MenuScale();
        ~RestoreMenu() { bar::MenuScale() = saved; }
    } menu;
    const Restore restore;
    bar::HudScale() = 100;
    bar::MenuScale() = 200;
    OBL_CHECK(bar::Hud(1920, 1080).percent == 100);
    OBL_CHECK(bar::PreferredScale(1080) == 200);
    OBL_CHECK(bar::ProgressPanel({9, 880, 121, 964}, 1920, 1080).percent == 100);
    bar::HudScale() = 175;
    bar::MenuScale() = 100;
    OBL_CHECK(bar::Hud(1920, 1080).percent == 175);
    OBL_CHECK(bar::PreferredScale(1080) == 100);
    bar::MenuScale() = -1;
    OBL_CHECK(bar::PreferredScale(1080) == 175);
}

OBL_TEST_CASE("hd_text.coverage_cache_is_bounded_and_preserves_fractional_samples")
{
    using namespace obl::hd_text;
    Mask mask{};
    mask.width = mask.height = 4;
    mask.alpha = {0, 80, 160, 255, 255, 160, 80, 0, 0, 80, 160, 255, 255, 160, 80, 0};
    for (int width : {2, 3, 4, 5, 6, 3}) {
        const auto* cached = CachedCoverage(mask, width, 3);
        OBL_CHECK(cached != nullptr);
        OBL_CHECK(CachedCoverage(mask, width, 3) == cached);
        for (int y = 0; y < 3; ++y)
            for (int x = 0; x < width; ++x)
                OBL_CHECK_EQ(static_cast<int>((*cached)[y * width + x]), Coverage(mask, x, y, width, 3));
        OBL_CHECK(mask.coverage.size() <= 4);
    }
    OBL_CHECK(CachedCoverage(mask, 100, 100) == nullptr);
}

OBL_TEST_CASE("hd_text.compact_glyph_contrast_keeps_endpoints_and_monotonic_coverage")
{
    using namespace obl::hd_text;
    OBL_CHECK(LegibleCoverage(0, 12) == 0);
    OBL_CHECK(LegibleCoverage(100, 12) == 100);
    OBL_CHECK(LegibleCoverage(50, 18) == 60);
    OBL_CHECK(LegibleCoverage(50, 32) == 50);
    for (int i = 1; i <= 100; ++i) {
        OBL_CHECK(LegibleCoverage(i, 24) >= LegibleCoverage(i - 1, 24));
        OBL_CHECK(LegibleCoverage(i, 24) <= 100);
    }
}

OBL_TEST_CASE("bar_layout.high_contrast_edges_limit_blending_without_changing_key")
{
    using namespace obl::zoom_filter;
    constexpr uint16_t key = 0x07e0;
    OBL_CHECK(SmoothKeyed(0, 0xffff, 70, key, false) == Blend<false>(0, 0xffff, 25));
    OBL_CHECK(SmoothKeyed(0x4208, 0x4a08, 70, key, false) == Blend<false>(0x4208, 0x4a08, 70));
    OBL_CHECK(SmoothKeyed(0, key, 70, key, false) == 0);
}

OBL_TEST_CASE("bar_layout.static_panel_keeps_live_background_and_refreshes_text")
{
    const bar::PanelGeometry g{{0, 0, 2, 2}, 0, 0, 150};
    uint16_t src[]{99, 3, 0, 4, 5, 0}, dst[9]{};
    auto paint = [&] { bar::ScalePanelPixels(g, g.native, src, 3, dst, 3, 3, 3, 99, true); };
    paint();
    dst[0] = 42;
    dst[8] = 0;
    paint();
    OBL_CHECK(dst[0] == 42 && dst[8] == 5);
    src[4] = 73;
    paint();
    OBL_CHECK(dst[8] == 73);
}
