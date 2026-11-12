# SPDX-License-Identifier: AGPL-3.0-or-later
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from builder.sotn3ds_builder import iso


def _record(lba: int, size: int, flags: int, name: bytes) -> bytes:
    length = 33 + len(name)
    length += length & 1
    rec = bytearray(length)
    rec[0] = length
    rec[2:6] = lba.to_bytes(4, "little")
    rec[6:10] = lba.to_bytes(4, "big")
    rec[10:14] = size.to_bytes(4, "little")
    rec[14:18] = size.to_bytes(4, "big")
    rec[25] = flags
    rec[32] = len(name)
    rec[33 : 33 + len(name)] = name
    return bytes(rec)


def make_iso(path: Path) -> Path:
    sector = 2048
    total = 20
    data = bytearray(sector * total)
    pvd = bytearray(sector)
    pvd[0] = 1
    pvd[1:6] = b"CD001"
    pvd[6] = 1
    root = _record(18, sector, 0x02, b"\x00")
    pvd[156 : 156 + len(root)] = root
    data[16 * sector : 17 * sector] = pvd
    root_data = bytearray(sector)
    off = 0
    for rec in (
        _record(18, sector, 0x02, b"\x00"),
        _record(18, sector, 0x02, b"\x01"),
        _record(19, 5, 0, b"HELLO.TXT;1"),
    ):
        root_data[off : off + len(rec)] = rec
        off += len(rec)
    data[18 * sector : 19 * sector] = root_data
    data[19 * sector : 19 * sector + 5] = b"hello"
    path.write_bytes(data)
    return path


class IsoTests(unittest.TestCase):
    def test_list_and_extract(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            image = make_iso(root / "test.iso")
            files = iso.list_files(image)
            self.assertEqual([f.path for f in files], ["HELLO.TXT"])
            self.assertEqual(files[0].size, 5)

            out = root / "out"
            written = iso.extract(image, out)
            self.assertEqual(written, 1)
            self.assertEqual((out / "HELLO.TXT").read_bytes(), b"hello")

    def test_extract_refuses_overwrite(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            image = make_iso(root / "test.iso")
            out = root / "out"
            iso.extract(image, out)
            with self.assertRaises(iso.ExtractError):
                iso.extract(image, out)


if __name__ == "__main__":
    unittest.main()
