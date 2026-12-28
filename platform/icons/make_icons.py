#!/usr/bin/env python3
"""Draw the app icon at every size (macOS, needs Pillow): the artwork of platform/switch/icon.jpg."""
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont
import math
import subprocess
import tempfile

HERE = Path(__file__).parent
FONT = "/System/Library/Fonts/Supplemental/Arial Bold.ttf"
BG, ORANGE, GREY, DIAL, WHITE = (11, 13, 22), (255, 140, 32), (58, 66, 80), (36, 42, 48), (245, 245, 245)


def art(size, scale=1.0, background=True):
    n = 2048
    k = n / 256 * scale
    off = (n - 256 * k) / 2
    im = Image.new("RGBA", (n, n), BG + (255,) if background else (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    p = lambda x, y: (off + x * k, off + y * k)
    box = lambda cx, cy, r: [*p(cx - r, cy - r), *p(cx + r, cy + r)]
    d.arc(box(128, 87, 70), 135, 405, fill=GREY + (255,), width=round(17 * k))
    d.arc(box(128, 87, 70), 135, 325, fill=ORANGE + (255,), width=round(17 * k))
    d.ellipse(box(128, 87, 46), fill=DIAL + (255,))
    a = math.radians(-35)
    ux, uy, hw = math.cos(a), math.sin(a), 6.5
    q = [(128 + ux * r - uy * s, 87 + uy * r + ux * s) for r, s in ((13, -hw), (40, -hw), (40, hw), (13, hw))]
    d.polygon([p(*c) for c in q], fill=WHITE + (255,))
    f = ImageFont.truetype(FONT, round(60 * k))
    left, _, right, _ = d.textbbox((0, 0), "daw4all", font=f, anchor="ls")
    f = ImageFont.truetype(FONT, round(60 * k * 218 * k / (right - left)))
    d.text(p(17, 220), "daw4all", font=f, fill=WHITE + (255,), anchor="ls")
    d.rectangle([*p(18, 234), *p(165, 239)], fill=ORANGE + (255,))
    return im.resize((size, size), Image.LANCZOS)


big = art(1024)
big.resize((512, 512), Image.LANCZOS).convert("RGB").save(HERE / "daw4all.png", optimize=True)
big.save(HERE / "daw4all.ico", sizes=[(s, s) for s in (16, 24, 32, 48, 64, 128, 256)])
# Android cuts its own shape out of the icon: keep the artwork inside the safe middle
art(432, 0.60, background=False).save(HERE / "android-foreground.png", optimize=True)
with tempfile.TemporaryDirectory() as t:
    t = Path(t) / "daw4all.iconset"
    t.mkdir()
    # macOS icons are a rounded tile with a margin around it
    tile = art(824)
    mask = Image.new("L", (3296, 3296), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, 3295, 3295], 740, fill=255)
    mac = Image.new("RGBA", (1024, 1024), (0, 0, 0, 0))
    mac.paste(tile, (100, 100), mask.resize((824, 824), Image.LANCZOS))
    for s in (16, 32, 128, 256, 512):
        mac.resize((s, s), Image.LANCZOS).save(t / f"icon_{s}x{s}.png")
        mac.resize((s * 2, s * 2), Image.LANCZOS).save(t / f"icon_{s}x{s}@2x.png")
    subprocess.run(["iconutil", "-c", "icns", t, "-o", HERE / "daw4all.icns"], check=True)
