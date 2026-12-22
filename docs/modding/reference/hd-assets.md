# HD assets reference

An HD asset is a PNG with more texture pixels than its logical size. Its metadata sets `scale`, the texture pixels per logical
unit: at `"scale": 2` a 96 x 96 frame has the logical size 48 x 48 and a hotspot of `[-48, -80]` in texture pixels is
`[-24, -40]` in logical units. The layout, the clicks and the hit tests use logical units; the renderer draws the texture into them. A scale of 1 (the default) draws the pixels as they are.

## Where `scale` goes

| File | Field | Notes |
|---|---|---|
| `sprites/<key>.json` (`obl.sprite` v1) | top-level `"scale"` | Shared by every animation and plane of the sprite. |
| `images/<name>.json` (`obl.image` v1) | `"scale"` | One image with a hotspot, such as `images/cursor.json`. |
| `images/screens/<name>.png` | none | A screen picture has no metadata: the engine draws it into the screen's logical bounds, so a larger PNG is scaled down to fit. |

The schemas are `data/schemas/sprite.schema.json` and `data/schemas/image.schema.json`. The sprite format is in
[assets.md](../../architecture/data-formats/assets.md#sprites).

## Authoring with `tools/make_sprite.py`

Give the tool frames at the texture size and pass `--scale` with the factor. The tool writes the texture sizes and hotspots
and writes `scale` only when it is not 1:

```powershell
# A 2x UI sprite with four states, made from four 200 x 48 PNGs (logical 100 x 24):
python tools/make_sprite.py --name my_button --kind ui --directions 4 --scale 2 `
    --out mods/my_mod/sprites --frames state0.png state1.png state2.png state3.png

# A 2x building: 192 x 192 frames; the hotspot is in texture pixels (logical [-48, -80] is [-96, -160]):
python tools/make_sprite.py --name my_stand --kind building --directions 4 --repeat-directions --scale 2 `
    --hotspot -96 -160 --lightmap art/light.png --out mods/my_mod/sprites --frames art/front.png
```

- `--scale` takes a positive finite number, fractions included. A JSON spec (`--spec`) can carry a top-level `"scale"`, which
  `--scale` overrides.
- All frames of one animation must have the same pixel size; the tool refuses a mismatch.
- Keep the animations, frame counts and directions of the sprite you replace. Only the texture size and the scale should change:
  sprite data can reach the simulation, so a different structure can move the world hashes.

## Local image recipes

[Asset recipes](recipes.md#hd-workflow) can enlarge an allowed PNG by 2x, 3x or 4x with alpha-aware interpolation
and adjustable sharpening. For single-frame indexed sprite outputs, `sprite.scale` records the texture-to-logical
ratio. For multi-frame assets, use the batch tool below.
Recipe-generated sprites still require world scope; generated screen images and overlays can use presentation scope.

## Batch authoring with `tools/upscale_sprites.py`

For existing **authored or permissioned** `obl.sprite` v1 art, give the tool a directory and explicit sprite keys.
It copies the selected sprites into a new directory without modifying the source. Install Pillow first
(`python -m pip install pillow`).

```powershell
python tools/upscale_sprites.py --source my_art/sprites --out out/hd-art/sprites --factor 3 --authorized-art my_button my_stand
```

- `--factor` accepts 2, 3 or 4. Texture size, hotspots and the existing sprite scale are multiplied together; logical geometry,
  animations, directions, frame maps, page layout and palette variants stay unchanged.
- RGBA color frames use alpha-aware bilinear interpolation by default. `--filter nearest` or `--filter lanczos` changes the
  color filter. Each frame is resized separately so the filter never samples another frame.
- Indexed sheets and all non-color planes use nearest-neighbor sampling, even when another filter was selected.
  This preserves palette indices, depth, lighting and mask values; they do not acquire new texture detail.
- The tool refuses existing output directories, unsafe relative paths, shared output paths, invalid frame maps and any enlarged
  sheet page exceeding 4096 pixels per side. For larger pages, first repack the source sprites into smaller pages.
- Only sprite manifests and referenced PNGs are written; no mod manifest is generated. Check a finished mod using
  [the engine checker](check-mods.md) before using it in a game. Do not commit local converted player data or distribute art
  without the necessary rights.

A self-contained demo generates two synthetic animated sprites, classic and HD directories and a side-by-side PNG.
No game data is needed. It illustrates interpolation rather than reconstruction of missing details.

```powershell
python tools/hd_sprite_demo.py --out out/hd-demo --factor 4
python -m unittest discover -s tools/tests -p test_upscale_sprites.py
```

## Planes of a building sprite

A `kind: "building"` sprite has these planes. Each keeps its own size and hotspot in texture pixels, and the renderer scales
each one into the logical grid:

| Plane | `make_sprite.py` input | Content |
|---|---|---|
| `color` | `--frames` | The picture, indexed with the sprite's palettes. |
| `depth` | `--depth` | Gray depth values of the building. Without `--depth` the tool writes 255 under every opaque pixel. |
| `light` | `--lightmap` | Night glow: a gray brightness mapped to tone levels `1..15` encoded with a `+24` offset (`25..39`; `0` is unlit). It shows when `[Video] LightEffects=1`. |
| `shadow` | `--shadow` | A mask of the shadow the building casts. |
| `pick` | `--pick` | A mask of the pixels that pick the building on the map. |

A UI sprite (`--kind ui`) has the one `color` animation. The build-panel icon and preview use `icon_sprite` and
`preview_sprite`, see [buildings.md](buildings.md#sprites-and-icons).

## Presentation mods and world hashes

**Stability:** `experimental` — Presentation-scoped sprite overrides. A `"scope": "presentation"` mod may ship
`sprites/<key>.json` with `scale` greater than 1 and its own sheet PNGs under `sprites/`. The startup check
requires an existing sprite with matching kind, animation keys and planes, frame counts, directions,
logical sizes and hotspots. Indexed planes inherit the underlying palette colors and variants.

Set `"pixels": "rgba"` to use 8-bit-per-channel RGBA PNGs for color planes. Omit the palette and tone
fields from this document. Other planes still use gray + alpha PNGs. The simulation, hit tests and saves
use the underlying sprite. An invalid override produces a mod-load error.

See `tests/mods/l0_presentation_hd/` for synthetic indexed and RGBA examples and
[check-mods.md](check-mods.md) for the checker.

Optional `--filter detail` uses bicubic enlargement followed by gentle sharpening of fully opaque RGBA interiors.
Alpha and all indexed/mask planes remain unchanged relative to their existing resize path. Use only artwork you own or are licensed to modify.
