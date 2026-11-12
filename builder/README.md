# SOTN 3DS builder

A small, dependency-free Python tool that validates a Track 1 `.bin` and
stages the SD card layout for the native 3DS port. It never uploads, patches
or redistributes game data.

## Usage

```sh
# Validate only
python -m builder.sotn3ds_builder \
    --bin "output/SOTN Ultimate (PS1 Version) v1.4.bin" --verify

# Stage a mounted SD card
python -m builder.sotn3ds_builder \
    --bin "output/SOTN Ultimate (PS1 Version) v1.4.bin" \
    --sd /media/$USER/3DS

# Stage a directory instead of a card
python -m builder.sotn3ds_builder \
    --bin game.bin --out ./sd-staging

# Don't copy the 700 MB image again
python -m builder.sotn3ds_builder \
    --bin game.bin --sd /media/$USER/3DS --no-copy-bin
```

`--app` points at the directory containing `SOTN3DS.cia` / `SOTN3DS.3dsx`
(default: `<repo>/dist`). If it is empty, the builder still stages the game
data and tells you to add the application later.

The `.bin` is copied to `game.bin` by default. It is the **only** game-data
copy: the runtime reads the ISO9660 files and the CD/XA/FMV sectors from it.
`--extract` is a developer/debug option that also writes a `disks/us` tree;
the current runtime does not use it.

## What it writes

```
<sd>/3ds/sotn/
  game.bin          the input .bin; the runtime reads files from it
  game.cue          generated single-track cue
  sotn3ds.cfg       JSON: version, MD5, size, feature flags
  saves/            PS1 memory-card files (created by the runtime)
  logs/             diagnostics
  SOTN3DS.cia       if present in --app
  SOTN3DS.3dsx      if present in --app
```

## Checks

- file exists, is a regular file, non-empty;
- size is a multiple of 2352 (raw MODE2/2352);
- an ISO9660 primary volume descriptor is present at sector 16;
- MD5 matches a known disc in `builder/sotn3ds_builder/known.py`;
- known images are rejected if their size does not match.

Retail US Track 1 is recognised but deliberately rejected until the retail
path lands. Saturn and PSP images are recognised and rejected with a message
that explains they are inputs to the Ultimate builder, not 3DS game images.

## Tests

```sh
python -m unittest discover -s builder/tests -v
```

The tests build a tiny synthetic MODE2/2352 image with a valid PVD. They do
not need a real disc and do not include any game data.
