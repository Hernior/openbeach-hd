# HD HUD scaling

The bottom gameplay HUD, minimap and dialog panels are scaled separately from the world view. This does not replace any imported artwork or change simulation rules.

In the existing configuration INI, under `[Display]`, set `HudScale=auto` (default), or choose `100`, `125`, `150`, `175`, `200` or `250`. Restart the game after editing. Automatic scaling uses 125% at 900p, 150% at 1080p, 200% at 1440p and 250% at 2160p, subject to available width and height. Set 100 to keep the original HUD size. The environment variable `OBL_HUD_SCALE` takes precedence; scripted reference tests default to 100% unless explicitly overridden.

Menus and dialogs are enlarged around their native center, constrained to the available screen size. Already full-screen panels keep their original size. Dialog mouse and wheel coordinates are translated back into native coordinates; title-bar drags use physical pointer deltas. The minimap scales from its existing corner, including its camera rectangle and dynamic markers. The progress panel remains native-sized above the enlarged bar. Mouse wheel zoom is not changed. Nearest sampling keeps the existing UI pixel edges crisp; it does not generate new artwork.
