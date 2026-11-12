# Status and validation log

This page records what has actually been run, not what is planned. It exists so
the next session does not have to rediscover the same build issues.

## Scaffold

- [x] Git repository initialised.
- [x] `*.bin`, `*.cue`, `*.iso`, `output/`, `build/`, `*.cia`, `*.3dsx` and
      saves ignored. No game data tracked.
- [x] Upstreams pinned in `upstream.lock`:
  - sotn-ultimate `22a9c6d6…` (v1.4)
  - PsyZ `b52003e5…`
- [x] `tools/bootstrap.py` fetches the tree and PsyZ submodule into
      `build/upstream` (ignored).
- [x] Builder validates the user's Ultimate v1.4 image and stages
      `<sd>/3ds/sotn/`.
- [x] Builder unit tests pass (`python -m unittest discover -s builder/tests`).

## Disc extraction

- [x] `tools/extract_disc.py --list` lists 314 files on the Ultimate v1.4
      Track 1.
- [x] `tools/extract_disc.py --out` extracts all 314 files.
- [x] Its output is **byte-identical** to `7z` extraction from a plain ISO
      conversion of the same image (MD5 of every file compared).
- [x] The upstream `sotn-disk extract` **panics** on the Ultimate disc:
      `panic: open disks/us/BIN/…: invalid argument`. The ISO tree contains a
      directory record the tool mishandles. This is why
      `tools/extract_disc.py` exists.
- [x] `sotn-disk` extracts retail US Track 1 correctly (296 files; `SD/CD1.DA`
      points into Track 2 and is handled by the tool).
- [x] Our extractor warns and skips `SD/CD1.DA` on retail Track 1 instead of
      failing on the out-of-image extent.

## Asset extraction

- [x] `make extract_disk` + `make extract_assets` + `make build_assets`
      succeed with a **retail US** `disks/us`.
- [x] The same commands on the **Ultimate** `disks/us` fail the retail sanity
      checks:
  - `accessory 0x0 has non-zero compiler padding byte`
  - `enemy 0x0 name: pointer … precedes RAM base`
  These are expected: Ultimate rewrites the data. The build must start from
  retail assets and then run the mod generators.
- [x] `patches/sotn-ultimate/0001-assets-allow-modded-padding.patch` turns the
      accessory/equipment padding failure into a warning. It does **not** make
      the Ultimate `disks/us` usable for extraction (the enemy pointer check
      still fails); it only makes the diagnostic less brittle.

## PC PsyZ baseline

- [x] CMake configuration succeeds for the pinned tree (the `make pc` target
      does not exist at this commit; CMake was invoked directly).
- [x] Vanilla PC build (`-DNO_MOD_ULTIMATE`) links:
      `build/upstream/build/pc-vanilla/sotn`.
- [x] The binary boots `--stage nz0 --player alu` under
      `SDL_VIDEODRIVER=offscreen SDL_AUDIODRIVER=dummy`.
  - loads title files (`F_TITLE0/1.BIN`)
  - loads the `nz0` overlay
  - loads Alucard's sprites (`ARC_F.BIN`) and VAB (`SD_ALK`)
  - loads `F_GAME.BIN`, `F_NZ0.BIN`, `SD_ZKNZ0.VH/.VB`
  - loads weapon overlays `w0_037`, `w1_008`
  - runs until the 12-second timeout
- [x] `tools/pc_baseline.py` reproduces the vanilla build (PSP script off +
      missing-header stubs + CMake).
- [ ] Ultimate PC build: blocked on the mod generator pipeline (needs Saturn
      and PSP disc data, Python venv, Node). This is the next task.

## Open issues

1. **Ultimate asset pipeline.** Script the mod generators for the 3DS/PC build:
   `gen_saturn_music.py`, `gen_saturn_enemies.py`, `gen_mod_layouts.py`,
   `gen_mod_rooms.py`, `gen_no3_horse.py`, `gen_psp_sfx.py`, `psp_script.py`,
   and the rest of `build_disc.sh`. Prefer running the existing scripts rather
   than reimplementing them.
2. **PsyZ 3DS backend.** Not started. First patch: `PLATFORM_3DS` + the
   software rasterizer present path.
3. **Static overlays.** Not started. Need `nm`-based duplicate-symbol renaming
   and a registry replacement for `dlopen`.
4. **`sotn-disk` bug.** Reported here; upstream may want a fix. Until then,
   `tools/extract_disc.py` is the Ultimate extractor.
5. **Retail vs Ultimate.** The builder recognises retail Track 1 but refuses to
   install it. Vanilla/retail support is a later phase; the first release is
   Ultimate-only.
