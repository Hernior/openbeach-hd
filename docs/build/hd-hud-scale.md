# HD HUD scaling

The bottom gameplay HUD, minimap and dialog panels are scaled separately from the world view. This does not replace any imported artwork or change simulation rules.

Choose **Interface scale** in the settings window before Play, or in the configuration INI under `[Display]` set `HudScale=auto` (default), or choose `100`, `125`, `150`, `175`, `200` or `250`. Restart the game after editing. Automatic scaling uses 125% at 900p, 150% at 1080p, 200% at 1440p and 250% at 2160p, subject to available width and height. Set 100 to keep the original HUD size. The environment variable `OBL_HUD_SCALE` takes precedence; scripted reference tests default to 100% unless explicitly overridden.

Menus and dialogs are enlarged around their native center, constrained to the available screen size. Each panel and the minimap
use the chosen percentage independently, even when the bottom HUD needs a smaller scale to fit its wide layout. Already full-screen panels keep their original size. Dialog mouse and wheel coordinates are translated back into native coordinates; title-bar drags use physical pointer deltas. The minimap scales from its existing corner, including its camera rectangle and dynamic markers. The progress panel remains native-sized above the enlarged bar. Nearest sampling keeps the existing UI pixel edges crisp; it does not generate new artwork.

## Mouse wheel zoom

In normal gameplay, scroll up to zoom in and down to zoom out through the engine's existing 50%, 100% and 200% levels.
The projected map point under the mouse stays in place, except when the camera reaches a map boundary. The HUD stays at
its chosen scale. Dialogs, drop-downs, the minimap, the progress panel and the HUD take priority; a modal window or
an active mouse drag blocks wheel zoom. Building and scenery placement retain their original wheel rotation. The
zoom buttons and Page Up/Page Down still zoom around the center.

Select **Wheel zoom** in the launcher: Off, Normal (one notch), Precise (two notches), or Fast (half notch). Smooth wheel
motion accumulates to a full step rather than jumping on each small event. Wheel travel clears at range limits, when routed
elsewhere, or on keyboard/button zoom. The original wheel levels remain available, with additional 125%, 150% and 175% steps by default.
Disable the intermediate levels with `ExtendedZoom=0` under `[Display]` or `OBL_EXTENDED_ZOOM=0`. The same modes are `WheelZoom=0`, `1`,
`2`, `3` under `[Display]`, or `OBL_WHEEL_ZOOM`.

## Map zoom quality

At 200% world zoom, `[Display] ZoomFilter=adaptive` (default) doubles the native world pixels using color-aware
corner interpolation. It smooths small color transitions and diagonal stair steps while retaining flat colors,
high-contrast straight edges, and the original sprite art. Day/night tones, lighting and heat shimmer are applied
before scaling. Fractional map zoom uses an adaptive gradient filter (or nearest sampling), and enlarged fractional HUD/panel text and opaque edges receive a narrow transition. The cursor and simulation are not filtered.

Choose **Zoom quality** in the launcher or set `ZoomFilter=nearest` for intact hard pixels, or `ZoomFilter=legacy` to restore
the engine's original doubled rendering. `OBL_ZOOM_FILTER` overrides the INI; existing scripted image references use legacy
unless explicitly overridden. This is presentation filtering, not generation of missing texture detail.
The adaptive mode performs additional CPU work on the enlarged scene; if frame rate drops at large resolutions, use `nearest`.
