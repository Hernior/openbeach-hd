#!/usr/bin/env python3
"""Create a local HD comparison with two synthetic animated sprites."""
from __future__ import annotations

import argparse
import json
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

from upscale_sprites import upscale_batch

KEYS = ["signal_light", "wind_vane"]
FRAME = 24


def create_source(root: Path) -> None:
    root.mkdir()
    for key in KEYS:
        sheet = Image.new("RGBA", (FRAME * 2, FRAME))
        for index in range(2):
            frame = Image.new("RGBA", (FRAME, FRAME))
            draw = ImageDraw.Draw(frame)
            if key == "signal_light":
                draw.rounded_rectangle((5, 2, 18, 20), radius=5, fill="#304052", outline="#182534")
                draw.ellipse((8, 5, 15, 12), fill=("#f4bb45" if index else "#7ed9c5"))
                draw.rectangle((10, 20, 13, 23), fill="#8797aa")
            else:
                draw.ellipse((2, 2, 21, 21), fill="#28495e", outline="#8bb6bf")
                draw.polygon([(12, 4), (19, 14), (12, 11), (5, 14)] if not index
                             else [(20, 12), (10, 19), (13, 12), (10, 5)], fill="#f3b76b")
                draw.ellipse((10, 10, 13, 13), fill="#f8e7cd")
            sheet.paste(frame, (index * FRAME, 0))
        sheet.save(root / (key + ".png"))
        doc = {
            "format": "obl.sprite", "version": 1, "name": key, "kind": "ui", "pixels": "rgba",
            "animations": [{"name": "idle", "directions": 1, "frames": 2, "size": [FRAME, FRAME],
                            "hotspot": [0, 0], "sheets": [key + ".png"], "columns": 2, "unique_frames": 2}],
        }
        (root / (key + ".json")).write_text(json.dumps(doc, indent=2) + "\n", encoding="utf-8")


def create_preview(root: Path, factor: int) -> None:
    preview = Image.new("RGB", (600, 410), "#152635")
    draw = ImageDraw.Draw(preview)
    draw.text((24, 18), "HD sprite comparison / synthetic artwork", fill="#ffffff")
    draw.text((24, 45), "Classic / nearest", fill="#b9cbd8")
    draw.text((320, 45), f"HD / {factor}x bilinear", fill="#b9cbd8")
    for row, key in enumerate(KEYS):
        for col, folder in enumerate(("classic", "hd")):
            with Image.open(root / folder / "sprites" / (key + ".png")) as sheet:
                for index in range(2):
                    frame_width = sheet.width // 2
                    frame = sheet.crop((index * frame_width, 0, (index + 1) * frame_width, sheet.height))
                    frame = frame.resize((120, 120), Image.Resampling.NEAREST)
                    x, y = 24 + col * 296 + index * 130, 76 + row * 166
                    preview.paste(frame, (x, y), frame)
        draw.text((24, 204 + row * 166), key.replace("_", " ").title(), fill="#ffffff")
    preview.save(root / "comparison.png")


def create_demo(output: Path, factor: int) -> None:
    output = output.resolve()
    if output.exists():
        raise ValueError("output directory must not exist")
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(prefix=".hd-demo-", dir=output.parent) as temp:
        root = Path(temp) / "demo"
        (root / "classic").mkdir(parents=True)
        create_source(root / "classic" / "sprites")
        upscale_batch(root / "classic" / "sprites", root / "hd" / "sprites", KEYS, factor, "bilinear")
        create_preview(root, factor)
        if output.exists():
            raise ValueError("output directory appeared during generation")
        root.rename(output)


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--factor", type=int, choices=(2, 3, 4), default=4)
    args = parser.parse_args()
    try:
        create_demo(args.out, args.factor)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"demo failed: {exc}\n")
    print(f"Created synthetic sprites and comparison.png in {args.out}")


if __name__ == "__main__":
    main()
