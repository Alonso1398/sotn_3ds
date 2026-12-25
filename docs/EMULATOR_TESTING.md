# Testing with an emulator (Azahar)

Installed and working as of 2026-12:

```sh
flatpak install -y flathub org.azahar_emu.Azahar
```

## What it gives us

- **Runs this port.** Our own `trace.log` appears in the emulated SD, so the
  harness works end to end:
  `~/.var/app/org.azahar_emu.Azahar/data/azahar-emu/sdmc/3ds/SOTN3DS/trace.log`
  (boot -> `data sdmc:/3ds/SOTN3DS/game.bin` -> `MODULE open=sel`).
- **No SD copying and no phone photos** for logic/crash checks: boot a build,
  read the trace, see whether a stage module opened, whether a transition
  happened, whether it crashed.
- TAS movie record/playback (`-r` / `-p`) exists in the CLI, and
  `-d/--dump-video` is documented, though the flatpak build did not produce a
  file here (likely needs a graceful exit / a build with the dumper enabled).

## Setup (already done)

```
~/.var/app/org.azahar_emu.Azahar/data/azahar-emu/sdmc/
    3ds/SOTN3DS/game.bin      <- the user's US Track 1 image (514 MB)
    sotn.3dsx              <- the build under test
```

Run it with:

```sh
flatpak run org.azahar_emu.Azahar --windowed \
    ~/.var/app/org.azahar_emu.Azahar/data/azahar-emu/sdmc/sotn.3dsx
```

## What it is NOT for

**Performance.** The CPU runs through a JIT, the GPU through host shaders, and
`APT_SetAppCpuTimeLimit`, `osSetSpeedupEnable`, `gspWaitForVBlank` and
`C3D_FRAME_NONBLOCK` do not behave like the PICA200. The water room can read
200 fps there and 20 fps on hardware. Framerate and frame-time work stays on
hardware; the emulator is for *correctness*.

## Limitations found

- Without input we stop at the character select (`MODULE open=sel`). Reaching
  gameplay in the emulator needs either an autostart hook in the port (a file
  that makes it skip the menus) or TAS movie playback.
- No `xdotool`/`xte` on this machine, so synthetic key input is not available
  yet; the TAS movie format could be recorded once with a GUI session.

## Spawning directly in a stage/room (boot.txt `spawn=`)

`boot.txt` supports a spawn-point name in addition to `stage=` / `player=` /
`demo=`. `src/pc/spawn_point.c` (patch `0061`) has dev spawn points for the big
rooms used in performance investigations:

| name | stage | room |
|---|---|---|
| `top-big` / `rtop-big` | TOP / RTOP (Castle Keep, 0x0B / 0x2B) | room 2 (8x8 tiles) |
| `nz1-big` / `rnz1-big` | NZ1 / RNZ1 (Clock Tower, 0x0D / 0x2D) | room 10 (6x5 tiles) |

Example `sdmc:/3ds/SOTN3DS/boot.txt` for the inverted Clock Tower big room:

```
stage=0x2D
player=0
spawn=rnz1-big
```

With `sdmc:/3ds/SOTN3DS/perf.txt` present the game writes the `PERF*` lines to
`sdmc:/3ds/SOTN3DS/trace.log` (remove `perf.txt` to disable all tracing).

## RNO0 crash repro/verify (2026-12-18)

The Black Marble Gallery crash (`crash_dump_00000003.dmp`) is a CPU-side
null `TileDefinition->collision` in `ModCastleAccess`, so Azahar reproduces it.
Boot with:

```
stage=0x20
player=1
spawn=reverse-marble-soul
```

`dist/SOTN3DSGPU-v15-RNO0Fix.3dsx` (md5 `31325da5eb14`) ran 15 s in Azahar at
60 emulated fps with continuous `PERF*` lines and no crash; the old
`a6b355b38cf8`/`503a04c35d9e` builds hit the crash.


## Spawn hook caveat (fixed by patch 0087)

Boot spawn points set `D_8003C730` so `func_800F14CC` selects the requested
room. Before patch `0087`, that flag was never cleared after placing the
player, so later stage transitions stayed in the current stage and the player
was re-placed at the special spawn position. The hook now clears it after
placement.


## Bundle layout note (2026-12-23)

The 0.0.1 beta uses the name-matched Homebrew Launcher folder
`/3ds/SOTN3DS/` with `SOTN3DS.3dsx` inside; `game.bin` and saves
(`bu00`/`bu10`) live in the same folder. The runtime uses `game.bin` directly
as a single-track disc; `game.cue` is optional and only a fallback, so a stale
cue naming the original `.bin` no longer disables CD/XA audio.
