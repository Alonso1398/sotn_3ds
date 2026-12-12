# Testing with an emulator (Azahar)

Installed and working as of 2026-12:

```sh
flatpak install -y flathub org.azahar_emu.Azahar
```

## What it gives us

- **Runs this port.** Our own `trace.log` appears in the emulated SD, so the
  harness works end to end:
  `~/.var/app/org.azahar_emu.Azahar/data/azahar-emu/sdmc/3ds/sotn/trace.log`
  (boot -> `data sdmc:/3ds/sotn/game.bin` -> `MODULE open=sel`).
- **No SD copying and no phone photos** for logic/crash checks: boot a build,
  read the trace, see whether a stage module opened, whether a transition
  happened, whether it crashed.
- TAS movie record/playback (`-r` / `-p`) exists in the CLI, and
  `-d/--dump-video` is documented, though the flatpak build did not produce a
  file here (likely needs a graceful exit / a build with the dumper enabled).

## Setup (already done)

```
~/.var/app/org.azahar_emu.Azahar/data/azahar-emu/sdmc/
    3ds/sotn/game.bin      <- the user's US Track 1 image (514 MB)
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
