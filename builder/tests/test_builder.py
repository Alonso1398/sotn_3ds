# SPDX-License-Identifier: AGPL-3.0-or-later
from __future__ import annotations

import tempfile
import unittest
from pathlib import Path

from builder.sotn3ds_builder.disc import DiscError, hash_file, validate
from builder.sotn3ds_builder.install import cue_text, stage
from builder.sotn3ds_builder.known import KNOWN_DISCS, DiscInfo, lookup


def make_image(path: Path, sectors: int = 17) -> Path:
    """Write a tiny raw MODE2/2352 image with a valid ISO9660 PVD."""
    sector = bytearray(2352)
    with path.open("wb") as f:
        for i in range(sectors):
            if i == 16:
                pvd = bytearray(2048)
                pvd[0] = 1
                pvd[1:6] = b"CD001"
                sector[24 : 24 + 2048] = pvd
            else:
                sector[24 : 24 + 2048] = bytes(2048)
            f.write(sector)
    return path


class DiscTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory()
        self.root = Path(self.tmp.name)

    def tearDown(self) -> None:
        self.tmp.cleanup()

    def test_valid_image(self) -> None:
        image = make_image(self.root / "track1.bin")
        md5 = hash_file(image)
        known = {
            md5: DiscInfo(
                key="synthetic",
                name="Synthetic test disc",
                md5=md5,
                size=image.stat().st_size,
                kind="ps1-track1",
                installable=True,
            )
        }
        disc = validate(image, known)
        self.assertTrue(disc.iso9660)
        self.assertEqual(disc.md5, md5)
        self.assertTrue(disc.installable)

    def test_unaligned_size_rejected(self) -> None:
        image = self.root / "bad.bin"
        image.write_bytes(b"not a disc")
        with self.assertRaises(DiscError):
            validate(image, {}, require_known=False)

    def test_missing_pvd_rejected(self) -> None:
        image = self.root / "no-pvd.bin"
        image.write_bytes(bytes(2352 * 17))
        with self.assertRaises(DiscError):
            validate(image, {}, require_known=False)

    def test_unknown_disc_rejected(self) -> None:
        image = make_image(self.root / "unknown.bin")
        with self.assertRaises(DiscError):
            validate(image, {}, require_known=True)

    def test_size_mismatch_rejected(self) -> None:
        image = make_image(self.root / "short.bin")
        md5 = hash_file(image)
        known = {
            md5: DiscInfo(
                key="short",
                name="Wrong size",
                md5=md5,
                size=image.stat().st_size + 2352,
                kind="ps1-track1",
                installable=True,
            )
        }
        with self.assertRaises(DiscError):
            validate(image, known)


class KnownDiscTests(unittest.TestCase):
    def test_v16_supported(self) -> None:
        info = lookup("bb540de60ee3b245ae793847ffef39ab")
        self.assertIsNotNone(info)
        assert info is not None
        self.assertEqual(info.key, "ultimate-v1.6")
        self.assertEqual(info.size, 677667648)
        self.assertTrue(info.installable)
        self.assertIn("v1.6", info.note)

    def test_v15_recognised_not_installable(self) -> None:
        info = lookup("bff57a70f92e84b0812b57a85450c35c")
        self.assertIsNotNone(info)
        assert info is not None
        self.assertEqual(info.key, "ultimate-v1.5")
        self.assertFalse(info.installable)
        self.assertIn("v1.6", info.note)
        self.assertIn("bff57a70f92e84b0812b57a85450c35c", KNOWN_DISCS)


class InstallTests(unittest.TestCase):
    def test_cue_text(self) -> None:
        self.assertIn('FILE "game.bin" BINARY', cue_text())
        self.assertIn("TRACK 01 MODE2/2352", cue_text())

    def test_stage_layout(self) -> None:
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            image = make_image(root / "track1.bin")
            md5 = hash_file(image)
            known = {
                md5: DiscInfo(
                    key="synthetic",
                    name="Synthetic test disc",
                    md5=md5,
                    size=image.stat().st_size,
                    kind="ps1-track1",
                    installable=True,
                )
            }
            disc = validate(image, known)
            app = root / "dist"
            app.mkdir()
            (app / "SOTN3DS.3dsx").write_bytes(b"3dsx")
            staged = stage(disc, root / "sd", app, extract_data=False, copy_bin=True)
            self.assertTrue(staged.game_bin.is_file())
            self.assertTrue(staged.game_cue.is_file())
            self.assertTrue(staged.config.is_file())
            self.assertTrue((staged.root / "SOTN3DS.3dsx").is_file())
            self.assertEqual(staged.root, root / "sd" / "3ds" / "SOTN3DS")
            self.assertIn("synthetic", staged.config.read_text())


if __name__ == "__main__":
    unittest.main()
