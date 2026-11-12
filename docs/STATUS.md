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

## Ultimate build and Ultimate PC target

- [x] Retail PS1, Saturn and PSP trees extracted (`disks/us`, `disks/saturn`,
      `disks/psp`).
- [x] Saturn asset extraction/build (`extract_assets VERSION=saturn`,
      `build_assets VERSION=saturn`) generates
      `src/saturn/zero/gen/stgspr*.h`.
- [x] Wasm audio core built with emsdk 4.0.10 + FFmpeg 7.1.1; native
      `bin/satxa` built.
- [x] The full `mods/sotn-ultimate/tools/build_disc.sh` pipeline succeeds
      under Docker.
- [x] The built disc is **bit-identical to the v1.4 release**:
  - MD5 `901d74656aedbd8da3050d6a3716f32f`
  - size 704,762,688 bytes
- [x] The modded PC target builds with all generated headers:
      `build/upstream/build/pc-ultimate/sotn`.
- [x] It boots into NZ0 with the **Ultimate disc extracted to `disks/us`**,
      loads the modded `nz0` overlay, Alucard sprites, stage VAB and weapon
      overlays, and runs until stopped.
- [x] The reproducible sequence is in `tools/ultimate_pipeline.sh` and
      `tools/ultimate_build_container.sh`.

PC-specific patches added on top of the mod (all in
`patches/sotn-ultimate/`):

| Patch | Why |
|---|---|
| `0001-assets-allow-modded-padding.patch` | The Ultimate disc rewrites item/accessory records; make the retail padding check advisory |
| `0002-build-no-mod-flag.patch` | `NO_MOD_ULTIMATE` env var for the retail-map baseline |
| `0003-assets-no-mod-stamp.patch` | Regenerate Ninja when switching `NO_MOD_ULTIMATE` |
| `0004-wrp-const-warp-coords.patch` | GCC 16 `-Werror=discarded-qualifiers` in warp rooms |
| `0005-dra-pc-use-disk-var.patch` | PC keeps the real `g_UseDisk` variable |
| `0006-pc-menu-sysopt-stubs.patch` | PC forwarding stubs for the three PS1 menu trampolines |
| `0007-pc-mod-symbols.patch` | PC-specific `g_ModDub` and debug/palette code |
| `0008-pc-lba-names.patch` | PC keeps the LBA overlay names (the mod zeroes them to save DRA space) |

## 3DS backend (M2 skeleton)

- [x] PsyZ `SOTN3DS` CMake/platform branch, patch
      `patches/psyz/0001-3ds-platform.patch`.
- [x] `3ds_compat.h`: handles devkitARM's `int32_t == long` vs PsyZ's `s32 ==
      int` without changing PSY-Q prototypes.
- [x] Software rasterizer vendored from PsyZ (MIT) and compiled for ARM11.
- [x] Top-screen presentation (PS1 VRAM → 320×240 centered on 400×240).
- [x] Bottom-screen console for logs.
- [x] D-Pad + Circle Pad + face buttons + L/R + ZL/ZR → L2/R2.
- [x] NDSP audio: 44.1 kHz stereo pulled from PsyZ's SPU mixer; it now
      checks `sdmc:/3ds/dspfirm.cdc` first and skips audio when missing
      (the first hardware test crashed inside libctru `ndspInit` because of
      this).
- [x] File I/O shims and ISO9660 PVD check of `sdmc:/3ds/sotn/game.bin`.
- [x] First `.3dsx` builds: `build/upstream/build/3ds-test/sotn3ds-test.3dsx`.
- [x] Reproducible one-command build: `./build_3ds.sh` → `dist/SOTN3DS.{3dsx,smdh,cia}`.
- [x] Home Menu icon, banner, banner sound, and makerom RSF.
- [ ] Boot the game title screen / NZ0 (needs static overlays and the game
      source lists in the 3DS target).
- [ ] ISO9660-on-SD reader wired into the game loader.
- [x] `.cia` packaging works for the bring-up target (64 MB RSF).
- [ ] Raise the RSF to New 3DS 124 MB / 804 MHz / core 2 for the game.
- [ ] Bottom-screen map and stereoscopic 3D.

## M3 game target

- [x] Generated `port/3ds/game_sources.cmake` from the pinned PC CMake lists.
- [x] Statically linked DRA + RIC + SEL + NZ0 into `sotn3ds-game`.
- [x] Static overlay registry (`3ds_module.c`) with SEL/NZ0 entry points.
- [x] Per-stage duplicate-symbol renaming (`port/3ds/stage_dup_syms.cmake`),
      including `g_Overlay`, `g_saveIconPal`, `g_ModJpSpill`, `g_ModPspSpill`.
- [x] Builder extracts the Ultimate `.bin` to `sdmc:/3ds/sotn/disks/us` and
      reuses the PC file loader.
- [x] `build_3ds.sh` defaults to the game target; `--test` builds the harness.
- [x] `dist/SOTN3DS.3dsx` (game) and `dist/SOTN3DS.cia` build; staged SD layout
      in `build/test-sd/3ds/sotn` for verification.
- [ ] Verify the title screen / first stage on hardware.
- [ ] Add the remaining overlays (other stages, weapons, servants, bosses).
- [ ] XA music from the extracted `XA_STR1`.
- [ ] Direct `.bin` mode (optional).
- [ ] `.cia` boot issue (the 3DSX is the development path for now).

## Open issues

1. **Game code on 3DS.** The backend skeleton builds, but DRA/SEL/NZ0 and the
   overlay modules are not linked into the 3DS target yet.
2. **Static overlays.** Need `nm`-based duplicate-symbol renaming and a
   registry replacement for `dlopen` before the game can load stages.
3. **Data layout for the game.** v1 will have the builder extract the `.bin`
   to `sdmc:/3ds/sotn/disks/us` and reuse the PC file loader. Direct `.bin`
   reading is an optional later mode.
4. **`.cia` packaging.** The `.3dsx` builds; makerom/bannertool and the New
   3DS 124 MB memory mode are still to wire up.
5. **New stages in the PC target.** The PC CMake overlay list still contains
   only the retail stages. GDN/PRS/RGDN/RPRS need `add_overlay` entries and
   their PC `stage_*.c` wrappers before entering the new rooms on PC.
6. **`sotn-disk` bug.** Reported here; upstream may want a fix. Until then,
   `tools/extract_disc.py` is the Ultimate extractor.
7. **Retail vs Ultimate.** The builder recognises retail Track 1 but refuses to
   install it. Vanilla/retail support is a later phase; the first release is
   Ultimate-only.
