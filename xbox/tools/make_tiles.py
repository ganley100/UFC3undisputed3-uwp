#!/usr/bin/env python3
"""Draws the Xbox tiles for the three games: plain original art, name only.

    make_tiles.py <out-dir>    -> <out-dir>/<title>/Assets/*.png
"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf"
TITLES = {
    # folder: (top line, bottom line, accent colour)
    "ufc3": ("UFC", "UNDISPUTED 3", (212, 160, 23)),
    "ufc3reborn": ("UFC 3", "REBORN", (200, 40, 40)),
    "ufcforever": ("UFC", "FOREVER", (40, 140, 220)),
}
SIZES = {
    "StoreLogo.png": (50, 50),
    "Square44x44Logo.png": (44, 44),
    "Square150x150Logo.png": (150, 150),
    "Wide310x150Logo.png": (310, 150),
    "SplashScreen.png": (620, 300),
}


def fit(draw, text, width, height):
    size = height
    while size > 6:
        f = ImageFont.truetype(FONT, size)
        l, t, r, b = draw.textbbox((0, 0), text, font=f)
        if r - l <= width and b - t <= height:
            return f
        size -= 1
    return ImageFont.truetype(FONT, 6)


def tile(w, h, top, bottom, accent):
    img = Image.new("RGB", (w, h), (12, 12, 16))
    d = ImageDraw.Draw(img)
    bar = max(2, h // 25)
    d.rectangle([0, h - bar, w, h], fill=accent)
    small = min(w, h) < 60
    lines = [top] if small else [top, bottom]
    pad = w // 10
    usable_h = (h - bar) * (0.8 if small else 0.7)
    heights = [0.55, 0.3] if not small else [0.7]
    y = (h - bar - usable_h) / 2
    for text, share in zip(lines, heights):
        f = fit(d, text, w - 2 * pad, int(usable_h * share))
        l, t, r, b = d.textbbox((0, 0), text, font=f)
        colour = (240, 240, 240) if text == lines[0] else accent
        d.text(((w - (r - l)) / 2 - l, y - t), text, font=f, fill=colour)
        y += usable_h * share + usable_h * 0.1
    return img


out = Path(sys.argv[1])
for folder, (top, bottom, accent) in TITLES.items():
    assets = out / folder / "Assets"
    assets.mkdir(parents=True, exist_ok=True)
    for name, (w, h) in SIZES.items():
        tile(w, h, top, bottom, accent).save(assets / name)
print("tiles written to", out)
