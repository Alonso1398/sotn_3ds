#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Build the vanilla PC PsyZ baseline for quick correctness checks.

The Ultimate source tree includes mod-generated headers unconditionally, even
when `NO_MOD_ULTIMATE` is defined. A real Ultimate build generates them from
the Saturn/PSP discs. For a fast PC sanity check we only need *some* headers,
because the code that uses them is compiled out.

This helper:

1. runs the mod's `psp_script.py --off` (retail scripts only),
2. creates empty stubs for any remaining missing `mod_*.h`,
3. configures and builds a `NO_MOD_ULTIMATE` PC target.

Run it from the repository root after `tools/bootstrap.py`, `make
extract_assets`, and `make build_assets`:

    python tools/pc_baseline.py
    ./build/upstream/build/pc-baseline/sotn --stage nz0 --player alu

The generated stubs live in the ignored `build/upstream` tree. They are not
part of the port and are not committed.
"""

from __future__ import annotations

import argparse
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def run(cmd, cwd: Path, *, check: bool = True) -> int:
    print("+ " + " ".join(str(c) for c in cmd), flush=True)
    return subprocess.run([str(c) for c in cmd], cwd=cwd, check=check).returncode


def psp_off(upstream: Path) -> None:
    script = upstream / "mods/sotn-ultimate/tools/psp_script.py"
    if not script.exists():
        print("warning: psp_script.py not found; skipping")
        return
    (upstream / "build/us/psp_script").mkdir(parents=True, exist_ok=True)
    # It may fail after writing the headers (for example when the PSP disc is
    # absent); the generated headers are what matters here.
    run([sys.executable, script, "--off"], upstream, check=False)


def create_stubs(upstream: Path) -> list[Path]:
    """Create empty headers for includes the mod generators would normally make."""
    sources = (
        list((upstream / "src").rglob("*.c"))
        + list((upstream / "src").rglob("*.h"))
        + list((upstream / "include").rglob("*.h"))
    )
    created: list[Path] = []
    for source in sources:
        text = source.read_text(encoding="utf-8", errors="ignore")
        for match in re.finditer(r'#\s*include\s*"([^"]*mod_[^"]*\.h)"', text):
            include = match.group(1)
            candidates = [
                source.parent / include,
                upstream / "include" / include,
                upstream / "src" / include,
            ]
            if any(c.exists() for c in candidates):
                continue
            target = candidates[0]
            target.parent.mkdir(parents=True, exist_ok=True)
            target.write_text(
                "/* Stub for the NO_MOD_ULTIMATE PC baseline. A real Ultimate\n"
                " * build generates this file from the mod tooling. */\n",
                encoding="utf-8",
            )
            created.append(target)
    return created


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument("--upstream", type=Path, default=ROOT / "build/upstream")
    ap.add_argument("--build-dir", default="build/pc-baseline")
    ap.add_argument("--jobs", "-j", type=int, default=8)
    ap.add_argument("--skip-build", action="store_true")
    args = ap.parse_args(argv)

    upstream = args.upstream.expanduser().resolve()
    if not (upstream / "CMakeLists.txt").exists():
        print(f"error: {upstream} is not the bootstrapped tree", file=sys.stderr)
        return 2

    psp_off(upstream)
    created = create_stubs(upstream)
    if created:
        print(f"created {len(created)} baseline stub headers")
        for path in created:
            print(f"  {path.relative_to(upstream)}")

    if args.skip_build:
        return 0

    run(
        [
            "cmake",
            "-B",
            args.build_dir,
            "-GNinja",
            "-DCMAKE_BUILD_TYPE=RelWithDebInfo",
            "-DENABLE_ASAN=OFF",
            "-DCMAKE_C_FLAGS=-DNO_MOD_ULTIMATE",
        ],
        upstream,
    )
    run(
        ["cmake", "--build", args.build_dir, "--parallel", str(args.jobs)],
        upstream,
    )
    print(f"done: {upstream / args.build_dir / 'sotn'}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
