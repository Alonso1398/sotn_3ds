# SOTN 3DS builder

A small, dependency-free Python staging/validation helper that validates a
**SOTN Ultimate v1.6** PS1 Track 1 `.bin` and stages the SD card layout for
the native 3DS port. It never uploads, patches or redistributes game data.

This is not the `.3dsx` compiler (that is the repository's `./build_3ds.sh`)
and it is not the SOTN Ultimate disc builder. Generate your v1.6 Track 1
`.bin` with the official **v1.6** HTML builder:

<https://github.com/renanbianchi/sotn-ultimate/releases/download/v1.6/builder.html>

Use v1.6 specifically: this branch targets the v1.6 LBA layout and does not
support older Ultimate v1.5/v1.4 images.

## Usage

```sh
# Validate only
python -m builder.sotn3ds_builder \
    --bin "output/SOTN Ultimate (PS1 Version) v1.6.bin" --verify

# Stage a mounted SD card
python -m builder.sotn3ds_builder \
    --bin "output/SOTN Ultimate (PS1 Version) v1.6.bin" \
    --sd /media/$USER/3DS

# Stage a directory instead of a card
python -m builder.sotn3ds_builder \
    --bin game.bin --out ./sd-staging

# Don't copy the 700 MB image again
python -m builder.sotn3ds_builder \
    --bin game.bin --sd /media/$USER/3DS --no-copy-bin
```

`--app` points at the directory containing `SOTN3DS.3dsx` / `.smdh` (default:
`<repo>/dist`). If it is empty, the builder still stages the game data and
tells you to add the app later.

The `.bin` is copied to `game.bin` by default. It is the only game-data copy:
the runtime reads ISO9660 files and CD/XA/FMV sectors directly from it; the
optional `game.cue` is just a track description (the game can read a raw
single-track `.bin` without it). `--extract` is a developer/debug option only.

## What it writes

```text
<sd>/3ds/SOTN3DS/
  SOTN3DS.3dsx      Homebrew Launcher application (same name as folder)
  SOTN3DS.smdh      optional external metadata copy
  game.bin          your Ultimate v1.6 Track 1 .bin
  game.cue          generated single-track cue (optional for the runtime)
  sotn3ds.cfg       JSON: version, MD5, size, feature flags
  bu00/ bu10/       existing PS1 memory-card saves are preserved
```

## Checks

- file exists, is a regular file, non-empty;
- size is a multiple of 2352 (raw MODE2/2352);
- an ISO9660 primary volume descriptor is present at sector 16;
- MD5 matches a known disc in `builder/sotn3ds_builder/known.py`;
- known images are rejected if their size does not match.

**SOTN Ultimate v1.6** (`bb540de60ee3b245ae793847ffef39ab`, 677,667,648
bytes) is the supported input on the v1.6 migration branch. Ultimate v1.5
(`bff57a70f92e84b0812b57a85450c35c`) and v1.4 (`901d74656aedbd8da3050d6a3716f32f`)
are recognised but rejected because v1.6 changed the disc's LBA layout.
Retail US Track 1 is recognised but not installable yet; Saturn and PSP discs
are only inputs to the official Ultimate builder.

## Tests

```sh
python -m unittest discover -s builder/tests -v
```

The tests build a tiny synthetic MODE2/2352 image with a valid PVD. They do
not need a real disc and do not include any game data.
