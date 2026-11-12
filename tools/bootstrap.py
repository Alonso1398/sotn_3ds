#!/usr/bin/env python3
# SPDX-License-Identifier: AGPL-3.0-or-later
"""Recreate the pinned SOTN Ultimate source tree for the 3DS port.

    python tools/bootstrap.py
    python tools/bootstrap.py --clean
    python tools/bootstrap.py --with-sdl --make-pc

What it does:

1. Reads upstream.lock and fetches the pinned sotn-ultimate commit into
   build/upstream (ignored by git).
2. Checks out the pinned PsyZ submodule.
3. Applies patches/sotn-ultimate/*.patch and patches/psyz/*.patch in sorted
   order. The tree is reset to the pinned commit whenever the patch set or the
   pin changes.
4. Copies port/ and builder/ into the tree so relative build paths resolve as
   they do in this repository.

Nothing from the game is fetched or written by this script. Disc images and
generated assets stay where the user puts them.
"""

from __future__ import annotations

import argparse
import hashlib
import shutil
import subprocess
import sys
import tomllib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
OVERLAY = ["port", "builder"]


def run(cmd, cwd=None, check=True):
    print("+ " + " ".join(str(c) for c in cmd), flush=True)
    subprocess.run([str(c) for c in cmd], cwd=cwd, check=check)


def patch_digest(dirs: list[Path]) -> str:
    digest = hashlib.sha256()
    for directory in dirs:
        for patch in sorted(directory.glob("*.patch")):
            digest.update(patch.name.encode())
            digest.update(patch.read_bytes())
    return digest.hexdigest()


def fetch(tree: Path, repo: str, commit: str) -> None:
    tree.mkdir(parents=True, exist_ok=True)
    if not (tree / ".git").exists():
        run(["git", "init", "-q"], cwd=tree)
        run(["git", "remote", "add", "origin", repo], cwd=tree)
    run(["git", "fetch", "-q", "--depth", "1", "origin", commit], cwd=tree)
    run(["git", "checkout", "-q", "--force", "--detach", commit], cwd=tree)


def current_head(tree: Path) -> str:
    if not (tree / ".git").exists():
        return ""
    return subprocess.run(
        ["git", "rev-parse", "HEAD"],
        cwd=tree,
        capture_output=True,
        text=True,
    ).stdout.strip()


def remove_patch_created_files(tree: Path, patches: list[Path]) -> None:
    """Drop untracked files that a previous patch run created.

    A hard reset leaves files created by `git apply` behind, and the next
    apply then fails with "already exists". Remove only untracked paths, never
    tracked ones.
    """
    for patch in patches:
        for line in patch.read_text(encoding="utf-8", errors="replace").splitlines():
            if not line.startswith("+++ b/"):
                continue
            created = tree / line[6:]
            if not created.exists():
                continue
            tracked = subprocess.run(
                ["git", "ls-files", "--error-unmatch", line[6:]],
                cwd=tree,
                capture_output=True,
            )
            if tracked.returncode != 0 and created.is_file():
                created.unlink()


def apply_patches(
    tree: Path,
    patch_dir: Path,
    marker_name: str,
    *,
    force: bool,
) -> None:
    patches = sorted(patch_dir.glob("*.patch"))
    marker = tree / marker_name
    digest = patch_digest([patch_dir])
    if not force and marker.exists() and marker.read_text().strip() == digest:
        print(f"bootstrap: {tree.name}: {len(patches)} patches already applied")
        return

    run(["git", "reset", "-q", "--hard", "HEAD"], cwd=tree, check=False)
    if force:
        run(["git", "clean", "-q", "-fdx"], cwd=tree, check=False)
    remove_patch_created_files(tree, patches)
    for patch in patches:
        print(f"bootstrap: applying {patch.relative_to(ROOT)}")
        run(["git", "apply", "--whitespace=nowarn", patch], cwd=tree)
    marker.write_text(digest + "\n")


def init_psyz(tree: Path, with_sdl: bool) -> Path:
    psyz = tree / "tools" / "psyz"
    # The superproject pins the exact PsyZ commit. --force also resets a
    # submodule that a previous run left on a patched/dirty state.
    run(
        ["git", "submodule", "update", "--init", "--depth", "1", "--force", "tools/psyz"],
        cwd=tree,
    )
    if with_sdl:
        run(
            [
                "git",
                "submodule",
                "update",
                "--init",
                "--depth",
                "1",
                "--force",
                "external/SDL",
            ],
            cwd=psyz,
        )
    return psyz


def main() -> int:
    ap = argparse.ArgumentParser(
        description=__doc__,
        formatter_class=argparse.RawDescriptionHelpFormatter,
    )
    ap.add_argument(
        "--dir",
        type=Path,
        default=ROOT / "build" / "upstream",
        help="destination (default: build/upstream)",
    )
    ap.add_argument(
        "--clean",
        action="store_true",
        help="reset the tree and the PsyZ submodule before applying patches",
    )
    ap.add_argument(
        "--with-sdl",
        action="store_true",
        help="initialise PsyZ's external/SDL submodule (needed for the PC build)",
    )
    ap.add_argument(
        "--make-pc",
        action="store_true",
        help="run `make pc` after bootstrapping (implies --with-sdl; assets must already be extracted)",
    )
    ap.add_argument(
        "--jobs", "-j", type=int, default=4, help="parallel jobs for --make-pc"
    )
    args = ap.parse_args()

    lock = tomllib.loads((ROOT / "upstream.lock").read_text(encoding="utf-8"))
    ultimate = lock["sotn_ultimate"]
    repo, commit = ultimate["repository"], ultimate["commit"]
    tree = args.dir.resolve()
    with_sdl = args.with_sdl or args.make_pc

    head = current_head(tree)
    if args.clean or head != commit:
        if head != commit:
            print(f"bootstrap: fetching {repo} @ {commit[:12]}")
            fetch(tree, repo, commit)
        else:
            run(["git", "reset", "-q", "--hard", commit], cwd=tree)
        if args.clean:
            run(["git", "clean", "-q", "-fdx"], cwd=tree)
    else:
        print(f"bootstrap: {tree} is already at {commit[:12]}")

    psyz = init_psyz(tree, with_sdl)

    apply_patches(
        tree,
        ROOT / "patches" / "sotn-ultimate",
        ".sotn3ds-patches",
        force=args.clean,
    )
    apply_patches(
        psyz,
        ROOT / "patches" / "psyz",
        ".sotn3ds-patches",
        force=args.clean,
    )

    for name in OVERLAY:
        src = ROOT / name
        if src.exists():
            shutil.copytree(
                src,
                tree / name,
                dirs_exist_ok=True,
                ignore=shutil.ignore_patterns(
                    "__pycache__", "*.pyc", "build", "dist", ".git"
                ),
            )
    shutil.copy2(ROOT / "upstream.lock", tree / "upstream.lock")

    print(f"bootstrap: tree ready at {tree}")
    if args.make_pc:
        run(["make", "pc", f"-j{args.jobs}"], cwd=tree)
    else:
        print("bootstrap: next: see docs/BUILDING.md (extract assets, then make pc)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
