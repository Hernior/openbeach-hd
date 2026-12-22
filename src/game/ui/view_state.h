#pragma once

#include "core/zoom_levels.h"

#include <algorithm>
#include <cstdint>

namespace obl::ui {
struct SoftwareCursor;
using Cursor = SoftwareCursor;
struct Input;
} // namespace obl::ui

namespace obl::ui {

// The map view's input and drawing state (the World's former `View` group); never saved. The game
// context owns it (game::Context::view); world construction resets every field.
struct ViewState {
    ui::Cursor* m_cursor = nullptr; // the game's cursor (the world's camera input: edge scroll, drag shape)
    ui::Input* m_input = nullptr; // keyboard and mouse state of this frame
    uint8_t m_cameraDragging = 0; // right-button camera drag in progress (the world's camera input)
    uint8_t m_devToggle = 0; // Shift+Alt+T flips it (the world's update); the guest debug draw reads it
    uint8_t m_drawObjectsArg = 0; // fourth argument of MapView::DrawObjects (the world's draw); nothing writes it
    uint8_t m_hotkeysDisabled = 0; // the world's update skips its hotkeys while set; only the constructor writes it
    uint8_t m_darkenByDepth = 0; // the world's draw darkens by depth after the objects; only the constructor writes it (0)
    int m_zoomRequest = 0; // wanted native or intermediate zoom level (hotkeys, zoom buttons, wheel); the world's update applies it
    int m_zoomAnchorLevel = -1; // only wheel requests have an anchor, in unscaled display pixels
    int m_zoomAnchorX = 0, m_zoomAnchorY = 0;
    int m_zoomTransitionFrom = -1; // transient animated wheel start; never saved
    float m_zoomTransitionElapsed = 0.0f;
    int m_zoomWheelRemainder = 0; // signed fractional wheel travel; never saved
};

// Keyboard and HUD zoom retain their original center anchor.
inline void RequestCenteredZoom(ViewState& view, int level)
{
    view.m_zoomRequest = level;
    view.m_zoomAnchorLevel = -1;
    view.m_zoomWheelRemainder = 0;
    view.m_zoomTransitionFrom = -1;
}

// Wheel input is in signed units of 120 per notch. Smooth wheels and touchpads must accumulate travel before zooming.
inline bool RequestWheelZoom(ViewState& view, int current, int wheel, int x, int y, int unitsPerStep = 120, bool extended = false)
{
    if (current < 0 || (current > 2 && !zoom_levels::Intermediate(current)) || x < 0 || y < 0 || unitsPerStep <= 0) {
        view.m_zoomWheelRemainder = 0;
        return false;
    }
    if (wheel == 0) return false;
    const int from = view.m_zoomAnchorLevel == view.m_zoomRequest && view.m_zoomAnchorLevel >= 0 ? view.m_zoomRequest : current;
    // Do not carry wheel travel beyond either end of the zoom range.
    if ((from == 0 && wheel > 0) || (from == 2 && wheel < 0)) {
        view.m_zoomWheelRemainder = 0;
        return false;
    }
    const int64_t total = static_cast<int64_t>(view.m_zoomWheelRemainder) + wheel;
    const int steps = static_cast<int>(std::clamp<int64_t>(total / unitsPerStep, -2, 2));
    view.m_zoomWheelRemainder = static_cast<int>(total % unitsPerStep);
    if (steps == 0) return false;
    const int level = zoom_levels::Step(from, steps, extended);
    if (level == from) return false;
    if ((level == 0 && steps > 0) || (level == 2 && steps < 0)) view.m_zoomWheelRemainder = 0;
    view.m_zoomTransitionFrom = -1;
    view.m_zoomTransitionElapsed = 0.0f;
    view.m_zoomRequest = level;
    view.m_zoomAnchorLevel = level;
    view.m_zoomAnchorX = x;
    view.m_zoomAnchorY = y;
    return true;
}

// Projected map pixels represented by a screen pixel at the native 2x, 1x and 0.5x levels.
inline int ZoomMapOffset(int screenPixel, int level)
{
    return zoom_levels::Offset(screenPixel, level);
}

} // namespace obl::ui
