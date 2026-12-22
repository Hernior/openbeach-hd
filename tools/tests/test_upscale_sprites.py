#!/usr/bin/env python3
"""Exercise the batch HD sprite authoring tool using synthetic art only."""
from __future__ import annotations

import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

REPO = Path(__file__).resolve().parents[2]
TOOL = REPO / "tools" / "upscale_sprites.py"


def write_doc(root: Path, key: str, animations: list[dict], pixels: str = "rgba", **extra) -> dict:
    doc = {"format": "obl.sprite", "version": 1, "name": key, "kind": "ui",
           "pixels": pixels, "animations": animations, **extra}
    (root / (key + ".json")).write_text(json.dumps(doc), encoding="utf-8")
    return doc


def animation(name: str, sheets: list[str], **extra) -> dict:
    return {"name": name, "directions": 1, "frames": 2, "unique_frames": 2,
            "columns": 2, "size": [2, 2], "hotspot": [-1, 1], "sheets": sheets, **extra}


def run_tool(root: Path, out: Path, *keys: str, factor: int = 2, filter_name: str = "bilinear",
             authorized: bool = True):
    args = [sys.executable, str(TOOL), "--source", str(root), "--out", str(out),
            "--factor", str(factor), "--filter", filter_name]
    if authorized:
        args.append("--authorized-art")
    return subprocess.run([*args, *keys], capture_output=True, text=True, check=False)


class UpscaleSpritesTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name) / "source"
        self.root.mkdir()
        self.out = Path(self.temp.name) / "hd"

    def rgba_sheet(self, name: str = "color.png"):
        image = Image.new("RGBA", (4, 2), (0, 0, 0, 0))
        image.paste((220, 0, 0, 255), (0, 0, 2, 2))
        image.paste((0, 0, 180, 255), (2, 0, 4, 2))
        image.save(self.root / name)
        return image

    def test_authorized_all_bicubic(self):
        for key in ("sign", "lamp"):
            self.rgba_sheet(key + ".png")
            write_doc(self.root, key, [animation("idle", [key + ".png"])])
        result = run_tool(self.root, self.out, "--all", factor=3, filter_name="bicubic")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(sorted(p.stem for p in self.out.glob("*.json")), ["lamp", "sign"])
        with Image.open(self.out / "sign.png") as image:
            self.assertEqual(image.size, (12, 6))
            self.assertEqual(image.getpixel((5, 3)), (220, 0, 0, 255))
        result = run_tool(self.root, self.out, "--all", "sign")
        self.assertNotEqual(result.returncode, 0)

    def test_rgba_batch_preserves_metadata_and_isolates_frames(self):
        self.rgba_sheet()
        self.rgba_sheet("other.png")
        original = write_doc(self.root, "sign", [
            animation("idle", ["color.png"], directions=2, frame_map=[0, 1, 1, 0]),
            animation("active", ["other.png"])
        ], scale=1.5)
        self.rgba_sheet("lamp.png")
        write_doc(self.root, "lamp", [animation("idle", ["lamp.png"])])
        before = (self.root / "sign.json").read_bytes()
        result = run_tool(self.root, self.out, "sign", "lamp", factor=3)
        self.assertEqual(result.returncode, 0, result.stderr)
        actual = json.loads((self.out / "sign.json").read_text())
        self.assertEqual(actual["scale"], 4.5)
        for old, new in zip(original["animations"], actual["animations"]):
            self.assertEqual(new["size"], [6, 6])
            self.assertEqual(new["hotspot"], [-3, 3])
            self.assertEqual({k: v for k, v in new.items() if k not in ("size", "hotspot")},
                             {k: v for k, v in old.items() if k not in ("size", "hotspot")})
        with Image.open(self.out / "color.png") as image:
            self.assertEqual(image.size, (12, 6))
            self.assertEqual(image.getpixel((5, 3)), (220, 0, 0, 255))
            self.assertEqual(image.getpixel((6, 3)), (0, 0, 180, 255))
        self.assertTrue((self.out / "lamp.json").is_file())
        self.assertEqual((self.root / "sign.json").read_bytes(), before)

    def test_alpha_has_no_hidden_rgb_bleed(self):
        image = self.rgba_sheet()
        image.putpixel((0, 0), (0, 255, 0, 0))
        image.save(self.root / "color.png")
        write_doc(self.root, "sign", [animation("idle", ["color.png"])])
        result = run_tool(self.root, self.out, "sign", factor=4)
        self.assertEqual(result.returncode, 0, result.stderr)
        with Image.open(self.out / "color.png") as enlarged:
            crop = enlarged.crop((0, 0, 8, 8))
            pixels = [crop.getpixel((x, y)) for y in range(8) for x in range(8)]
            partial = [p for p in pixels if 0 < p[3] < 255]
            self.assertTrue(partial)
            self.assertTrue(all(p[1] == 0 and p[2] == 0 for p in partial))

    def test_detail_preserves_alpha_and_does_not_sharpen_transparent_edges(self):
        image = Image.new("RGBA", (16, 8), (0, 0, 0, 0))
        for y in range(8):
            for x in range(1, 8):
                image.putpixel((x, y), (60 if x < 4 else 190, 80, 100, 255))
        image.save(self.root / "detail.png")
        write_doc(self.root, "sign", [animation("idle", ["detail.png"], size=[8, 8])])
        baseline = self.out.with_name("baseline")
        self.assertEqual(run_tool(self.root, baseline, "sign", filter_name="bicubic").returncode, 0)
        self.assertEqual(run_tool(self.root, self.out, "sign", filter_name="detail").returncode, 0)
        with Image.open(baseline / "detail.png") as a, Image.open(self.out / "detail.png") as b:
            self.assertEqual(a.getchannel("A").tobytes(), b.getchannel("A").tobytes())
            pairs = [(a.getpixel((x, y)), b.getpixel((x, y))) for y in range(a.height) for x in range(a.width)]
            self.assertTrue(all(p == q for p, q in pairs if p[3] < 255))
            self.assertTrue(any(p != q for p, q in pairs if p[3] == 255))
            self.assertEqual(b.crop((16, 0, 32, 16)).getbbox(), None)

    def test_indexed_palette_and_multiplane_pages_are_exact(self):
        palette = Image.new("RGB", (256, 2), (2, 4, 6))
        palette.save(self.root / "pal.png")
        for name, pixel in [("color0.png", (17, 255)), ("color1.png", (33, 255)),
                            ("depth0.png", (201, 255)), ("depth1.png", (99, 0)),
                            ("light.png", (31, 255)), ("pick.png", (255, 0)), ("shadow.png", (255, 255))]:
            image = Image.new("LA", (4, 2), pixel)
            image.save(self.root / name)
        original = write_doc(self.root, "stand", [
            animation("color", ["color0.png", "color1.png"], plane="color", frames=3, unique_frames=3, rows=1),
            animation("depth", ["depth0.png", "depth1.png"], plane="depth", frames=3, unique_frames=3, rows=1),
            animation("light", ["light.png"], plane="light"),
            animation("pick", ["pick.png"], plane="pick"),
            animation("shadow", ["shadow.png"], plane="shadow")
        ], pixels="indexed", kind="building", palettes="pal.png", palette_colors=256, palette_count=2,
            depth_extents=[4, 5, 6, 7])
        result = run_tool(self.root, self.out, "stand", filter_name="lanczos")
        self.assertEqual(result.returncode, 0, result.stderr)
        actual = json.loads((self.out / "stand.json").read_text())
        self.assertEqual(actual["depth_extents"], original["depth_extents"])
        self.assertEqual((self.root / "pal.png").read_bytes(), (self.out / "pal.png").read_bytes())
        for name, pixel in [("color0.png", (17, 255)), ("color1.png", (33, 255)),
                            ("depth1.png", (99, 0)), ("light.png", (31, 255)),
                            ("pick.png", (255, 0)), ("shadow.png", (255, 255))]:
            with Image.open(self.out / name) as image:
                self.assertEqual(image.mode, "LA")
                self.assertEqual(image.size, (8, 4))
                self.assertEqual(image.getpixel((0, 0)), pixel)
                if name in ("color1.png", "depth1.png"):
                    self.assertEqual(image.getpixel((7, 3)), (0, 0))

    def test_synthetic_demo_generates_preview_and_both_resolutions(self):
        demo = REPO / "tools" / "hd_sprite_demo.py"
        result = subprocess.run([sys.executable, str(demo), "--out", str(self.out), "--factor", "4"],
                                capture_output=True, text=True, check=False)
        self.assertEqual(result.returncode, 0, result.stderr)
        for key in ("signal_light", "wind_vane"):
            classic = json.loads((self.out / "classic" / "sprites" / (key + ".json")).read_text())
            hd = json.loads((self.out / "hd" / "sprites" / (key + ".json")).read_text())
            self.assertEqual(hd["scale"], 4)
            self.assertEqual(hd["animations"][0]["size"], [96, 96])
            self.assertEqual(classic["animations"][0]["size"], [24, 24])
        with Image.open(self.out / "comparison.png") as image:
            self.assertEqual(image.size, (600, 410))

    def test_rejects_invalid_later_sprite_without_partial_output(self):
        self.rgba_sheet()
        write_doc(self.root, "valid", [animation("idle", ["color.png"])])
        write_doc(self.root, "invalid", [animation("idle", ["absent.png"])])
        result = run_tool(self.root, self.out, "valid", "invalid")
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.out.exists())

    def test_rejects_parent_path(self):
        write_doc(self.root, "sign", [animation("idle", ["../outside.png"])])
        result = run_tool(self.root, self.out, "sign")
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.out.exists())

    def test_does_not_overwrite_or_run_without_permission_confirmation(self):
        self.rgba_sheet()
        write_doc(self.root, "sign", [animation("idle", ["color.png"])])
        result = run_tool(self.root, self.out, "sign", authorized=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.out.exists())
        self.out.mkdir()
        sentinel = self.out / "keep.txt"
        sentinel.write_text("keep")
        result = run_tool(self.root, self.out, "sign")
        self.assertNotEqual(result.returncode, 0)
        self.assertEqual(sentinel.read_text(), "keep")

    def test_rejects_bad_frame_map_and_oversized_page(self):
        self.rgba_sheet()
        write_doc(self.root, "sign", [animation("idle", ["color.png"], frame_map=[0, 2])])
        result = run_tool(self.root, self.out, "sign")
        self.assertNotEqual(result.returncode, 0)
        self.assertFalse(self.out.exists())
        write_doc(self.root, "sign", [animation("idle", ["color.png"], size=[1025, 2])])
        result = run_tool(self.root, self.out, "sign", factor=2)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("enlarged page exceeds", result.stderr)
        self.assertFalse(self.out.exists())


if __name__ == "__main__":
    unittest.main()
