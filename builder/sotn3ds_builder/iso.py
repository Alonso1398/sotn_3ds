# SPDX-License-Identifier: AGPL-3.0-or-later
"""ISO9660 extraction for PlayStation Track 1 images.

Shared by the builder (install-time extraction to the SD card) and the
standalone `tools/extract_disc.py` command. No game data is stored here; the
user's own image is read and written to the user's own output directory.
"""

from __future__ import annotations

import sys
from dataclasses import dataclass
from pathlib import Path

RAW_SECTOR = 2352
RAW_USER_OFFSET = 24
ISO_SECTOR = 2048
PVD_LBA = 16


class ExtractError(Exception):
    pass


@dataclass(frozen=True)
class Layout:
    sector_size: int
    user_offset: int

    @property
    def user_size(self) -> int:
        return ISO_SECTOR


@dataclass(frozen=True)
class Record:
    lba: int
    size: int
    flags: int
    name: str


@dataclass(frozen=True)
class IsoFile:
    path: str
    lba: int
    size: int


def detect_layout(path: Path) -> Layout:
    size = path.stat().st_size
    if size % RAW_SECTOR == 0:
        # PlayStation images are usually MODE2/2352 (user data at +24), while
        # Saturn images are usually MODE1/2352 (user data at +16). Find the
        # ISO9660 PVD instead of guessing.
        with path.open("rb") as f:
            for offset in (RAW_USER_OFFSET, 16, 0):
                f.seek(PVD_LBA * RAW_SECTOR + offset)
                probe = f.read(8)
                if len(probe) >= 6 and probe[1:6] == b"CD001":
                    return Layout(RAW_SECTOR, offset)
        return Layout(RAW_SECTOR, RAW_USER_OFFSET)
    if size % ISO_SECTOR == 0:
        return Layout(ISO_SECTOR, 0)
    raise ExtractError(
        f"{path.name} is {size} bytes: not a raw MODE1/MODE2 2352 image and "
        "not a 2048-byte ISO"
    )


def read_user_sector(f, lba: int, layout: Layout) -> bytes:
    f.seek(lba * layout.sector_size + layout.user_offset)
    data = f.read(layout.user_size)
    if len(data) != layout.user_size:
        raise ExtractError(f"short read at sector {lba}")
    return data


def parse_record(data: bytes, offset: int) -> Record | None:
    length = data[offset]
    if length == 0:
        return None
    if offset + length > len(data) or length < 34:
        raise ExtractError(f"invalid directory record at offset {offset}")
    rec = data[offset : offset + length]
    lba = int.from_bytes(rec[2:6], "little")
    size = int.from_bytes(rec[10:14], "little")
    flags = rec[25]
    name_len = rec[32]
    name = rec[33 : 33 + name_len].decode("ascii", errors="replace")
    return Record(lba=lba, size=size, flags=flags, name=name)


def walk(f, layout: Layout, root: Record, prefix: str = ""):
    """Yield (relative_path, Record) for every file, depth-first."""
    directory = bytearray()
    sectors = (root.size + ISO_SECTOR - 1) // ISO_SECTOR
    for i in range(sectors):
        directory += read_user_sector(f, root.lba + i, layout)
    offset = 0
    while offset < len(directory):
        rec = parse_record(directory, offset)
        if rec is None:
            # Records never cross a sector boundary; move to the next one.
            offset = ((offset // ISO_SECTOR) + 1) * ISO_SECTOR
            continue
        offset += directory[offset]
        if rec.name in ("\x00", "\x01"):
            continue
        name = rec.name.split(";", 1)[0].rstrip(".")
        if name in (".", "..") or not name:
            continue
        rel = f"{prefix}/{name}" if prefix else name
        if rec.flags & 0x02:
            yield from walk(f, layout, rec, rel)
        else:
            yield rel, rec


def extract_file(f, layout: Layout, rec: Record, out: Path) -> None:
    out.parent.mkdir(parents=True, exist_ok=True)
    remaining = rec.size
    sector = rec.lba
    with out.open("wb") as o:
        while remaining:
            data = read_user_sector(f, sector, layout)
            take = min(remaining, len(data))
            o.write(data[:take])
            remaining -= take
            sector += 1


def safe_relpath(rel: str) -> Path:
    parts = []
    for part in rel.split("/"):
        if part in ("", ".", ".."):
            raise ExtractError(f"unsafe path in image: {rel!r}")
        parts.append(part)
    return Path(*parts)


def _root(f, layout: Layout) -> Record:
    pvd = read_user_sector(f, PVD_LBA, layout)
    if pvd[0] != 1 or pvd[1:6] != b"CD001":
        raise ExtractError("no ISO9660 primary volume descriptor at sector 16")
    root = parse_record(pvd, 156)
    if root is None or not (root.flags & 0x02):
        raise ExtractError("invalid root directory record")
    return root


def list_files(bin_path: Path | str) -> list[IsoFile]:
    path = Path(bin_path).expanduser().resolve()
    if not path.is_file():
        raise ExtractError(f"not a file: {path}")
    files: list[IsoFile] = []
    layout = detect_layout(path)
    with path.open("rb") as f:
        root = _root(f, layout)
        total_sectors = path.stat().st_size // layout.sector_size
        for rel, rec in walk(f, layout, root):
            end = rec.lba + (rec.size + ISO_SECTOR - 1) // ISO_SECTOR
            if end > total_sectors:
                continue
            files.append(IsoFile(rel, rec.lba, rec.size))
    return files


def extract(
    bin_path: Path | str,
    out_dir: Path | str,
    *,
    force: bool = False,
    skip_out_of_range: bool = True,
    progress=None,
) -> int:
    """Extract the ISO9660 tree. Returns the number of files written."""
    path = Path(bin_path).expanduser().resolve()
    out_root = Path(out_dir).expanduser().resolve()
    if not path.is_file():
        raise ExtractError(f"not a file: {path}")

    layout = detect_layout(path)
    with path.open("rb") as f:
        root = _root(f, layout)
        entries = list(walk(f, layout, root))
        total_sectors = path.stat().st_size // layout.sector_size
        usable = []
        for rel, rec in entries:
            end = rec.lba + (rec.size + ISO_SECTOR - 1) // ISO_SECTOR
            if end > total_sectors:
                if skip_out_of_range:
                    print(
                        f"warning: skipping {rel} (extent {rec.lba}..{end} is "
                        "outside this Track 1 image; it belongs to another track)",
                        file=sys.stderr,
                    )
                    continue
                raise ExtractError(f"{rel} extends past the end of the image")
            usable.append((rel, rec))

        out_root.mkdir(parents=True, exist_ok=True)
        written = 0
        for index, (rel, rec) in enumerate(usable, 1):
            dest = out_root / safe_relpath(rel)
            if dest.exists() and not force:
                raise ExtractError(
                    f"{dest} already exists; pass force=True to overwrite"
                )
            extract_file(f, layout, rec, dest)
            written += 1
            if progress is not None:
                progress(index, len(usable), rel)
        return written
