# 3DS backend

This is the libctru/citro3d side of the port. `tools/bootstrap.py` copies it
into `build/upstream/port/3ds`; `./build_3ds.sh` builds the release GPU
3DSX/SMDH by default.

## Current status (0.0.1 beta prep)

- [x] PsyZ `SOTN3DS` platform branch (`patches/psyz/0001-3ds-platform.patch`).
- [x] C3D/citro3d GPU renderer as the default (`SOTN3DS_GPU=ON`).
- [x] Static stage/weapon/servant overlay registry; full game link.
- [x] Input: D-Pad + Circle Pad, face buttons, L/R, ZL/ZR → L2/R2.
- [x] Audio: NDSP 44.1 kHz stereo from PsyZ's SPU mixer + XA streaming;
      requires `/3ds/dspfirm.cdc` (runs silently if missing).
- [x] ISO9660 + raw CD/XA reader directly over
      `/3ds/SOTN3DS/game.bin`; optional `game.cue` fallback.
- [x] Saves via PsyZ libcard `/3ds/SOTN3DS/bu00/` + `bu10/`.
- [x] Bottom-screen map and stereoscopic 3D.
- [ ] `.cia` packaging (deferred for the first beta).
- [ ] Full retail US disc conversion, remaining unlinked stages/bosses.

## Build

```sh
export DEVKITPRO=/opt/devkitpro
./build_3ds.sh                 # GPU game 3DSX + SMDH in dist/, no CIA
./build_3ds.sh --cia           # optional CIA (needs makerom/bannertool)
```

Home Menu assets live in `port/3ds/assets/` (`icon.png`, `icon.svg`,
`banner.png`, `banner.wav`). `tools/build_3ds_test.sh` builds the lower-level
test harness target.

## Source modules

| File | Responsibility |
|---|---|
| `source/game_main.c` | game entry point, boot hook, ISO/CD setup |
| `source/c3d_rasterizer.c` | direct citro3d/PICA200 renderer, textures, map |
| `source/iso_3ds.c` | ISO9660 reader over `game.bin` |
| `source/cdtrace.c` | SD trace logging (`/3ds/SOTN3DS/trace.log`) |
| `source/maria_psp_glue.c` | PSP Maria glue/HUD/subweapon mapping |
| `source/weapons/` | statically linked weapon overlays and data |
| `3ds_compat.h` | libctru type/header compatibility for PsyZ code |
