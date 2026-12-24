#!/usr/bin/env python3
"""Package the 0.0.1-style beta release ZIP for SD-root extraction (no game data)."""
import hashlib
import sys
import zipfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
DIST = ROOT / "dist"
README = ROOT / "docs" / "RELEASE_README.txt"
VERSION = sys.argv[1] if len(sys.argv) > 1 else "0.0.1-beta"
OUT = DIST / f"SOTN3DS-v{VERSION}.zip"

entries = [
    (DIST / "SOTN3DS.3dsx", "3ds/SOTN3DS/SOTN3DS.3dsx"),
    (DIST / "SOTN3DS.smdh", "3ds/SOTN3DS/SOTN3DS.smdh"),
    (README, "README.txt"),
    (ROOT / "LICENSE", "LICENSE"),
    (ROOT / "NOTICE.md", "NOTICE.md"),
]
for src, _ in entries:
    if not src.is_file():
        raise SystemExit(f"missing release input: {src}")

DIST.mkdir(parents=True, exist_ok=True)
with zipfile.ZipFile(OUT, "w", compression=zipfile.ZIP_DEFLATED) as zf:
    for src, arc in entries:
        zf.write(src, arc)

print(f"zip: {OUT} ({OUT.stat().st_size} bytes)")
for src, _ in entries:
    d = hashlib.md5(src.read_bytes()).hexdigest()
    print(f"  {d}  {src.relative_to(ROOT)}")
for alg in ("md5", "sha256"):
    h = hashlib.new(alg)
    h.update(OUT.read_bytes())
    print(f"{alg}(zip): {h.hexdigest()}")
with zipfile.ZipFile(OUT) as zf:
    print("contents:")
    for info in zf.infolist():
        print(f"  {info.filename} ({info.file_size} bytes)")
