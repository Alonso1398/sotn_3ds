# SPDX-License-Identifier: AGPL-3.0-or-later
"""Stage an SD card for the SOTN 3DS port.

The layout is intentionally small and stable:

    <sd>/3ds/sotn/
        game.bin          the user's Track 1 image (the only data copy)
        game.cue          generated single-track cue
        sotn3ds.cfg       JSON metadata for the runtime
        saves/            PS1 memory-card images
        logs/             optional diagnostics
        SOTN3DS.cia       the application (if present in dist/)
        SOTN3DS.3dsx      development build (if present in dist/)
"""

from __future__ import annotations

import json
import shutil
from dataclasses import dataclass
from datetime import datetime, timezone
from pathlib import Path

from .disc import DiscImage
from . import iso

APP_FILES = ("SOTN3DS.cia", "SOTN3DS.3dsx", "SOTN3DS.smdh")
CONFIG_SCHEMA = 1


class InstallError(Exception):
    """The target cannot be staged safely."""


@dataclass(frozen=True)
class StagedPaths:
    root: Path
    data_dir: Path
    game_bin: Path
    game_cue: Path
    config: Path
    saves: Path
    logs: Path
    app_files: tuple[Path, ...]


def cue_text(bin_name: str = "game.bin") -> str:
    return (
        f'FILE "{bin_name}" BINARY\n'
        "  TRACK 01 MODE2/2352\n"
        "    INDEX 01 00:00:00\n"
    )


def config_text(disc: DiscImage, extract_data: bool) -> str:
    payload = {
        "schema": CONFIG_SCHEMA,
        "title": "Castlevania: Symphony of the Night",
        "port": "sotn3ds",
        "disc": {
            "name": disc.info.name if disc.info else disc.path.name,
            "version": disc.info.key if disc.info else "unknown",
            "md5": disc.md5,
            "size": disc.size,
            "file": "game.bin",
            "cue": "game.cue",
        },
        "data": (
            {"mode": "extracted", "path": "disks/us"}
            if extract_data
            else {"mode": "bin", "file": "game.bin"}
        ),
        "features": {
            "bottom_screen_map": True,
            "stereo_3d": True,
        },
        "installed_at": datetime.now(timezone.utc).isoformat(timespec="seconds"),
    }
    return json.dumps(payload, indent=2, sort_keys=True) + "\n"


def _copy_file(src: Path, dst: Path, *, dry_run: bool, force: bool) -> None:
    if src.resolve() == dst.resolve():
        return
    if dst.exists() and not force:
        if dst.stat().st_size == src.stat().st_size:
            print(f"  keep   {dst} (already present)")
            return
        raise InstallError(
            f"{dst} already exists with a different size. "
            "Re-run with --force to replace it."
        )
    print(f"  copy   {src} -> {dst}")
    if not dry_run:
        dst.parent.mkdir(parents=True, exist_ok=True)
        shutil.copy2(src, dst)


def _write_text(path: Path, text: str, *, dry_run: bool) -> None:
    print(f"  write  {path}")
    if not dry_run:
        path.parent.mkdir(parents=True, exist_ok=True)
        tmp = path.with_suffix(path.suffix + ".tmp")
        tmp.write_text(text, encoding="utf-8")
        tmp.replace(path)


def stage(
    disc: DiscImage,
    sd_root: Path,
    app_dir: Path | None,
    *,
    extract_data: bool = False,
    copy_bin: bool = True,
    dry_run: bool = False,
    force: bool = False,
) -> StagedPaths:
    sd_root = sd_root.expanduser().resolve()
    root = sd_root / "3ds" / "sotn"
    data_dir = root / "disks" / "us"
    game_bin = root / "game.bin"
    game_cue = root / "game.cue"
    config = root / "sotn3ds.cfg"
    saves = root / "saves"
    logs = root / "logs"

    print(f"target: {root}")
    if not dry_run:
        root.mkdir(parents=True, exist_ok=True)
        saves.mkdir(parents=True, exist_ok=True)
        logs.mkdir(parents=True, exist_ok=True)

    if extract_data:
        if dry_run:
            print(f"  extract {disc.path} -> {data_dir} (dry run)")
        elif (data_dir / "DRA.BIN").is_file() and not force:
            print(f"  keep   {data_dir} (already extracted)")
        else:
            print(f"  extract {disc.path} -> {data_dir}")

            def progress(done: int, total: int, rel: str) -> None:
                if done % 50 == 0 or done == total:
                    print(f"          {done}/{total} files", flush=True)

            iso.extract(
                disc.path,
                data_dir,
                force=force,
                progress=progress,
            )
    else:
        print("  data   game.bin is read directly by the ISO9660 loader")
        if (root / "disks" / "us").exists():
            print(f"  note   old extracted tree still at {root / 'disks' / 'us'}")
            print("         it is no longer used and can be deleted")

    if copy_bin:
        _copy_file(disc.path, game_bin, dry_run=dry_run, force=force)
    else:
        print("  skip   game.bin (--no-copy-bin)")

    if not copy_bin and not extract_data:
        raise InstallError("no game data selected: copy game.bin or use --extract")

    dspfirm = sd_root / "3ds" / "dspfirm.cdc"
    if not dspfirm.exists():
        print(
            f"  note   {dspfirm} is missing; the port will run without audio.\n"
            "         Copy your console's DSP firmware there to enable NDSP."
        )

    _write_text(game_cue, cue_text(), dry_run=dry_run)
    _write_text(config, config_text(disc, extract_data), dry_run=dry_run)

    copied_apps: list[Path] = []
    if app_dir is not None:
        app_dir = app_dir.expanduser().resolve()
        for name in APP_FILES:
            src = app_dir / name
            if src.is_file():
                dst = root / name
                _copy_file(src, dst, dry_run=dry_run, force=force)
                copied_apps.append(dst)
        if not copied_apps:
            print(
                f"  note   no application binaries in {app_dir}; "
                "stage them later or pass --app"
            )
    else:
        print("  note   no --app directory given; skipping application binaries")

    return StagedPaths(
        root=root,
        data_dir=data_dir,
        game_bin=game_bin,
        game_cue=game_cue,
        config=config,
        saves=saves,
        logs=logs,
        app_files=tuple(copied_apps),
    )
