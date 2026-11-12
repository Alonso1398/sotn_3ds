# 3DS backend

This is the libctru side of the port. `tools/bootstrap.py` copies it into
`build/upstream/port/3ds`; `tools/build_3ds_test.sh` builds the first target.

## Current status (M2)

- [x] PsyZ `SOTN3DS` platform branch (`patches/psyz/0001-3ds-platform.patch`).
- [x] libctru init, top-screen presentation, bottom-screen console.
- [x] PS1 software rasterizer vendored from PsyZ (MIT) and compiled for ARM11.
- [x] Input: D-Pad + Circle Pad, face buttons, L/R, **ZL/ZR → L2/R2**.
- [x] Audio: NDSP 44.1 kHz stereo pulled from PsyZ's SPU mixer. Requires
      `sdmc:/3ds/dspfirm.cdc`; audio is skipped (not crashed) when it is missing.
- [x] File I/O shims and an ISO9660 PVD sanity check of
      `sdmc:/3ds/sotn/game.bin`.
- [x] First `.3dsx` builds (`sotn3ds-test.3dsx`).
- [ ] Game code linked (static overlays, DRA/SEL/NZ0).
- [ ] ISO9660-on-SD reader hooked into the game loader.
- [ ] `.cia` packaging and New 3DS 124 MB memory mode.
- [ ] Bottom-screen map and stereoscopic 3D.

## Build

```sh
export DEVKITPRO=/opt/devkitpro
./build_3ds.sh                 # dist/SOTN3DS.3dsx, .smdh, .cia
```

`./build_3ds.sh --no-cia` skips the CIA and only produces the 3DSX + SMDH. The
Home Menu icon/banner and makerom RSF live in `assets/` and `cia/`.
`tools/build_3ds_test.sh` is the lower-level build-only script.

The test target initializes libctru, draws a moving band through PsyZ's GPU
commands, presents the PS1 VRAM on the top screen, plays the SPU mixer through
NDSP, maps input, and checks the ISO9660 PVD of
`sdmc:/3ds/sotn/game.bin`. START exits.

## Source modules

| File | Responsibility |
|---|---|
| `source/main.c` | test harness: libctru init, frame loop, disc check |
| `3ds_compat.h` | renames libctru's `s32`/`u32` while including `<3ds.h>` so PsyZ's PSY-Q types stay `int` |
| `3ds_gpu.c` | `Draw_*` wrappers, display state, VRAM → top screen present |
| `software_rasterizer.c` | vendored PsyZ software rasterizer (MIT) |
| `rasterizer.h` | `DrawBackend` interface for the software rasterizer |
| `3ds_input.c` | hid keys + Circle Pad → PS1 pad frame |
| `3ds_audio.c` | NDSP ring buffers, `Psyz_SpuPullSamples` consumer |
| `3ds_file.c` | `psyz_open/read/write/...`, directory enumeration |
| `3ds_misc.c` | title, debug server, quit flag |
| `3ds_module.c` | static overlay registry placeholder |
| `3ds_log.c` | PsyZ log to the bottom console |

## Notes

- The software rasterizer writes into the 1024×512 PS1 VRAM; `3ds_gpu.c`
  scales the active display area to 320×240 centered on the 400×240 top
  screen. A citro3d/PICA path is a later optimization.
- Static overlays require duplicate-symbol renaming. The ESP32 port documents
  the failure mode: without renaming, the linker silently keeps one definition.
- Save files and logs live under `sdmc:/3ds/sotn/`; do not assume the working
  directory is writable.
- Suspend/resume must stop and restart NDSP and flush save files.
