# HD presentation options

The runtime uses the installed Windows Segoe UI outline font for eligible bitmap UI glyphs by default. The original font metrics, localized code-page mapping, widget layout and hit testing are unchanged. Cached panel and HUD glyphs are replayed at presentation size when their original background can be recovered safely. Clipped/outlined glyphs and unavailable outline fonts retain the native path. No game art or font files are distributed.

Set `HdFonts=0` in the existing `[Display]` section of the engine INI file to opt out. `OBL_HD_FONTS=0` also disables this rendering path; `OBL_HD_FONTS=1` enables it in scripted tests explicitly. Scripts otherwise keep the native presentation path for reproducibility.

The automatic HUD now uses 175% at wide Full HD, leaving dialog sizing independent. At lower resolutions it still chooses a fit-safe scale; manual scale choices are unchanged. The scaled minimap camera outline uses a contrasting yellow and dark shadow. Tooltips follow the dialog scale.

## Manual validation (Windows)

- Compare the default outline text to `HdFonts=0` at 1920×1080 and 2560×1440.
- Open objectives, finance, guest/building information, tooltips and lists; check text size, clipping, accents, hover and clicks.
- Switch HUD scale and resolution; inspect the minimap, scrolling text and menus.
- Check frame rate and frame pacing with several panels open. Scripted tests alone do not validate the system font or its visual quality.
