#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generate the 3DS Home Menu banner sound.

The Home Menu icon and banner are original authored assets checked into
port/3ds/assets (icon.svg is the source for icon.png; banner.png is the
text-only title banner). This script only regenerates banner.wav so running it
does not overwrite that artwork:

    build/upstream/.venv/bin/python tools/gen_3ds_assets.py
"""

from __future__ import annotations

import argparse
import math
import struct
import wave
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
DEFAULT_OUT = ROOT / "port" / "3ds" / "assets"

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
    make_banner_wav(out / "banner.wav")
    print(f"{out / 'banner.wav'} ({(out / 'banner.wav').stat().st_size} bytes)")
    for name in ("icon.png", "icon.svg", "banner.png"):
        path = out / name
        if path.exists():
            print(f"{path} (kept; authored asset)")


if __name__ == "__main__":
    main()
