# HD presentation options

The runtime uses the installed Windows Segoe UI outline font for eligible bitmap UI glyphs by default. The original font metrics, localized code-page mapping, widget layout and hit testing are unchanged. Cached panel and HUD glyphs are replayed at presentation size when their original background can be recovered safely. Partially clipped glyphs use the same outline mask cropped to native bounds; fractional scales integrate exact pixel areas. Outlined world labels and unavailable outline fonts retain the native path. No game art or font files are distributed.

Set `HdFonts=0` in the existing `[Display]` section of the engine INI file to opt out. `OBL_HD_FONTS=0` also disables this rendering path; `OBL_HD_FONTS=1` enables it in scripted tests explicitly. Scripts otherwise keep the native presentation path for reproducibility.

The automatic HUD now uses 175% at wide Full HD, leaving dialog sizing independent. At lower resolutions it still chooses a fit-safe scale; manual scale choices are unchanged. The scaled minimap camera outline uses a contrasting yellow and dark shadow. Tooltips follow the dialog scale.

## Launcher controls

The launcher exposes HD fonts, scene detail, and independent HUD and menu scales. MenuScale defaults to inherit, preserving existing HUD preferences; auto selects the screen-height-based menu scale, and manual percentages are independent. The minimap and goal panel follow the HUD preference. Graphics presets adjust only presentation filtering, world zoom filtering, HD fonts and scene detail: Performance uses nearest filtering and disables scene detail; Balanced uses adaptive filtering without scene detail; Quality enables both. Manual combinations are shown as Custom. Language, resolution, camera controls, frame pacing and scale are not overridden by a preset.

## Manual validation (Windows)

- Compare the default outline text to `HdFonts=0` at 1920×1080 and 2560×1440.
- Open objectives, finance, guest/building information, tooltips and lists; check text size, clipping, accents, hover and clicks.
- Switch HUD scale and resolution; inspect the minimap, scrolling text and menus.
- Verify the full rectangular goal panel at each scale, including the right edge and bottom row; resize the window and check that
  the panel stays above the HUD. Check that the collapsed strip does not block zoom over its hidden rows.
- Check frame rate and frame pacing with several panels open. Scripted tests alone do not validate the system font or its visual quality.

## Scene filter (independent)

With adaptive zoom filtering, a directionally weighted low-contrast filter reduces pixel noise in green, teal and muted warm areas, while bounded local contrast enhancement sharpens muted structural midtones. Strong edges are preserved and the sharpening pass cannot create channel extrema. It operates only on the presented world, before menus and overlays. It does not alter assets, simulation, input or saves. Strong colour boundaries and the outermost pixels remain unchanged. Nearest and legacy modes are not affected.

Set `SceneFilter=0` in `[Display]` (or `OBL_SCENE_FILTER=0` for an environment override) to disable this extra pass independently. It is disabled in scripted runs unless explicitly enabled. Compare water, sand, vegetation and buildings at all zoom levels; measure frame time with and without the filter. The effect is deliberately subtle and cannot recover detail absent from the original art.

## Camera motion

Interactive camera travel uses elapsed frame time and an exponential idle slowdown referenced to 60 Hz. Long stalls are
capped to prevent a camera jump. Camera targeting uses the visible map dimensions and the active zoom ratio, excluding
the HUD. A completed camera tween stops at its actual destination rather than extrapolating past the end. Headless and
scripted runs retain the reference camera motion for reproducibility. Compare edge scrolling, keyboard scrolling, right
drag and minimap targeting at 30, 60 and 120 fps, including a long frame and all zoom levels.

## Presentation performance

Fractional zoom reuses the horizontal sampling plan until the resolution or zoom changes. Scene detail reuses two
scratch rows. Outline glyphs cache up to four coverage grids per mask (at most 4096 pixels per grid), independent of
text color and background. These optimizations preserve the previous pixel arithmetic; they do not change art,
quality presets, world state or saves. Measure frame times at Full HD and 4K with Quality and several panels open.

## Future milestone: optional original HD character pipeline

Deferred until the current HD upscaling, graphical quality and user interface work is completed and validated.
Only then create a separate experimental branch, `feat/hd-character-pipeline`, from the stable HD baseline.
Do not add these tools or dependencies to the current presentation branch.

Evaluate an offline Blender pipeline that renders original, appropriately licensed rigged 3D characters into
multi-angle animated 2D sprites at 2x and 4x resolution. Keep the existing renderer, simulation, saves and imported
content compatibility. Start with a single optional original character and validate alignment, animation timing,
visual quality, memory use and performance before expanding to clothing, portraits, character variation and
additional original scenery or buildings.

Candidate authoring tools (not yet tested with this engine):

- [Humanoit](https://github.com/azakhary/humanoit): character modeling, clothing and rigged GLB export; first choice.
- [Charbaby](https://github.com/directed-games/charbaby): experimental image-to-3D and portraits using authorized references.
- [Mesh2Hair](https://github.com/vibegameengine/mesh-2-hair): optional hair grooming.
- [Handcraft](https://github.com/kevintngo/handcraft): optional hand interaction animation clips.

Check the licenses of software, dependencies, meshes, textures and animations separately before integrating or
redistributing any output. Do not recreate or distribute original game assets. This is a future research milestone,
not a requirement or implementation commitment for the current HD release.

## Progressive wheel zoom

Wheel zoom between 100% and 200% eases through 5% presentation steps over about 160 ms. Existing native and
125/150/175% target IDs stay unchanged; the 50% native mode is still an instant change because its renderer
uses a different sampling path. The pointer anchor is maintained while the camera remains within map bounds.
Set `SmoothWheelZoom=0` in [Display] or `OBL_SMOOTH_WHEEL_ZOOM=0` to disable transitions. Scripted runs
retain instant zoom by default. Verify wheel reversal, rapid notches, camera boundaries, placement and HUD clicks.

## Optional frame timing

Enable the FPS row in the launcher, set `ShowFps=1` under [Display] or launch with `OBL_SHOW_FPS=1` to display an in-game FPS and frame timing
overlay. It updates twice per second and also shows measured CPU scene/GUI rendering time (before the SDL
upload and presentation). It is not a GPU timer. The overlay is drawn after screenshot verification and does
not change engine captures, hit testing or script output by default.

## SDL presentation backend

SDL already uploads the 16-bit CPU-composited frame and accelerates output scaling when a hardware driver is available.
The full-output opaque path avoids an unnecessary clear; sharp scaling checks the driver's texture size limit and
falls back to direct scaling if the intermediate render target cannot be used. The optional `RendererBackend` key
or `OBL_RENDERER_BACKEND` override selects a driver (for example `direct3d11`, `opengl`, `vulkan`, `software`).
The default is `auto`; unsupported hardware requests fall back to SDL automatic selection and then software.
The startup log records the actual backend. Compare identical scenes at native and fractional window scales.
This optimizes the existing GPU presentation path; the world and UI rasterization remain CPU-based.

## HD water and lighting effects

With adaptive filtering and SceneFilter enabled, the sea's existing binary sparkle masks crossfade to the next
animation frame, instead of switching abruptly. The original land/depth mask and sea-effects toggle still apply.
Subtle one- or two-level light transitions on similar surface colours are interpolated in the day/night presentation
pass; hard colour and light boundaries remain intact. No lights, shadows, textures or simulation data are created or
changed. Disable both additions via `HdEffects=0` under [Display] or `OBL_HD_EFFECTS=0`.
Scripted runs keep the legacy effects unless explicitly enabled. Verify daytime, night, sea effects disabled,
coastlines, all zoom levels and the Quality preset on Windows.

## Fractional scene reconstruction and authored sprite detail

Adaptive fractional zoom reconstructs connected nearby colors symmetrically, rounding packed channels once.
A coherent diagonal corner may be softened; isolated diagonals and checkerboard edges do not bleed into the anchor.
Nearest and legacy modes remain unchanged. The offline authorized-art tool additionally supports `--filter detail`,
which applies gentle color sharpening after bicubic enlargement only inside opaque frame regions, retaining alpha,
frame boundaries, indexed palettes and auxiliary planes. No original assets are generated or distributed.

## Compact UI contrast and fractional icon edges

Compact outline text uses a modest coverage boost (at most ten percentage points) on opaque backgrounds, retaining
full coverage, zero coverage and original glyph geometry. Fractional panel sampling uses the same exact transform as
input; strong opaque icon/text boundaries mix at most 25% of a neighboring pixel. Color-key transparency and integral-scale icon sampling remain unchanged. Inspect compact HUD counters, tooltips, finance lists and icons at 125%, 175% and 250%.

## Compiler diagnostic cleanup

Address selected MSVC warnings from the previous Windows build: intentionally unused parameters, shadowed locals,
explicit conversions at existing 32-bit count and float interfaces, and signed/unsigned comparisons. Do not suppress
warning classes globally. The next Windows build remains the authoritative check for remaining diagnostics.
