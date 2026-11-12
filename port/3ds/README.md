# 3DS backend

This directory will contain the libctru/citro2d/citro3d side of the port. It is
copied into `build/upstream/port/3ds` by `tools/bootstrap.py`.

## Build target

- **Primary:** New 3DS `.cia`, 124 MB application memory mode, 804 MHz
  (`osSetSpeedupEnable(true)`), L2 cache enabled.
- **Secondary:** `.3dsx` for iteration, launched from the Homebrew Launcher in
  title mode (hold R on a title in Luma3DS).

## Source modules

| File | Responsibility |
|---|---|
| `main.c` | `aptMainLoop`, libctru init, New 3DS clocks, frame loop |
| `platform_3ds.c` | PsyZ platform hooks: init, VSync, quit, timing |
| `video_3ds.c` | PS1 VRAM → top screen, scaling, 3D, bottom screen |
| `audio_3ds.c` | NDSP linear PCM, ring buffer, underrun recovery |
| `input_3ds.c` | `hidKeysDown/Held/Up`, Circle Pad dead zone, ZL/ZR |
| `disc_3ds.c` | ISO9660 over `sdmc:/3ds/sotn/game.bin`, sector cache |
| `save_3ds.c` | `bu00:`/`bu10:` → `sdmc:/3ds/sotn/saves/` |
| `module_3ds.c` | static overlay registry replacing `dlopen` |
| `overlay_symbols.py` | computes duplicate symbols and emits `--redefine-syms` |

## Notes

- The software rasterizer from PsyZ (`sdl3_software.c`, MIT) is the first
  rendering path. It writes into the 1024×512 PS1 VRAM; `video_3ds.c` presents
  the active display area. A citro3d hardware path is a later optimization.
- Static overlays require duplicate-symbol renaming. The ESP32 port documents
  the failure mode: without renaming, the linker silently keeps one definition.
- Save files and logs live under `sdmc:/3ds/sotn/`; do not assume the working
  directory is writable.
- Suspend/resume must stop and restart NDSP and flush save files.
