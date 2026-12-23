# Status and validation log


> **Current release status (2026-12-23):** see
> [`CURRENT_STATE.md`](CURRENT_STATE.md) and [`README.md`](../README.md).
> The project is preparing the **0.0.1 beta**: C3D GPU renderer default,
> Ultimate v1.5, `/3ds/SOTN3DS/SOTN3DS.3dsx` bundle layout, saves in
> `bu00`/`bu10`, no CIA yet. The sections below are historical bring-up notes.

> **C3D milestone 1 validated:** full dynamic PICA tiling (8x8 row-major
> blocks + forward Morton inside each tile), RGBA byte order, and the
> 240x400 portrait screen mapping now match `tex3ds`/C2D. See
> [`C3D_MILESTONE1.md`](C3D_MILESTONE1.md). Next: CLUT fragment shader.

> **3DS player data is single-copy:** the builder copies only `game.bin` +
> `game.cue`; the runtime reads ISO9660 files and CD/XA/FMV sectors from that
> image. The extraction sections below describe the **PC baseline/developer**
> workflow, not the player install. See [`HANDOFF.md`](HANDOFF.md) for the
> current session state.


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
      `<sd>/3ds/SOTN3DS/`.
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
- [x] File I/O shims and ISO9660 PVD check of `sdmc:/3ds/SOTN3DS/game.bin`.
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
- [x] Per-stage duplicate-symbol renaming (`port/3ds/stage_dup_syms.cmake`).
- [x] Single-copy ISO9660 reader (`port/3ds/source/iso_3ds.c`) wired into
      `src/pc/io.c`; the SD holds only `game.bin` + `game.cue`.
- [x] CD/XA/FMV path: `game_main` passes `sdmc:/3ds/SOTN3DS/game.cue`; the CD
      layer reads raw sectors from the same `game.bin`.
- [x] `build_3ds.sh` defaults to the game target; `--test` builds the harness.
- [x] `dist/SOTN3DS.3dsx` and `.cia` build.
- [x] Hardware progress: reaches the Konami logo and `entering title loop`.
- [x] Fixed native crashes found so far:
      `MOD_DUB_STATE` fixed PS1 address, `g_RelicDefs` rodata write,
      `MOD_MENU_STR` fixed PS1 address, `MOD_MEMCPY` PS1 BIOS pointer,
      SEL primitive-pool exhaustion, RIC2 fixed CD pointer,
      audio/CD recursive-lock deadlock.
- [ ] Verify the title screen/first stage after the single-bin + CD changes.
- [x] Title-screen path restored at boot (2026-12-17, `ad11f8625972`): obsolete `InitSel` direct-NZ0 hook removed; boot enters `Game_Title` and the title screen renders at 60 fps.
- [x] All 17 PC-supported weapon IDs linked for both hands (34 static
      modules); missing weapon overlays now fall back to the dummy instead
      of aborting.
- [x] Title screen renders (2026-12-17, `ad11f8625972`) and 8x8 + 12x16 text
      render correctly (`994fa3365455` / `d7071c8e79c1`); Konami FMV is still
      the `func_801B9C80` stub (documented no-op, no logo movie/sound).
- [ ] Sound: still silent in the reported run; check `dspfirm.cdc`, NDSP and
      the SPU/XA path.
- [ ] Add remaining overlays (weapons, servants, other stages, bosses).
- [ ] `.cia` boot issue (3DSX is the development path for now).
- [ ] Remove temporary `SoundInit`/`MainGame` trace prints once stable.

## Open issues

1. **Title screen verification.** After the single-bin ISO reader and CD path
   changes, the game still needs a hardware run to confirm the title screen and
   first stage.
2. **Performance.** The Konami logo/FMV is ~1 fps and garbled; title-screen
   performance has not been measured since the CD path was fixed. Speedup and
   log quieting are enabled. Next levers: frame skip, MDEC/rasterizer profiling,
   and eventually citro3d.
3. **Sound.** The reported run was silent. The CD/XA path is now wired; check
   `sdmc:/3ds/dspfirm.cdc`, the `dspfirm` warning, NDSP, and the SPU mixer.
4. **Native/PS1 mismatches.** Fixed so far: `MOD_DUB_STATE`, `g_RelicDefs`
   rodata write, RIC2 fixed CD pointer, audio/CD recursive-lock deadlock.
   Remaining fixed-address/`const` assumptions are audited as they are reached;
   see [`HANDOFF.md`](HANDOFF.md) for the list and method.
5. **Overlays.** Only SEL and NZ0 are linked. Weapons, servants, bosses and the
   other stages still need static modules.
6. **`.cia` boot issue.** The 3DSX is the development path for now.
7. **New stages in the PC target.** GDN/PRS/RGDN/RPRS need PC `add_overlay`
   entries and wrappers.
8. **`sotn-disk` bug.** Use `tools/extract_disc.py` for the Ultimate disc.
9. **Retail vs Ultimate.** Retail Track 1 is recognised but not installable;
   the first release is Ultimate-only.
