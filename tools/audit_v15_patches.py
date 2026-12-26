#!/usr/bin/env python3
"""Audit v1.5 port-only fixes that may have been lost in the v1.6 migration.

The v1.6 migration consolidated the 82 v1.5 SOTN patches into a handful of
larger patches.  Some v1.5 hunks were valid fixes whose upstream file moved or
was rewritten in v1.6 (for example the credits ASCII mapping used to live in
src/st/sel/cutscene.c and moved to src/st/sel/credits.c), so a clean textual
apply test cannot detect that the fix itself went missing.

This script extracts every patch from the selected v1.5 ref (default main),
takes its meaningful added lines, and looks for those lines in the current
v1.6 source tree plus the current port/patch files.  Patches with a low match
ratio are flagged for manual review.  It is a triage tool, not a proof of
equivalence: a hit can be a reimplementation elsewhere and a miss can be a
valid upstream rewrite.
"""
from __future__ import annotations

import argparse
import os
import re
import subprocess
import tarfile
import tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def load_patches(ref: str, out: Path) -> list[Path]:
    data = subprocess.check_output(
        ["git", "-C", str(ROOT), "archive", ref, "patches/sotn-ultimate"]
    )
    with tarfile.open(fileobj=__import__("io").BytesIO(data)) as tf:
        tf.extractall(out)
    return sorted((out / "patches" / "sotn-ultimate").glob("*.patch"))


def add_tree_lines(pool: set[str], root: Path) -> None:
    skip_dirs = {".git", "build", "assets", "disks", "bin", "gen", "__pycache__"}
    for dp, dirs, files in os.walk(root):
        dirs[:] = [d for d in dirs if d not in skip_dirs]
        for name in files:
            if not name.endswith((".c", ".h", ".cmake", ".patch", ".py", ".txt")):
                continue
            path = Path(dp) / name
            try:
                if path.stat().st_size > 250_000:
                    continue
                for line in path.read_text(errors="ignore").splitlines():
                    line = line.strip()
                    if line:
                        pool.add(line)
            except OSError:
                pass


def added_lines(patch: Path) -> list[tuple[str, list[str]]]:
    targets: list[tuple[str, list[str]]] = []
    target = "?"
    lines: list[str] = []
    for raw in patch.read_text(errors="ignore").splitlines():
        if raw.startswith("diff --git "):
            if target != "?" and lines:
                targets.append((target, lines))
            parts = raw.split()
            target = parts[3][2:] if len(parts) > 3 and parts[3].startswith("b/") else "?"
            lines = []
            continue
        if raw.startswith(("+++", "---")):
            continue
        if raw.startswith("+") and not raw.startswith("+++"):
            x = raw[1:].strip()
            if not x or x.startswith(("//", "/*", "*", "#", "}")):
                continue
            if x in ("{", "return;"):
                continue
            if len(x) < 8:
                continue
            # Drop trailing comments added by the old patch.
            x = x.split("//", 1)[0].strip()
            if len(x) >= 8:
                lines.append(x)
    if target != "?" and lines:
        targets.append((target, lines))
    return targets


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--base-ref", default="main", help="v1.5 git ref (default main)")
    ap.add_argument(
        "--upstream",
        type=Path,
        default=Path(os.environ.get("UPSTREAM_DIR", ROOT / "build" / "upstream")),
        help="current upstream tree to audit against",
    )
    ap.add_argument("--threshold", type=float, default=0.60,
                    help="flag patches below this added-line match ratio")
    ap.add_argument("--write", type=Path, help="write the report to this file")
    args = ap.parse_args()

    if not args.upstream.is_dir():
        ap.error(f"missing upstream tree: {args.upstream}")

    pool: set[str] = set()
    add_tree_lines(pool, args.upstream)
    add_tree_lines(pool, ROOT / "patches")
    add_tree_lines(pool, ROOT / "port" / "3ds")
    add_tree_lines(pool, ROOT / "builder")

    with tempfile.TemporaryDirectory() as td:
        patches = load_patches(args.base_ref, Path(td))
        rows = []
        for patch in patches:
            sections = added_lines(patch)
            total = matched = 0
            missing: list[str] = []
            missing_targets: list[str] = []
            for target, lines in sections:
                if not (args.upstream / target).exists():
                    missing_targets.append(target)
                for x in lines:
                    total += 1
                    if x in pool:
                        matched += 1
                    elif len(missing) < 3:
                        missing.append(x)
            if total == 0:
                continue
            ratio = matched / total
            rows.append((ratio, patch.name, total, matched, missing_targets, missing))

    flagged = [r for r in rows if r[0] < args.threshold or r[4]]
    out = [
        f"v1.5 -> v1.6 patch audit ({args.base_ref} against {args.upstream})",
        f"patches: {len(rows)}, flagged: {len(flagged)} (threshold {args.threshold:.0%} or moved file)",
        "",
    ]
    for ratio, name, total, matched, mt, missing in flagged:
        out.append(f"{name}")
        out.append(f"  added-lines match: {matched}/{total} ({ratio:.0%})")
        if mt:
            out.append(f"  target path not in v1.6 tree: {', '.join(mt)}")
        for x in missing:
            out.append(f"  missing example: {x}")
        out.append("")

    text = "\n".join(out)
    print(text)
    if args.write:
        args.write.write_text(text + "\n")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
