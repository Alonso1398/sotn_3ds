#!/usr/bin/env python3
"""Build, package, tag, push and publish a SOTN 3DS release.

Usage:
    python3 tools/release.py 0.0.2-beta [--dry-run]

The release notes file is docs/RELEASE_NOTES_<version>.md (or
docs/RELEASE_NOTES_<base>.md for prereleases like 0.0.2-beta); pass --notes
to override. If it does not exist, a template is generated and the script
stops so you can edit it before re-running.
"""
import argparse
import hashlib
import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TEMPLATE = ROOT / "docs" / "RELEASE_NOTES_TEMPLATE.md"


def run(cmd, dry_run=False, check=True):
    print("+", " ".join(str(c) for c in cmd))
    if dry_run:
        print("  [dry-run] skipped")
        return subprocess.CompletedProcess(cmd, 0, "", "")
    return subprocess.run(cmd, cwd=ROOT, check=check, text=True)


def git_clean_tracked():
    r = subprocess.run(
        ["git", "status", "--porcelain", "--untracked-files=no"],
        cwd=ROOT, text=True, capture_output=True, check=True)
    return r.stdout.strip()


def tag_exists(tag):
    r = subprocess.run(
        ["git", "rev-parse", "-q", "--verify", f"refs/tags/{tag}"],
        cwd=ROOT, capture_output=True, text=True)
    return r.returncode == 0


def file_hashes(path):
    data = path.read_bytes()
    return len(data), hashlib.md5(data).hexdigest(), hashlib.sha256(data).hexdigest()


def find_notes(version, explicit):
    if explicit:
        p = Path(explicit)
        return p if p.is_absolute() else ROOT / p
    base = version.split("-", 1)[0]
    for name in (f"RELEASE_NOTES_{version}.md", f"RELEASE_NOTES_{base}.md"):
        p = ROOT / "docs" / name
        if p.is_file():
            return p
    return ROOT / "docs" / f"RELEASE_NOTES_{base}.md"


def init_notes(notes, version):
    text = TEMPLATE.read_text()
    text = text.replace("{{VERSION}}", version).replace(
        "{{ZIP_NAME}}", f"SOTN3DS-v{version}.zip")
    notes.write_text(text)


def update_notes_text(text, version, hashes):
    zip_name = f"SOTN3DS-v{version}.zip"
    vals = {
        "VERSION": version,
        "TAG": f"v{version}",
        "ZIP_NAME": zip_name,
    }
    for prefix, key in (("ZIP", zip_name), ("3DSX", "SOTN3DS.3dsx"),
                        ("SMDH", "SOTN3DS.smdh")):
        size, md5, sha = hashes[key]
        vals[f"{prefix}_SIZE"] = f"{size:,}"
        vals[f"{prefix}_MD5"] = md5
        vals[f"{prefix}_SHA256"] = sha
    for k, v in vals.items():
        text = text.replace("{{" + k + "}}", v)

    replaced = 0
    for key, name in (("ZIP", zip_name), ("3DSX", "SOTN3DS.3dsx"),
                      ("SMDH", "SOTN3DS.smdh")):
        size, md5, sha = hashes[name]
        row = f"| `{name}` | {size:,} | `{md5}` | `{sha}` |"
        pat = re.compile(r"(?m)^\| *`?" + re.escape(name) + r"`? *\|[^\n]*$")
        text, n = pat.subn(row, text)
        replaced += n
    if not replaced and "## Assets and checksums" not in text:
        rows = []
        for name in (zip_name, "SOTN3DS.3dsx", "SOTN3DS.smdh"):
            size, md5, sha = hashes[name]
            rows.append(f"| `{name}` | {size:,} | `{md5}` | `{sha}` |")
        text += ("\n## Assets and checksums\n\n"
                 "| File | Size | MD5 | SHA-256 |\n|---|---:|---|---|\n" +
                 "\n".join(rows) + "\n")
    return text, replaced


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("version", help="release version, e.g. 0.0.2-beta")
    ap.add_argument("--dry-run", action="store_true",
                    help="show the commands without changing files/git/GitHub")
    ap.add_argument("--notes", help="release notes path (default docs/RELEASE_NOTES_<version>.md)")
    ap.add_argument("--title", help="GitHub release title")
    ap.add_argument("--skip-build", action="store_true", help="use existing dist/ binaries")
    ap.add_argument("--skip-checks", action="store_true", help="skip parity and builder tests")
    ap.add_argument("--skip-push", action="store_true", help="stop after local commit/tag")
    ap.add_argument("--prerelease", action=argparse.BooleanOptionalAction,
                    default=False,
                    help="mark GitHub release as prerelease (hidden from the repo's Latest release; off by default)")
    args = ap.parse_args()

    version = args.version.lstrip("v")
    tag = f"v{version}"
    notes = find_notes(version, args.notes)
    title = args.title or f"Castlevania: SotN 3DS {version.replace('-', ' ')}"
    prerelease = bool(args.prerelease)

    dirty = git_clean_tracked()
    if dirty:
        print("error: tracked working-tree changes; commit or stash them first:\n" + dirty)
        return 1
    if tag_exists(tag):
        print(f"error: tag {tag} already exists")
        return 1

    if not notes.is_file():
        print(f"notes: {notes.relative_to(ROOT)} does not exist")
        if args.dry_run:
            print(f"[dry-run] would create template from {TEMPLATE.relative_to(ROOT)} and stop")
            return 0
        init_notes(notes, version)
        print(f"created {notes.relative_to(ROOT)}; edit it, then re-run this script")
        return 2
    if not args.notes and "{{" not in notes.read_text():
        # Allow current-version notes to be updated in place; new versions
        # should normally use a new file.
        pass

    if not args.skip_checks:
        run(["tools/verify_patches.sh"], args.dry_run)
        run([sys.executable, "-m", "unittest", "discover", "-s", "builder/tests"], args.dry_run)
    if not args.skip_build:
        run(["./build_3ds.sh"], args.dry_run)

    if not args.dry_run:
        for p in (ROOT / "dist" / "SOTN3DS.3dsx", ROOT / "dist" / "SOTN3DS.smdh"):
            if not p.is_file():
                print(f"error: missing build artifact {p.relative_to(ROOT)}")
                return 1

    run([sys.executable, "tools/make_release_zip.py", version], args.dry_run)

    zip_path = ROOT / "dist" / f"SOTN3DS-v{version}.zip"
    if args.dry_run:
        print("[dry-run] would compute checksums, update", notes.relative_to(ROOT),
              "and commit the checksum update if changed")
        print(f"[dry-run] would tag {tag} and push main + {tag} (unless --skip-push)")
        if not args.skip_push:
            print(f"[dry-run] would create GitHub release {tag}: {title!r} "
                  f"(prerelease={prerelease}) with {zip_path.name}, SOTN3DS.3dsx, SOTN3DS.smdh")
        return 0

    hashes = {
        zip_path.name: file_hashes(zip_path),
        "SOTN3DS.3dsx": file_hashes(ROOT / "dist" / "SOTN3DS.3dsx"),
        "SOTN3DS.smdh": file_hashes(ROOT / "dist" / "SOTN3DS.smdh"),
    }
    new_text, replaced = update_notes_text(notes.read_text(), version, hashes)
    if new_text != notes.read_text():
        notes.write_text(new_text)
        run(["git", "add", str(notes.relative_to(ROOT))])
        run(["git", "commit", "-m", f"Release {tag}"])
        print(f"updated checksums in {notes.relative_to(ROOT)} ({replaced} table row(s))")
    else:
        print(f"checksums already current in {notes.relative_to(ROOT)}")

    run(["git", "tag", "-a", tag, "-m", f"Castlevania: SotN 3DS {version}"])
    if not args.skip_push:
        run(["git", "push", "origin", "main"])
        run(["git", "push", "origin", tag])
        cmd = ["gh", "release", "create", tag,
               "dist/" + zip_path.name, "dist/SOTN3DS.3dsx", "dist/SOTN3DS.smdh",
               "--title", title,
               "--notes-file", str(notes.relative_to(ROOT))]
        if prerelease:
            cmd.append("--prerelease")
        run(cmd)
    print(f"done: {tag} ({notes.relative_to(ROOT)})")
    return 0


if __name__ == "__main__":
    sys.exit(main())
