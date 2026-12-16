#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Extract the PSP font glyph tables (Krom2RawAdd) from the PSP disc's PS.ELF.

The PS1 version draws its 12x16 menu text by asking the BIOS for a glyph bitmap
(`Krom2RawAdd`, an SJIS font call) and uploading it into VRAM as it draws
(src/dra/menu.c func_800F98AC / func_800F99B8 -> func_80106A28 -> Krom2RawAdd).
On the PC target those two renderers are `VERSION_PC` stubs because there is no
BIOS; the PSP release replaced Krom2RawAdd with its own glyph tables
(src/main_psp/280FC.c). The 3DS port does the same, so it needs those three
tables, which are PSP disc data (not in this repository).

The blobs are raw (config/assets.pspeu.yaml: `rawgfx`):
    D_psp_089467C4  0x047EB8  15720 bytes  = 16 x 7860 x 1bpp  (hiragana/katakana)
    D_psp_0894A52C  0x04BC20  88952 bytes  = 16 x 44476 x 1bpp (kanji)
    D_psp_089600A4  0x061798  7412 bytes   = 16 x 3706 x 1bpp
Each glyph is 30 bytes: 15 rows of 2 bytes (16x15 bitmap expanded to 16x16 by
func_80106A28).

Usage:
    tools/extract_psp_font.py [PS.ELF]      # default: build/upstream/disks/psp/PS.ELF
It writes build/upstream/src/main_psp/gen/D_psp_*.h (gitignored, like every
other generated asset).
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
OUT_DIR = ROOT / "build/upstream/src/main_psp/gen"
DEFAULT_ELF = ROOT / "build/upstream/disks/psp/PS.ELF"

# (name, file offset, width, height, bpp) - sizes from config/assets.pspeu.yaml;
# the next entry's offset confirms each: 0x4BC20-0x47EB8 = 15720,
# 0x61798-0x4BC20 = 88952, 0x6348C-0x61798 = 7412.
TABLES = [
    ("D_psp_089467C4", 0x047EB8, 16, 7860, 1),
    ("D_psp_0894A52C", 0x04BC20, 16, 44476, 1),
    ("D_psp_089600A4", 0x061798, 16, 3706, 1),
]


def main():
    elf = Path(sys.argv[1]) if len(sys.argv) > 1 else DEFAULT_ELF
    if not elf.exists():
        raise SystemExit(f"PS.ELF not found: {elf}\n"
                         "Extract the PSP disc first (see docs/BUILDING.md).")
    data = elf.read_bytes()
    if data[:4] != b"\x7fELF":
        raise SystemExit(f"not an ELF: {elf}")
    # The asset offsets are relative to the loaded image (vaddr 0x08900000),
    # not to the file: the ELF's PT_LOAD starts at file offset 0x16F4, so
    # 0x47EB8 in config/assets.pspeu.yaml is file offset 0x16F4 + 0x47EB8.
    # (Reading the raw file offset gives a shifted, wrong glyph table.)
    import struct

    phoff = struct.unpack_from("<I", data, 0x1C)[0]
    phentsize, phnum = struct.unpack_from("<HH", data, 0x2A)
    load_off = load_vaddr = None
    for i in range(phnum):
        rec = struct.unpack_from("<IIIIII", data, phoff + i * phentsize)
        if rec[0] == 1:  # PT_LOAD
            load_off, load_vaddr = rec[1], rec[2]
            break
    if load_off is None:
        raise SystemExit("no PT_LOAD segment in the ELF")
    base = load_off - (load_vaddr - 0x08900000)  # = 0x16F4 for this ELF

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    for name, off, w, h, bpp in TABLES:
        size = w * h * bpp // 8
        foff = base + off
        blob = data[foff : foff + size]
        if len(blob) != size:
            raise SystemExit(f"{name}: short read at 0x{off:X}")
        lines = ["// clang-format off"]
        for i in range(0, size, 16):
            lines.append(",".join(f"0x{b:02X}" for b in blob[i : i + 16]) + ",")
        (OUT_DIR / f"{name}.h").write_text("\n".join(lines) + "\n")
        print(f"{name}.h  {size} bytes at file 0x{foff:X} (image 0x{off:X})  ({size // 30} glyphs of 30 B)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
