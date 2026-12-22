# Modding

Mods are optional packages that change the game's content (texts, catalog, layers of files) without touching the
engine. Each subdirectory has its own index:

| Category | What it covers |
|---|---|
| [Official mods](official-mods.md) | Working examples from the OpenBeach project. |
| [Mod catalogs](catalogs.md) | Signed catalog format (`obl.mod_catalog`), Ed25519 signing and HTTPS/CORS hosting requirements. |
| [guides/](guides/index.md) | Step-by-step guides for mod authors, from nothing to a working mod. |
| [examples/](examples/index.md) | A copyable template and the working sources from the guides. |
| [reference/](reference/index.md) | Exact contracts: the mod manifest, the layers, the patch formats, the start-up check, saves and replays. |
| [players/](players/index.md) | For players: switching mods on and off, their order, and what to do when a mod stops the game. |
| [Testing](testing.md) | The checker fixtures and how to run them. |

## HD presentation

The mouse wheel can step through 50%, 100%, 125%, 150%, 175% and 200% in the normal map mode.
The original buttons and keyboard shortcuts retain their native steps. Set `[Display] ExtendedZoom=0` in the ini to
keep the original wheel steps. Scripted runs keep the native steps unless `OBL_EXTENDED_ZOOM=1` is set.
The adaptive filter softens fractional world scaling and opaque UI/text edges without blending the transparent key.
The progress panel follows the selected HUD scale, anchored above the bottom bar. Bitmap font artwork is not replaced.

For artwork you own or are licensed to modify, the local sprite converter supports bicubic, bilinear,
nearest and Lanczos RGBA sampling. Depth, masks and other categorical planes remain nearest sampled.
For example, to create a new folder of 3x assets from a directory containing only authorized sprite artwork:

```sh
python tools/upscale_sprites.py --source my_art/sprites --out my_hd_art/sprites --factor 3 --filter bicubic --authorized-art --all
````

Omit `--all` and provide explicit sprite keys to convert a subset. The converter preserves logical geometry and
never overwrites the source. This is an offline resampling tool, not a source of new artwork or native vector fonts.
