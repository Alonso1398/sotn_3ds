# SPDX-License-Identifier: AGPL-3.0-or-later
"""Command-line interface for the SOTN 3DS builder."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path

from . import __version__
from .disc import DiscError, DiscImage, validate
from .install import InstallError, stage

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_APP_DIR = ROOT / "dist"
DEFAULT_KNOWN_ULTIMATE = "901d74656aedbd8da3050d6a3716f32f"


def _parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(
        prog="sotn3ds-builder",
        description=(
            "Validate a Castlevania: Symphony of the Night Track 1 .bin and "
            "stage an SD card for the native 3DS port. The disc image is never "
            "uploaded or modified."
        ),
    )
    p.add_argument("--bin", type=Path, required=True, help="Track 1 .bin (Ultimate v1.4)")
    target = p.add_mutually_exclusive_group()
    target.add_argument("--sd", type=Path, help="mounted SD card root")
    target.add_argument(
        "--out",
        type=Path,
        help="staging directory used as the SD root (writes <out>/3ds/sotn/)",
    )
    p.add_argument(
        "--app",
        type=Path,
        default=DEFAULT_APP_DIR,
        help=f"directory containing SOTN3DS.cia/.3dsx (default: {DEFAULT_APP_DIR})",
    )
    p.add_argument(
        "--copy-bin",
        action="store_true",
        help="also copy game.bin to the card (for direct-mode/XA use)",
    )
    p.add_argument(
        "--no-extract",
        action="store_true",
        help="do not extract the ISO9660 tree (use existing disks/us data)",
    )
    p.add_argument(
        "--no-copy-bin",
        action="store_true",
        help="compatibility no-op; game.bin is not copied by default",
    )
    p.add_argument("--dry-run", action="store_true", help="print actions without writing")
    p.add_argument("--verify", action="store_true", help="validate the image and exit")
    p.add_argument(
        "--force",
        action="store_true",
        help="replace existing game.bin / application files",
    )
    p.add_argument("--json", action="store_true", help="machine-readable summary")
    p.add_argument("--version", action="version", version=f"%(prog)s {__version__}")
    return p


def _summary(disc: DiscImage) -> dict:
    return {
        "file": str(disc.path),
        "size": disc.size,
        "md5": disc.md5,
        "name": disc.display_name,
        "version": disc.info.key if disc.info else "unknown",
        "installable": disc.installable,
        "iso9660": disc.iso9660,
    }


def main(argv: list[str] | None = None) -> int:
    args = _parser().parse_args(argv)

    if not args.verify and args.sd is None and args.out is None:
        print("error: pass --sd or --out (or --verify)", file=sys.stderr)
        return 2
    if args.sd is not None and args.out is not None:
        print("error: --sd and --out are mutually exclusive", file=sys.stderr)
        return 2

    try:
        disc = validate(args.bin)
    except DiscError as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    summary = _summary(disc)
    if args.json:
        print(json.dumps(summary, indent=2))
    else:
        print(f"detected: {disc.display_name}")
        print(f"  file:   {disc.path}")
        print(f"  size:   {disc.size:,} bytes")
        print(f"  md5:    {disc.md5}")
        print("  format: raw MODE2/2352, ISO9660")

    if args.verify:
        return 0

    target = args.sd if args.sd is not None else args.out
    assert target is not None
    try:
        staged = stage(
            disc,
            target,
            args.app if args.app is not None else None,
            extract_data=not args.no_extract,
            copy_bin=args.copy_bin and not args.no_copy_bin,
            dry_run=args.dry_run,
            force=args.force,
        )
    except (InstallError, OSError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2

    if args.json:
        print(
            json.dumps(
                {
                    **summary,
                    "target": str(staged.root),
                    "data_dir": str(staged.data_dir),
                    "app_files": [str(p) for p in staged.app_files],
                },
                indent=2,
            )
        )
    else:
        print()
        print(f"ready: {staged.root}")
        if args.dry_run:
            print("dry run: nothing was written")
        elif staged.app_files:
            print("install SOTN3DS.cia with FBI, or launch SOTN3DS.3dsx from the Homebrew Launcher.")
        else:
            print(
                "application binaries are not staged yet; build them and re-run "
                "with --app <dir> (see docs/BUILDING.md)."
            )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
