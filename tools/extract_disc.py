#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Extract the ISO9660 tree from a PlayStation 1 Track 1 image.

Thin CLI over builder.sotn3ds_builder.iso, the same extractor the installer
uses. The decomp's `sotn-disk` tool panics on SOTN Ultimate's larger directory;
this path is dependency-free and handles MODE1/MODE2 2352 images.

    python tools/extract_disc.py --bin game.bin --out disks/us
    python tools/extract_disc.py --bin game.bin --list
    python tools/extract_disc.py --bin disc.iso --out disks/us   # plain ISO too
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT))

from builder.sotn3ds_builder.iso import (  # noqa: E402
    ExtractError,
    extract,
    list_files,
)


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("--bin", type=Path, required=True, help="Track 1 .bin or .iso")
    ap.add_argument("--out", type=Path, help="output directory")
    ap.add_argument("--list", action="store_true", help="list files, do not extract")
    ap.add_argument("--force", action="store_true", help="overwrite existing files")
    args = ap.parse_args(argv)

    path = args.bin.expanduser().resolve()
    if not path.is_file():
        print(f"error: not a file: {path}", file=sys.stderr)
        return 2
    if not args.list and args.out is None:
        print("error: pass --out or --list", file=sys.stderr)
        return 2

    try:
        if args.list:
            files = list_files(path)
            for entry in files:
                print(f"{entry.size:>10}  {entry.path}")
            print(f"{len(files)} files", file=sys.stderr)
            return 0

        def progress(done: int, total: int, rel: str) -> None:
            if done % 25 == 0 or done == total:
                print(f"  {done}/{total} files", flush=True)

        written = extract(
            path,
            args.out,
            force=args.force,
            progress=progress,
        )
        print(f"extracted {written} files to {args.out.expanduser().resolve()}")
    except (ExtractError, OSError) as exc:
        print(f"error: {exc}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
