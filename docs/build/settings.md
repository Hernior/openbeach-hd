# Settings (`openbeach.ini`)

The game reads `openbeach.ini` from the game directory at start-up (`src/platform/config.cpp`) and creates it
with defaults and comments when it is missing; the [settings window](settings-window.md) changes the same keys. Environment variables override the file; scripted tests set them with
`# @env` headers. The game's own settings (resolution, volumes, dialog positions) are in `BeachLife.ini`.

| Key | Default | Env | Meaning |
|---|---|---|---|
| `[Display] Windowed` | 1 | `OBL_WINDOWED` | 1 = window, 0 = borderless fullscreen on the monitor; Alt+Enter switches and stores it (not in scripted runs) |
| `[Display] ConfineMouse` | 1 | `OBL_CONFINEMOUSE` | 1 = in gameplay the pointer stays in the game window while it is active, so the screen edge scrolls the map (the menus, the in-game options, a pause with P and Alt+Tab let it go; never in hidden runs) |
| `[Display] Scale` | 1 | `OBL_SCALE` | window size multiplier 1-4 (decimals allowed), capped at the monitor size; at a fractional scale the buffer is enlarged with nearest sampling to the next whole multiple and scaled to the window with linear filtering (`SharpMultiple`, `sdl_present.cpp`), so pixel-font strokes stay even; whole scales are drawn directly, pixel for pixel. SDL's software renderer keeps the direct nearest path (its linear pass costs several times the frame); `OBL_SHARP_SCALE=1` forces the sharp path there, `0` turns it off |
| `[Display] PresentFilter` | auto | `OBL_PRESENT_FILTER` | Display-only filter: `auto` preserves platform defaults, `nearest` keeps hard pixel edges, `linear` smooths the frame at integer and fractional scales (may soften text; on software renderers it may cost more time). Explicit filters bypass the sharp intermediate. |
| `[Display] HudScale` | auto | `OBL_HUD_SCALE` | [HUD, goal panel and minimap scaling](hd-hud-scale.md), or 100, 125, 150, 175, 200, 250 percent |
| `[Display] MenuScale` | inherit | `OBL_MENU_SCALE` | dialogs and tooltips: inherit HUD preference, auto, or a separate scaling percentage |
| `[Display] HdFonts` | 1 | `OBL_HD_FONTS` | render eligible UI text with the installed outline font on Windows |
| `[Display] SceneFilter` | 1 | `OBL_SCENE_FILTER` | apply the optional scene detail filter with Adaptive zoom quality |
| `[Display] SmoothWheelZoom` | 1 | `OBL_SMOOTH_WHEEL_ZOOM` | ease wheel zoom from 100% to 200%; scripted runs are instant by default |
| `[Display] ShowFps` | 0 | `OBL_SHOW_FPS` | in-game FPS, frame interval and CPU render time; also selectable in the launcher |
| `[Display] RendererBackend` | auto | `OBL_RENDERER_BACKEND` | select an SDL presentation driver, with hardware/automatic/software fallback |
| `[Display] HdEffects` | 1 | `OBL_HD_EFFECTS` | crossfade water sparkle and smooth subtle light transitions with adaptive SceneFilter quality |
| `[Display] ZoomFilter` | adaptive | `OBL_ZOOM_FILTER` | enlarged world and fractional UI filter: adaptive edge-aware scaling, nearest full pixels, or legacy rendering ([details](hd-hud-scale.md#map-zoom-quality)) |
| `[Display] WheelZoom` | 1 | `OBL_WHEEL_ZOOM` | map wheel sensitivity outside GUI panels: 0 off, 1 normal, 2 precise (two notches per step), 3 fast (half notch per step) |
| `[Display] ExtendedZoom` | 1 | `OBL_EXTENDED_ZOOM` | intermediate wheel zoom at 125, 150 and 175%; scripted runs default to 0 |
| `[Display] MaxFps` | 60 (browser: -1) | `OBL_MAXFPS` | frame cap, `-1` = match the window's display refresh rate, `0` = no software cap (scripted runs: 0) |
| - | - | `OBL_SPRITE_PREFETCH` | `0` turns off the background decode of sprite animations (`sprites.md`); on by default. The tests use it to compare a run with and without |
| `[Display] VSync` | 0 | `OBL_VSYNC` | `1` = synchronize presentation with the display refresh (scripted runs: 0) |
| `[Debug] Profile` | 0 | `OBL_PROFILE` | enable the [frame profiler](../testing/performance.md) |
| `[Debug] ProfileHitchMs` | 0 | | hitch threshold in milliseconds, 0 = twice the target frame period |
| `[Debug] ProfileSummarySec` | 10 | | seconds between frame-time summaries (minimum 1) |
| `[Debug] ProfileTraceFrames` | 0 | | trace the first 1–600 frames, 0 = no trace |
| `[Intro] PlayMovie` | 1 | `OBL_PLAYMOVIE` | Eidos intro movie (scripted runs: 0) |
| `[Mod.<id>] <setting>` | the mod's default | | a setting a mod declares in its `mod.json` ([../modding/reference/mods.md#settings](../modding/reference/mods.md#settings)); the mods screen writes it, scripts read it |
| `[Mods] Active` | empty | `OBL_MODS` | comma separated mod ids in load order, the last one wins ([../modding/players/switching-mods.md](../modding/players/switching-mods.md)); `OBL_MODS` replaces the setting, also when empty |
| `[Mods] Dev` | 0 | | reload active mod files in the interactive game ([developer mode](../modding/guides/developer-mode.md)) |
| `[Launcher] AutoResolution` | 0 | | launcher selects the monitor's resolution on Play; a fresh game without a saved resolution offers Auto by default |
| `[Launcher] ShowSettings` | 1 | | the settings window before the game starts ([settings-window.md](settings-window.md)); `--settings` shows it anyway, `--no-settings` never |

For refresh-paced presentation on desktop, enable VSync and choose **Match display**. The cap follows the window
when it moves between displays and falls back to 60 FPS if the refresh rate is unavailable. A fixed cap below the refresh
rate still applies with VSync enabled. Without VSync, Match display uses the reported rate as a timer cap.
The browser uses its animation-frame clock for Match display and ignores VSync. It also defaults to Match
display, because there is no launcher there to change the cap; the desktop builds keep 60.

## Rule
**No setting in `openbeach.ini` changes the simulation.** Display, frame rate, input, intro and launcher settings, and the settings
of mods, are read by the host and the presentation, never by the world; what does change it is a scenario or a world mod, which saves
and replays record. Two things keep it so:
- the engine's settings are described once, in `start_settings` on the schema of `src/core/settings_schema.h`, and
  `settings_schema_test` checks that the defaults, the settings window and the commented default file agree with it;
- `tests/golden_hash_l0_settings_s1.txt` (a `.golden` entry on the L0 pack) is the L0 golden run with every engine setting off its
  default (fullscreen, no mouse confinement, another scale, display-rate cap, VSync, no intro, another language); it must give the
  world hashes of the default run, `tests/golden-hashes/golden_hash_l0_s1.tsv`. A new setting goes into that script too.

Other environment variables used by tools and tests: `OBL_HIDDEN` (hidden window), `OBL_SCRIPT` (scripted test run),
`OBL_HEADLESS` (headless replay run, [../architecture/headless/index.md](../architecture/headless/index.md)),
`OBL_WORLD_HASH_DIR` ([../testing/world-hashes.md](../testing/world-hashes.md)), `OBL_UPDATE_GOLDEN`, `OBL_KEEP_WORLD_HASH_ARTIFACTS`, `OBL_GAME_DIR` (CMake/unit tests),
`OBL_OGDATA` (unit tests: location of the user's installation), `OBL_PACK` (the pack id under `packs/`, default `base`; [../architecture/data-formats/maps-scenarios.md](../architecture/data-formats/maps-scenarios.md#the-l0-scenario)).

## Game language persistence

Game shutdown persists the requested language (`Settings::m_language`) to `BeachLife.ini` through `settings_store::Save`
and `settings::SaveMain` (`src/game/game/settings_store.cpp`). Pack text fallback changes only the text table's
language, and selecting `OBL_PACK=l0` does not change the requested setting. The L0 menu tests explicitly write
`Language.Language=0` through `@gameini`; `autotest.ps1` restores its saved INI in `finally`, but terminating the
harness can leave the temporary value behind.
Each native settings save now logs its INI path and `Language.Language` value for future writer attribution.

Both script harnesses set language 5 before each base test. Direct headless ctest launches read the existing INI.
The converter's `pack` command refuses an unimported requested language instead of silently recording a fallback
in `pack.json`; set the INI language or pass `--language` explicitly ([manifest contract](../architecture/data-formats/converter/pack.md)).

## Host
SDL supplies the window, keyboard, mouse, camera drag, audio and intro movie; SDL events feed the buffered Input object
contract. The window is always created by SDL; without a GPU renderer SDL's software renderer presents, and a presenter failure
drops frames while the game loop still runs on SDL events ([portable-host.md](../architecture/portable-host.md)).
