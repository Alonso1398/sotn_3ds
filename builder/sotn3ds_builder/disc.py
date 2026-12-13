# SPDX-License-Identifier: AGPL-3.0-or-later
"""Disc image validation.

The port reads the game's Track 1 image directly from the SD card. This module
checks that the file is a raw MODE2/2352 PS1 image with an ISO9660 volume
descriptor before the builder copies anything.
"""

from __future__ import annotations

import hashlib
from dataclasses import dataclass
from pathlib import Path

from .known import KNOWN_DISCS, DiscInfo, lookup

SECTOR_SIZE = 2352
USER_DATA_OFFSET = 24  # MODE2/2352: sync + header + subheader before user data
USER_DATA_SIZE = 2048
PVD_LBA = 16


class DiscError(Exception):
    """The file cannot be used as a Track 1 image."""


@dataclass(frozen=True)
class DiscImage:
    path: Path
    size: int
    md5: str
    info: DiscInfo | None
    iso9660: bool

    @property
    def display_name(self) -> str:
        if self.info:
            return self.info.name
        return f"unknown disc ({self.path.name})"

    @property
    def installable(self) -> bool:
        return bool(self.info and self.info.installable)


def hash_file(path: Path, chunk_size: int = 8 * 1024 * 1024) -> str:
    digest = hashlib.md5()
    with path.open("rb") as f:
        while True:
            block = f.read(chunk_size)
            if not block:
                break
            digest.update(block)
    return digest.hexdigest()


def read_pvd(path: Path) -> bytes | None:
    """Return the 2048-byte ISO9660 primary volume descriptor, if present."""
    offset = PVD_LBA * SECTOR_SIZE + USER_DATA_OFFSET
    try:
        with path.open("rb") as f:
            f.seek(offset)
            pvd = f.read(USER_DATA_SIZE)
    except OSError as exc:
        raise DiscError(f"cannot read {path}: {exc}") from exc
    if len(pvd) < 7:
        return None
    return pvd


def is_iso9660(path: Path) -> bool:
    pvd = read_pvd(path)
    return bool(pvd and pvd[0] == 1 and pvd[1:6] == b"CD001")


def validate(
    path: Path,
    known: dict[str, DiscInfo] | None = None,
    *,
    require_known: bool = True,
) -> DiscImage:
    """Validate a Track 1 image and return its metadata.

    Raises DiscError with a user-facing message on any problem.
    """
    path = path.expanduser().resolve()
    if not path.exists():
        raise DiscError(f"file not found: {path}")
    if not path.is_file():
        raise DiscError(f"not a regular file: {path}")

    size = path.stat().st_size
    if size == 0:
        raise DiscError(f"empty file: {path}")
    if size % SECTOR_SIZE != 0:
        raise DiscError(
            f"{path.name} is {size} bytes, which is not a raw MODE2/2352 image "
            f"(not a multiple of {SECTOR_SIZE}). Use the Track 1 .bin, not the "
            ".cue, .iso or .chd."
        )

    pvd = read_pvd(path)
    if not (pvd and pvd[0] == 1 and pvd[1:6] == b"CD001"):
        raise DiscError(
            f"{path.name} does not contain an ISO9660 volume descriptor at "
            f"sector {PVD_LBA}. It may be a different track or a damaged dump."
        )

    table = known if known is not None else KNOWN_DISCS
    md5 = hash_file(path)
    info = table.get(md5.lower()) or lookup(md5)
    if info is None and require_known:
        raise DiscError(
            f"unknown disc image (MD5 {md5}).\n"
            "Supported in this release: SOTN Ultimate v1.5 Track 1 "
            f"({KNOWN_DISCS['bff57a70f92e84b0812b57a85450c35c'].md5}).\n"
            "Retail US is recognised but not installable yet."
        )
    if info is not None and info.size is not None and info.size != size:
        raise DiscError(
            f"{path.name} has the MD5 of {info.name} but the wrong size "
            f"({size} bytes, expected {info.size}). The file may be truncated."
        )
    if info is not None and not info.installable:
        raise DiscError(f"{info.name} is not installable yet.\n{info.note}")

    return DiscImage(path=path, size=size, md5=md5, info=info, iso9660=True)
