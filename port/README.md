# Port code

This directory holds the 3DS-specific code that turns the pinned
`sotn-ultimate` tree into a native New 3DS application.

Nothing here is game data. The game source is recreated by
`tools/bootstrap.py` under `build/upstream`; this directory is copied into that
tree by the bootstrap script.

## Layout (planned)

```
port/
  3ds/
    CMakeLists.txt          libctru/citro2d/citro3d target
    devkitarm.cmake         CMake toolchain file
    source/
      main.c                libctru init, main loop, New 3DS clocks
      platform_3ds.c        PsyZ platform hooks (init, VSync, quit)
      video_3ds.c           present PS1 VRAM, scaling, stereo, bottom screen
      audio_3ds.c           NDSP linear PCM output
      input_3ds.c           hid keys + Circle Pad → PS1 pad
      disc_3ds.c            ISO9660 reader over sdmc:/3ds/sotn/game.bin
      save_3ds.c            PS1 memory-card files on SD
      module_3ds.c          static overlay registry (no dlopen)
      overlay_symbols.py    nm-based duplicate-symbol renamer
    assets/                 icon, banner
    cia/                    app.rsf for the 124 MB New 3DS memory mode
  psyz/
    README.md               what the PsyZ patches change, and why
```

## Rules

- **Clean-room for unlicensed prior art.** SymphonyRecomp-3DS and
  SymphonyRecomp declare no licence. Study them; do not copy their code.
- **No game data.** Do not commit disc images, extracted assets, generated
  `gen/` trees, saves or screenshots containing retail assets.
- **Keep the PC baseline working.** A backend change that breaks `make pc` is a
  regression unless it is guarded by `PLATFORM_3DS`.
- **Measure on hardware.** Azahar is convenient but not a performance oracle.
- **One concern per file.** The backend is deliberately split so that video,
  audio, input, disc and overlays can be tested independently.
