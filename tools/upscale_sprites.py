#!/usr/bin/env python3
"""Enlarge authored or permissioned obl.sprite v1 assets without changing logical geometry.

The output is a new sprites directory, not an in-place edit. Color frames in
RGBA sheets are resized individually; indexed and mask planes use nearest
neighbor to retain their exact values. Requires Pillow.
"""
from __future__ import annotations

import argparse
import json
import math
import re
import shutil
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageFilter

MAX_PAGE_SIDE = 4096
KEY = re.compile(r"[a-z0-9_]+")
PATH = re.compile(r"[a-z0-9_.-]+(?:/[a-z0-9_.-]+)*")
FILTERS = {
    "nearest": Image.Resampling.NEAREST,
    "bilinear": Image.Resampling.BILINEAR,
    "bicubic": Image.Resampling.BICUBIC,
    "lanczos": Image.Resampling.LANCZOS,
    "detail": Image.Resampling.BICUBIC,
}


class SpriteError(ValueError):
    """Invalid sprite or unsupported output geometry."""


def positive_int(value, label: str, limit: int = 65535) -> int:
    if type(value) is not int or not 1 <= value <= limit:
        raise SpriteError(f"{label}: expected integer in 1..{limit}")
    return value


def relative_png(value: str) -> Path:
    if (not isinstance(value, str) or not PATH.fullmatch(value)
            or any(part in (".", "..") for part in value.split("/"))
            or not value.endswith(".png")):
        raise SpriteError(f"invalid relative PNG path: {value!r}")
    return Path(value)


def read_path(root: Path, relative: Path) -> Path:
    path = (root / relative).resolve()
    if not path.is_relative_to(root) or not path.is_file():
        raise SpriteError(f"missing or unsafe source: {relative}")
    return path


def scaled_hotspot(value, factor: int) -> list[int]:
    if not isinstance(value, list) or len(value) != 2 or any(type(x) is not int for x in value):
        raise SpriteError("hotspot must contain two integers")
    result = [x * factor for x in value]
    if any(not -32768 <= x <= 32767 for x in result):
        raise SpriteError("scaled hotspot exceeds signed 16-bit range")
    return result


def animation_pages(anim: dict) -> tuple[int, int, int, list[int]]:
    columns = positive_int(anim["columns"], "columns", 2**31 - 1)
    unique = positive_int(anim["unique_frames"], "unique_frames")
    frames = positive_int(anim["frames"], "frames")
    directions = positive_int(anim["directions"], "directions", 255)
    rows = positive_int(anim.get("rows", (unique + columns - 1) // columns), "rows", 2**31 - 1)
    capacity = columns * rows
    if capacity > 2**31 - 1:
        raise SpriteError("sheet capacity exceeds engine limit")
    mapping = anim.get("frame_map")
    if mapping is None:
        if frames * directions != unique:
            raise SpriteError("frame count differs from unique_frames without frame_map")
    elif (not isinstance(mapping, list) or len(mapping) != frames * directions
          or any(type(i) is not int or not 0 <= i < unique for i in mapping)):
        raise SpriteError("invalid frame_map")
    counts = [min(capacity, unique - start) for start in range(0, unique, capacity)]
    if not isinstance(anim["sheets"], list) or len(anim["sheets"]) != len(counts):
        raise SpriteError("sheet count does not match animation pages")
    return columns, rows, unique, counts


def resize_sheet(source: Path, destination: Path, mode: str, frame_size: tuple[int, int],
                 columns: int, count: int, factor: int, color_filter: Image.Resampling, detail: bool = False) -> None:
    width, height = frame_size
    rows = (count + columns - 1) // columns
    page_size = (width * columns, height * rows)
    target_size = tuple(n * factor for n in page_size)
    if max(target_size) > MAX_PAGE_SIDE:
        raise SpriteError(f"{source.name}: enlarged page exceeds {MAX_PAGE_SIDE} pixels per side")
    with Image.open(source) as sheet:
        if sheet.format != "PNG" or sheet.mode != mode or sheet.size != page_size:
            raise SpriteError(f"{source.name}: expected {mode} PNG of size {page_size}, got {sheet.mode} {sheet.size}")
        sheet.load()
        # Keep unused cells empty and prevent the filter from sampling an adjacent frame.
        result = Image.new(mode, target_size)
        target_frame = (width * factor, height * factor)
        for i in range(count):
            x, y = i % columns * width, i // columns * height
            frame = sheet.crop((x, y, x + width, y + height))
            # Pillow resizes RGBA using premultiplied alpha for non-nearest filters.
            filtered = frame.resize(target_frame, color_filter if mode == "RGBA" else Image.Resampling.NEAREST)
            if detail and mode == "RGBA":
                # Sharpen color only inside fully opaque regions. Alpha and silhouette are unchanged.
                alpha = filtered.getchannel("A")
                interior = alpha.filter(ImageFilter.MinFilter(3)).point(lambda a: 255 if a == 255 else 0)
                rgb = filtered.convert("RGB")
                sharper = rgb.filter(ImageFilter.UnsharpMask(radius=1.0, percent=45, threshold=3))
                filtered = Image.composite(sharper, rgb, interior).convert("RGBA")
                filtered.putalpha(alpha)
            result.paste(filtered, (x * factor, y * factor))
        destination.parent.mkdir(parents=True, exist_ok=True)
        result.save(destination, format="PNG")


def claim_path(dest: Path, claimed: set[Path]) -> None:
    if dest in claimed:
        raise SpriteError(f"output path used more than once: {dest.name}")
    claimed.add(dest)


def upscale_sprite(source: Path, output: Path, key: str, factor: int,
                   color_filter: Image.Resampling, claimed: set[Path], detail: bool = False) -> None:
    if not KEY.fullmatch(key):
        raise SpriteError(f"invalid sprite key: {key!r}")
    manifest = read_path(source, Path(key + ".json"))
    doc = json.loads(manifest.read_text(encoding="utf-8"))
    if (not isinstance(doc, dict) or doc.get("format") != "obl.sprite" or doc.get("version") != 1
            or doc.get("name") != key or doc.get("pixels") not in ("indexed", "rgba")):
        raise SpriteError(f"{key}: expected matching obl.sprite v1 manifest")
    scale = doc.get("scale", 1)
    if (type(scale) not in (int, float) or not 0 < scale <= sys.float_info.max / factor):
        raise SpriteError(f"{key}: invalid texture scale")
    doc["scale"] = scale * factor
    if not math.isfinite(doc["scale"]):
        raise SpriteError(f"{key}: invalid enlarged texture scale")
    if doc["pixels"] == "indexed":
        palette = relative_png(doc["palettes"])
        src_palette = read_path(source, palette)
        dst_palette = output / palette
        claim_path(dst_palette, claimed)
        with Image.open(src_palette) as image:
            if (image.format != "PNG" or image.mode != "RGB" or image.width != doc["palette_colors"]
                    or image.height != doc.get("palette_count", image.height)
                    or image.width not in (64, 256) or image.height < 1):
                raise SpriteError(f"{key}: invalid palette PNG")
            image.load()
        dst_palette.parent.mkdir(parents=True, exist_ok=True)
        shutil.copyfile(src_palette, dst_palette)

    animations = doc["animations"]
    if not isinstance(animations, list) or not animations:
        raise SpriteError(f"{key}: no animations")
    for anim in animations:
        if not isinstance(anim, dict):
            raise SpriteError(f"{key}: invalid animation")
        if anim.get("plane") not in (None, "color", "depth", "light", "pick", "shadow"):
            raise SpriteError(f"{key}: invalid animation plane")
        width, height = anim["size"]
        width = positive_int(width, "width", 65535 // factor)
        height = positive_int(height, "height", 65535 // factor)
        columns, _, _, counts = animation_pages(anim)
        mode = "RGBA" if doc["pixels"] == "rgba" and anim.get("plane") in (None, "color") else "LA"
        anim["hotspot"] = scaled_hotspot(anim["hotspot"], factor)
        anim["size"] = [width * factor, height * factor]
        for name, count in zip(anim["sheets"], counts):
            relative = relative_png(name)
            destination = output / relative
            claim_path(destination, claimed)
            resize_sheet(read_path(source, relative), destination, mode, (width, height),
                         columns, count, factor, color_filter, detail)

    target = output / (key + ".json")
    claim_path(target, claimed)
    target.write_text(json.dumps(doc, indent=2, allow_nan=False) + "\n", encoding="utf-8")


def upscale_batch(source: Path, output: Path, keys: list[str], factor: int, color_filter: str) -> None:
    source = source.resolve()
    output = output.resolve()
    if not source.is_dir() or output.exists() or output.is_relative_to(source) or source.is_relative_to(output):
        raise SpriteError("choose an existing source and a new output directory outside the source")
    if factor not in (2, 3, 4) or color_filter not in FILTERS or not keys or len(keys) != len(set(keys)):
        raise SpriteError("choose factor 2, 3 or 4, a valid filter and distinct sprite keys")
    output.parent.mkdir(parents=True, exist_ok=True)
    # Stage the entire batch so a malformed later sprite leaves no partial output.
    with tempfile.TemporaryDirectory(prefix=".hd-sprites-", dir=output.parent) as temp:
        stage = Path(temp) / "sprites"
        stage.mkdir()
        claimed: set[Path] = set()
        for key in keys:
            upscale_sprite(source, stage, key, factor, FILTERS[color_filter], claimed, color_filter == 'detail')
        if output.exists():
            raise SpriteError("output appeared during conversion; refusing to overwrite")
        stage.rename(output)


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True, help="sprites directory containing your source art")
    parser.add_argument("--out", type=Path, required=True, help="new output sprites directory")
    parser.add_argument("--factor", type=int, choices=(2, 3, 4), default=2)
    parser.add_argument("--filter", choices=FILTERS, default="bilinear", help="RGBA color frames only")
    parser.add_argument("--authorized-art", action="store_true", required=True,
                        help="confirm all selected artwork is yours or licensed for this use")
    parser.add_argument("--all", action="store_true", help="convert every sprite JSON in the authorized source directory")
    parser.add_argument("keys", nargs="*", help="explicit sprite keys (without .json)")
    args = parser.parse_args()
    if args.all and args.keys:
        parser.error("choose --all or explicit keys, not both")
    if args.all:
        args.keys = sorted(p.stem for p in args.source.glob("*.json") if p.is_file())
    if not args.keys:
        parser.error("choose at least one key or --all")
    try:
        upscale_batch(args.source, args.out, args.keys, args.factor, args.filter)
    except (OSError, ValueError, KeyError, TypeError, OverflowError) as exc:
        print(f"upscale failed: {exc}", file=sys.stderr)
        return 1
    print(f"Upscaled {len(args.keys)} sprites at {args.factor}x into {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
