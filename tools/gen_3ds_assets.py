#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generate the 3DS Home Menu icon, banner and banner sound.

The outputs are original artwork (no game assets). They are intentionally
simple and generated from code so they can be regenerated reproducibly:

    build/upstream/.venv/bin/python tools/gen_3ds_assets.py
"""

from __future__ import annotations

import argparse
import math
import struct
import wave
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
DEFAULT_OUT = ROOT / "port" / "3ds" / "assets"

FONT_BOLD = "/usr/share/fonts/TTF/DejaVuSans-Bold.ttf"
FONT_REG = "/usr/share/fonts/TTF/DejaVuSans.ttf"


def font(path: str, size: int):
    try:
        return ImageFont.truetype(path, size)
    except OSError:
        return ImageFont.load_default()


def make_icon(path: Path) -> None:
    size = 48
    img = Image.new("RGBA", (size, size), (12, 5, 10, 255))
    draw = ImageDraw.Draw(img)
    # dark red glow
    for i in range(18, 0, -1):
        a = int(120 * (i / 18) ** 2)
        draw.ellipse(
            (24 - i, 24 - i, 24 + i, 24 + i),
            fill=(80 + i * 4, 8, 20, a),
        )
    # gold crescent
    draw.ellipse((10, 8, 38, 40), fill=(233, 196, 91, 255))
    draw.ellipse((18, 11, 42, 37), fill=(12, 5, 10, 255))
    # small cross / castle spire
    draw.rectangle((22, 6, 26, 18), fill=(233, 196, 91, 255))
    draw.rectangle((18, 10, 30, 12), fill=(233, 196, 91, 255))
    img.save(path)


def make_banner(path: Path) -> None:
    w, h = 256, 128
    img = Image.new("RGB", (w, h), (8, 3, 10))
    draw = ImageDraw.Draw(img)
    for y in range(h):
        t = y / (h - 1)
        r = int(8 + 38 * t)
        g = int(3 + 6 * t)
        b = int(10 + 28 * t)
        draw.line((0, y, w, y), fill=(r, g, b))
    draw.rectangle((3, 3, w - 4, h - 4), outline=(156, 122, 38), width=2)
    draw.rectangle((7, 7, w - 8, h - 8), outline=(60, 30, 18), width=1)
    title = font(FONT_BOLD, 34)
    sub = font(FONT_BOLD, 15)
    small = font(FONT_REG, 11)
    draw.text((18, 18), "SOTN", font=title, fill=(233, 196, 91))
    draw.text((18, 54), "3DS", font=title, fill=(240, 236, 224))
    draw.text((20, 92), "Ultimate · New 3DS", font=sub, fill=(210, 90, 96))
    draw.text((20, 110), "native homebrew", font=small, fill=(145, 150, 189))
    img.save(path)


def make_banner_wav(path: Path) -> None:
    rate = 22050
    seconds = 1.4
    n = int(rate * seconds)
    frames = bytearray()
    for i in range(n):
        t = i / rate
        env = min(1.0, t / 0.05) * max(0.0, 1.0 - t / seconds)
        # soft two-note chime
        f = 220.0 if t < 0.55 else 277.18
        s = math.sin(2 * math.pi * f * t) + 0.4 * math.sin(2 * math.pi * f * 2 * t)
        v = int(max(-1.0, min(1.0, 0.22 * env * s)) * 32767)
        frames += struct.pack("<h", v)
    with wave.open(str(path), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes(bytes(frames))


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT)
    args = ap.parse_args()
    out = args.out.expanduser().resolve()
    out.mkdir(parents=True, exist_ok=True)
    make_icon(out / "icon.png")
    make_banner(out / "banner.png")
    make_banner_wav(out / "banner.wav")
    for name in ("icon.png", "banner.png", "banner.wav"):
        print(f"{out / name} ({(out / name).stat().st_size} bytes)")


if __name__ == "__main__":
    main()
