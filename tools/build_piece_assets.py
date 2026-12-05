#!/usr/bin/env python3
"""Rasterize the bundled SVGs and create Cburnett-based fairy compounds.

Offline development tool, not needed by the GUI or Windows build. Requires
Pillow and resvg-py; see assets/pieces/cburnett/README.md for attribution.
"""
from pathlib import Path
from io import BytesIO
from PIL import Image, ImageDraw
import resvg_py

ROOT = Path(__file__).resolve().parents[1] / "assets/pieces/cburnett"
SIZE = 256

for group in ("standard", "shogi", "xiangqi"):
    out = ROOT / group
    out.mkdir(exist_ok=True)
    for svg in sorted((ROOT / "source" / group).glob("*.svg")):
        image = Image.open(BytesIO(resvg_py.svg_to_bytes(svg_path=str(svg), width=SIZE, height=SIZE, dpi=96))).convert("RGBA")
        # Preserve the SVG's aspect ratio within a transparent square.
        image.thumbnail((SIZE, SIZE), Image.Resampling.LANCZOS)
        canvas = Image.new("RGBA", (SIZE, SIZE))
        canvas.alpha_composite(image, ((SIZE - image.width) // 2, (SIZE - image.height) // 2))
        canvas.save(out / (svg.stem + ".png"), optimize=True)

# Differentiable compound pieces, composed solely from GPLv2+ Cburnett art:
# the full-size base piece plus a small knight emblem, denoting knight movement.
for side in "wb":
    for name, base in (("Archbishop", "B"), ("Chancellor", "R"), ("Amazon", "Q")):
        canvas = Image.open(ROOT / "standard" / f"{side}{base}.png").convert("RGBA")
        knight = Image.open(ROOT / "standard" / f"{side}N.png").convert("RGBA")
        knight = knight.resize((96, 96), Image.Resampling.LANCZOS)
        draw = ImageDraw.Draw(canvas)
        draw.ellipse((153, 150, 251, 248), fill=(247, 244, 231, 245), outline=(36, 34, 30, 255), width=4)
        canvas.alpha_composite(knight, (154, 151))
        canvas.save(ROOT / "fairy" / f"{side}{name}.png", optimize=True)
