#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Generate port/3ds/game_sources.cmake from the pinned tree's CMake lists.

The upstream PC build keeps curated SOURCE_FILES_* lists in CMakeLists.txt.
Reuse every leaf list for the 3DS static target (where each overlay is compiled
in with per-module symbol renaming), and add the mod-only stages that live
outside the vanilla CMake lists.
"""
from __future__ import annotations

import argparse
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
UP = ROOT / "build" / "upstream"
OUT = ROOT / "port" / "3ds" / "game_sources.cmake"

# v1.5 had a manually curated PC list (the entry point comes from port/3ds).
# Keep the same intent with the v1.6 source names: all upstream PC files except
# main.c, plus the playable Maria glue.
PC_EXCLUDE = {"src/pc/main.c"}
# v1.6 resident systems: upstream builds them into BIN/ULTIMATE.BIN and loads
# it at boot; the 3DS links the same feature files statically.
RESIDENT_SOURCES = [
    "mods/sotn-ultimate/src/resident/resident.c",
    "mods/sotn-ultimate/src/characters/shared/dracula_intro.c",
    "mods/sotn-ultimate/src/screen/screen_default.c",
    "mods/sotn-ultimate/src/demo/demo.c",
    "mods/sotn-ultimate/src/items/hand_order.c",
    "mods/sotn-ultimate/src/balance/balance.c",
    "mods/sotn-ultimate/src/minimap/minimap.c",
    "mods/sotn-ultimate/src/balance/jewel.c",
    "mods/sotn-ultimate/src/input/pad.c",
    "mods/sotn-ultimate/src/input/rumble.c",
    "mods/sotn-ultimate/src/characters/richter/ric_moves.c",
    "mods/sotn-ultimate/src/audio/sound_tracks.c",
    "mods/sotn-ultimate/src/audio/xa_loop.c",
    "mods/sotn-ultimate/src/audio/inv_music.c",
    "mods/sotn-ultimate/src/audio/cd_borrow.c",
    "mods/sotn-ultimate/src/progression/vessel.c",
    "mods/sotn-ultimate/src/credits/credits.c",
    "mods/sotn-ultimate/src/audio/jp_sfx.c",
    "mods/sotn-ultimate/src/hud/hud_hearts.c",
    "mods/sotn-ultimate/src/screen/fullscreen.c",
    "mods/sotn-ultimate/src/pause_menu/exit.c",
    "mods/sotn-ultimate/src/main_menu/filecentre.c",
    "mods/sotn-ultimate/src/pause_menu/options.c",
    "mods/sotn-ultimate/src/pause_menu/dub_text.c",
    "mods/sotn-ultimate/src/subtitles/subtitles_scan.c",
    "mods/sotn-ultimate/src/subtitles/subtitles.c",
    "mods/sotn-ultimate/src/banners/jp_banner_load.c",
    "mods/sotn-ultimate/src/enemies/enemy_names.c",
    "mods/sotn-ultimate/src/characters/shared/char_banks.c",
    "mods/sotn-ultimate/src/input/movie_pad.c",
]
PC_EXTRA = RESIDENT_SOURCES

# Mod-only stages live outside src/ and are not in the vanilla CMakeLists.
MOD_STAGES = {
    "GDN": ("src/pc/stages/stage_gdn.c", "mods/sotn-ultimate/src/garden/gdn"),
    "PRS": ("src/pc/stages/stage_prs.c", "mods/sotn-ultimate/src/prison/prs"),
    "RGDN": ("src/pc/stages/stage_rgdn.c", "mods/sotn-ultimate/src/garden/rgdn"),
    "RPRS": ("src/pc/stages/stage_rprs.c", "mods/sotn-ultimate/src/prison/rprs"),
    "SLB": ("src/pc/stages/stage_slb.c", "mods/sotn-ultimate/src/garden/slb"),
}


def extract(text: str, name: str) -> list[str]:
    match = re.search(
        rf"(?ims)^\s*set\s*\(\s*{re.escape(name)}\b(.*?)^\s*\)\s*$", text
    )
    if not match:
        return []
    files: list[str] = []
    for raw in match.group(1).splitlines():
        line = raw.strip()
        if not line or line.startswith("#") or "${" in line:
            continue
        if line.startswith(("if(", "if ", "else", "endif")):
            continue
        line = line.split("#", 1)[0].strip()
        if line:
            files.append(line)
    return files


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--upstream", type=Path, default=UP)
    ap.add_argument("--out", type=Path, default=OUT)
    args = ap.parse_args()
    text = (args.upstream / "CMakeLists.txt").read_text(encoding="utf-8")

    names = sorted(
        {
            m.group(1).upper()
            for m in re.finditer(
                r"(?im)^\s*set\s*\(\s*(SOURCE_FILES_[A-Za-z0-9_]+)\b", text
            )
        }
    )
    lists = {name: extract(text, name) for name in names}

    pc = [p for p in lists.pop("SOURCE_FILES_PC", []) if p not in PC_EXCLUDE]
    for extra in PC_EXTRA:
        if extra not in pc and (args.upstream / extra).is_file():
            pc.append(extra)

    # Files v1.6 needs on the static target that its CMake list omits.
    EXTRA_STAGE_SOURCES = {
        "NO4": ["src/st/no4/d_water_data.c", "src/st/no4/water_effects.c"],
    }
    for stage, extras in EXTRA_STAGE_SOURCES.items():
        key = f"SOURCE_FILES_STAGE_{stage}"
        if key in lists:
            for extra in extras:
                if (args.upstream / extra).is_file() and extra not in lists[key]:
                    lists[key].append(extra)

    # Mod-only stages: wrapper + every C source under their directory (including
    # generated gen/*.c and gen/us/*.c). Sorted for deterministic CMake output.
    for stage, (wrapper, directory) in MOD_STAGES.items():
        key = f"SOURCE_FILES_STAGE_{stage}"
        if lists.get(key):
            continue
        base = args.upstream / directory
        if not base.is_dir():
            continue
        files = []
        if (args.upstream / wrapper).is_file():
            files.append(wrapper)
        files += sorted(
            str(p.relative_to(args.upstream)).replace("\\", "/")
            for p in base.rglob("*.c")
        )
        lists[key] = files

    lines = [
        "# Generated by tools/gen_3ds_sources.py from the pinned CMakeLists.",
        "# Do not edit by hand; re-run after changing the upstream pin.",
        "",
        "set(GAME_SOURCE_FILES_PC",
    ]
    lines += [f"    ${{REPO}}/{rel}" for rel in pc]
    lines += [")", ""]

    wanted = [
        "SOURCE_FILES_DRA",
        "SOURCE_FILES_RIC",
        "SOURCE_FILES_MARIA",
    ]
    wanted += [n for n in names if n.startswith(("SOURCE_FILES_STAGE_", "SOURCE_FILES_BOSS_"))]
    wanted += [f"SOURCE_FILES_STAGE_{s}" for s in MOD_STAGES]
    seen = set()
    for name in wanted:
        if name in seen or name == "SOURCE_FILES_CORE":
            continue
        seen.add(name)
        rels = lists.get(name, [])
        if not rels:
            continue
        target = name.replace("SOURCE_FILES_", "GAME_SOURCE_FILES_")
        lines.append(f"set({target}")
        if name == "SOURCE_FILES_MARIA" and "src/pc/pl_maria.c" not in rels and (
            args.upstream / "src/pc/pl_maria.c"
        ).is_file():
            lines.append("    ${REPO}/src/pc/pl_maria.c")
        lines += [f"    ${{REPO}}/{rel}" for rel in rels]
        lines += [")", ""]

    # Saturn Maria is a second compilation of src/ric through the port's
    # renamed wrapper sources.
    ric_maria = sorted((ROOT / "port" / "3ds" / "ric_maria").glob("*.c"))
    if ric_maria:
        lines.append("set(GAME_SOURCE_FILES_RIC_MARIA")
        lines += [f"    ${{CMAKE_CURRENT_SOURCE_DIR}}/ric_maria/{p.name}" for p in ric_maria]
        lines += [")", ""]

    args.out.write_text("\n".join(lines), encoding="utf-8")
    print(f"wrote {args.out} ({len(lists)} source lists)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
