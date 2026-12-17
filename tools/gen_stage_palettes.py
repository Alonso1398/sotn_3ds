#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generate palette definition headers for stages whose paldef was never
extracted upstream (NO1, NZ1, RNO1, RNZ1 - upstream issues #2401/#3667 and
the commented-out assets.us.yaml entries).

Reads the retail overlay binary (disks/us/ST/<ST>/<ST>.BIN), follows the stage
header's cluts[] pointer (offset 0x18) and the pal_def_* op lists it points to,
and writes generated (gitignored) headers under src/st/<st>/gen/:

  <st>_pal_<off>.h   palette colour arrays (u16 RGB555)
  palette_def.h      pal_def_* op lists + u_long* cluts[]
  palette_data.h   palette array definitions + palette_def.h include

The tracked src/st/<st>/palette_def.c is just
    #include "<st>.h"
    #include <gen/palette_data.h>
so a clean bootstrap regenerates everything with:
    python3 tools/gen_stage_palettes.py
"""
import argparse
import pathlib
import struct
import sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
UP = ROOT / 'build' / 'upstream'
BASE = 0x80180000
STAGES = ['NO1', 'NZ1', 'RNO1', 'RNZ1']

PAL_OP_NAMES = {
    1: 'PAL_COPY',
    2: 'PAL_UNK_OP2',
    3: 'PAL_UNK_OP3',
    4: 'PAL_GLOW_ANIM',
    5: 'PAL_BULK_COPY',
}


def parse_overlay(data, stage):
    def w(off):
        return struct.unpack_from('<I', data, off)[0]

    cluts_ptr = w(0x18)
    if not (BASE <= cluts_ptr < BASE + len(data)):
        raise SystemExit(f'{stage}: bad cluts pointer {cluts_ptr:#x}')
    cluts_off = cluts_ptr - BASE

    cluts_addrs = []
    off = cluts_off
    while off + 4 <= len(data):
        v = w(off)
        if BASE <= v < BASE + len(data) and (v - BASE) < cluts_off:
            cluts_addrs.append(v - BASE)
            off += 4
        else:
            break
    if not cluts_addrs:
        raise SystemExit(f'{stage}: empty cluts[] at {cluts_off:#x}')

    defs = []
    for def_off in cluts_addrs:
        op = w(def_off)
        flags = op & 0xC000
        kind = op & 0x3FFF
        freq = op >> 16
        if kind not in PAL_OP_NAMES:
            raise SystemExit(f'{stage}: bad palette op {op:#x} at {def_off:#x}')
        p = def_off + 4
        if kind in (1, 5):
            entries = []
            while True:
                dst = w(p)
                p += 4
                if dst == 0xFFFFFFFF:
                    break
                length = w(p)
                p += 4
                src = w(p)
                p += 4
                if not (BASE <= src < BASE + len(data)):
                    raise SystemExit(f'{stage}: bad palette ptr {src:#x}')
                entries.append((dst, length, src - BASE))
            defs.append(dict(off=def_off, kind=kind, flags=flags, freq=freq,
                             entries=entries))
        else:
            dst = w(p)
            p += 4
            count = w(p)
            p += 4
            refs = []
            while True:
                v = w(p)
                p += 4
                if v == 0xFFFFFFFF:
                    break
                if not (BASE <= v < BASE + len(data)):
                    raise SystemExit(f'{stage}: bad palette ptr {v:#x}')
                refs.append((v - BASE, count))
            defs.append(dict(off=def_off, kind=kind, flags=flags, freq=freq,
                             dst=dst, count=count, refs=refs))
    return defs


def collect_palettes(data, stage, defs):
    """Map offset -> (length, colors). Reject overlaps with differing length."""
    pal = {}
    for d in defs:
        refs = []
        if d['kind'] in (1, 5):
            refs = [(src, length) for (_dst, length, src) in d['entries']]
        else:
            refs = d['refs']
        for src, length in refs:
            if src + length * 2 > len(data):
                raise SystemExit(f'{stage}: palette {src:#x} len {length} past EOF')
            if src in pal and pal[src][0] != length:
                raise SystemExit(f'{stage}: palette {src:#x} length mismatch')
            if src not in pal:
                colors = struct.unpack_from(f'<{length}H', data, src)
                pal[src] = (length, colors)
    return pal


def palette_name(stage, off):
    return f'{stage.lower()}_pal_{off:05X}'


def resolve_ref(pal, src):
    """Return (name, offset_in_u16). Handles refs into the middle of another."""
    if src in pal:
        return palette_name_for[src], 0
    for base_off in sorted(pal):
        ln = pal[base_off][0]
        if base_off <= src < base_off + ln * 2 and (src - base_off) % 2 == 0:
            return palette_name(base_stage, base_off), (src - base_off) // 2
    raise SystemExit(f'palette ref {src:#x} not covered by any palette')


def emit_stage(stage, bin_path, out_dir):
    global base_stage, palette_name_for
    base_stage = stage
    data = bin_path.read_bytes()
    defs = parse_overlay(data, stage)
    pal = collect_palettes(data, stage, defs)
    palette_name_for = {off: palette_name(stage, off) for off in pal}

    out_dir.mkdir(parents=True, exist_ok=True)

    # Remove stale generated palette files for this stage
    for old in out_dir.glob(f'{stage.lower()}_pal_*.h'):
        old.unlink()

    for off in sorted(pal):
        length, colors = pal[off]
        lines = ['// clang-format off']
        for i in range(0, length, 16):
            chunk = colors[i:i + 16]
            lines.append(','.join(f'0x{c:04X}' for c in chunk) + ',')
        (out_dir / f'{palette_name(stage, off)}.h').write_text('\n'.join(lines) + '\n')

    hdr = ['// clang-format off',
           f'// Generated by tools/gen_stage_palettes.py from {bin_path.name} (disc data)']
    for off in sorted(pal):
        hdr.append(f'extern u16 {palette_name(stage, off)}[];')
    for i, d in enumerate(defs):
        hdr.append(f'static u_long* pal_def_{i}[] = {{')
        op_name = PAL_OP_NAMES[d['kind']]
        if d['flags']:
            hdr.append(f'    MAKE_PAL_OP({op_name} | 0x{d["flags"]:04X}, {d["freq"]}),')
        else:
            hdr.append(f'    MAKE_PAL_OP({op_name}, {d["freq"]}),')
        if d['kind'] in (1, 5):
            for dst, length, src in d['entries']:
                name, offs = resolve_ref(pal, src)
                ref = name if offs == 0 else f'(u16*){name} + 0x{offs:X}'
                if offs == 0:
                    hdr.append(f'    PAL_BULK_(0x{dst:04X}, {ref}, 0x{length:X}),')
                else:
                    hdr.append(f'    PAL_COPY_DATA_(0x{dst:04X}, {ref}, 0x{length:X}),')
        else:
            hdr.append(f'    (u_long*)0x{d["dst"]:04X}, (u_long*)0x{d["count"]:X},')
            for src, _length in d['refs']:
                name, offs = resolve_ref(pal, src)
                ref = name if offs == 0 else f'(u16*){name} + 0x{offs:X}'
                hdr.append(f'    (u_long*)({ref}),')
        hdr.append('    PAL_TERMINATE(),')
        hdr.append('};')
    hdr.append('u_long* cluts[] = {')
    for i in range(len(defs)):
        hdr.append(f'    (u_long*)&pal_def_{i},')
    hdr.append('};')
    (out_dir / 'palette_def.h').write_text('\n'.join(hdr) + '\n')

    inc = ['// generated by tools/gen_stage_palettes.py (disc data)']
    for off in sorted(pal):
        name = palette_name(stage, off)
        inc += [f'u16 {name}[] = {{',
                f'#include <gen/{name}.h>',
                '};']
    inc.append('#include <gen/palette_def.h>')
    (out_dir / 'palette_data.h').write_text('\n'.join(inc) + '\n')

    print(f'{stage}: {len(defs)} pal_defs, {len(pal)} palettes '
          f'({sum(l for l, _ in pal.values())} colors)')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--disks', default=str(UP / 'disks' / 'us'),
                    help='retail PS1 extraction root (contains ST/<ST>/<ST>.BIN)')
    ap.add_argument('stages', nargs='*', default=STAGES)
    args = ap.parse_args()
    disks = pathlib.Path(args.disks)
    if not (disks / 'ST').is_dir() and (ROOT / 'build/upstream/disks/us-retail/ST').is_dir():
        disks = ROOT / 'build/upstream/disks/us-retail'
    ok = True
    for stage in args.stages:
        bin_path = disks / 'ST' / stage / f'{stage}.BIN'
        if not bin_path.is_file():
            print(f'{stage}: missing {bin_path}', file=sys.stderr)
            ok = False
            continue
        emit_stage(stage, bin_path, UP / 'src' / 'st' / stage.lower() / 'gen')
    return 0 if ok else 1


if __name__ == '__main__':
    raise SystemExit(main())
