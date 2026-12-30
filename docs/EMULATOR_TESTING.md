# Testing with an emulator (Azahar)

Azahar is used for **functional and correctness checks only**. It is never
representative for framerate or frame-time work: the CPU runs through a JIT,
the GPU through host shaders, and `APT_SetAppCpuTimeLimit`,
`osSetSpeedupEnable`, `gspWaitForVBlank` and `C3D_FRAME_NONBLOCK` behave
differently from hardware. Performance and hardware-only faults must be tested
on a New 3DS / New 2DS XL.

## Current setup

Azahar (Flatpak) uses the emulated SD card at:

```text
$HOME/.var/app/org.azahar_emu.Azahar/data/azahar-emu/sdmc/
  3ds/SOTN3DS/
    SOTN3DS.3dsx        <- current develop build (copy from dist/SOTN3DS.3dsx)
    game.bin            <- the user's v1.6 Track 1 image
    game.cue            <- optional fallback only
    bu00/ bu10/         <- saves (do not use real saves unless backed up)
    trace.log           <- Sotn3dsTrace output
    boot.txt            <- optional dev boot hook (see below)
  3ds/dspfirm.cdc       <- required for NDSP audio
```

Keep the emulated SD separate from the hardware SD. The current develop build
is `dist/SOTN3DS.3dsx` (with `dist/SOTN3DS.elf` and `dist/SOTN3DS.smdh`; SD
staging copy in `dist/sd/3ds/SOTN3DS/`). Temporary diagnostic/trace builds, if
needed, go in `dist/diag/` and are removed after the test; do not mix them with
hardware saves.

## Launching and stopping

```sh
SM="$HOME/.var/app/org.azahar_emu.Azahar/data/azahar-emu/sdmc/3ds/SOTN3DS"

flatpak run --socket=x11 --env=DISPLAY=:0 --env=QT_QPA_PLATFORM=xcb \
    org.azahar_emu.Azahar --windowed "$SM/SOTN3DS.3dsx" \
    >/tmp/azahar.log 2>&1 &
```

Stop it cleanly with:

```sh
pkill -9 -x azahar
```

Avoid broad `pkill -f azahar` patterns (they can match/abort the invoking
shell). After the test, remove `boot.txt`, `perf.txt`, `primskip.txt`,
`noaudio`, `autopad.txt` and any temporary files from the emulated SD, and
restore it to the normal state.

## Boot hooks (`boot.txt`)

Normal boot goes through SEL/title. `boot.txt` in the emulated
`/3ds/SOTN3DS/` skips the menus and starts directly in a stage. It is read by
`port/3ds/source/game_main.c`; absent or empty = normal boot. Supported keys:

| Key | Meaning |
|---|---|
| `stage=0xNN` | Direct stage boot (e.g. `0x16` BO7/Cerberus, `0x1A` BO4/Doppelganger, `0x1C` BO2/Minotaur & Werewolf, `0x1E` BO0/Olrox, `0x28` RCEN, `0x41` NO3, `0x38` RBO6) |
| `player=0\|1\|2` | Alucard, Richter, Maria |
| `demo=0xNN` | Demo/attract boot |
| `spawn=<name>` | Dev spawn point from `src/pc/spawn_point.c` (e.g. `top-big`, `rtop-big`, `nz1-big`, `rnz1-big`) |

Example (inverted Castle Keep big room):

```text
stage=0x2B
player=0
spawn=rtop-big
```

`spawn=` points are only for diagnostic/perf work; `D_8003C730` is cleared
after placement (patch `0087`) so later transitions work normally. Temporary
spawn entries added for a specific test (for example an RCEN Shaft-arena spawn)
must be removed before committing. Remove `boot.txt` after use.

## No synthetic keyboard/button input

**Do not drive Azahar gameplay with Python/Xlib, `xdotool`, `xte` or other
synthetic keyboard/button injection.** Use one of:

- `boot.txt` hooks to reach a stage/room directly,
- a temporary injected pad hook / test file in a local test build (removed
  before committing or releasing), or
- let the user play the Azahar or hardware session.

Python Xlib is acceptable only for **window discovery for screenshots**, not
for sending input. Example (screenshot only):

```python
from Xlib import display
import subprocess

d = display.Display(':0')
for w in d.screen().root.query_tree().children:
    try:
        name = w.get_wm_name()
    except Exception:
        continue
    if name and 'Castlevania' in str(name):
        subprocess.run(['import', '-display', ':0',
                        '-window', hex(w.id), '/tmp/azahar_shot.png'])
```

## Trace and diagnostic files

- `trace.log`: written by `Sotn3dsTrace` (boot messages, module opens, stage
  state, etc.). It is truncated once per boot.
- `perf.txt`: enables extra `PERF*` timing output (the bottom-screen FPS
  counter is separate: Settings -> FPS COUNTER / `settings.show_fps`). Normal builds must not run
  per-present/per-push timing or calibration loops without this file.
- `primskip.txt`: primitive-skip diagnostics controlled by the renderer.
- `noaudio`: disables audio for isolating audio-thread effects.

All of these are test aids, not release files. Remove them from the SD after
testing; never leave `autopad`/injected-pad code in a committed build.

## Save-testing safety

Saves live in `bu00/` and `bu10/` (PS1 memory-card files, 8 KB each). Back them
up before running destructive tests; prefer dummy files or a backed-up copy in
the emulated SD. The one-off hardware report of empty save directories after
booting a build was not reproduced: no save/file-backend code changed, Azahar
dummy-file boots preserved files, and a fresh save persisted across boot.
Treat such a report as a possible SD/transfer issue until reproducible with a
trace build.

## Hardware crash dumps

`dumps/crash_dump_*.dmp` files come from hardware (Luma3DS). Decode them with
the exact matching ELF for the build that produced them:

```sh
tools/parse_crash_dump.sh dumps/crash_dump_00000004.dmp
```

The parser prints PC/LR/FAR/registers/code/stack; use
`arm-none-eabi-addr2line -e <matching ELF> -f -C <pc>` and disassembly to map
it to source. Never diagnose a hardware fault only from Azahar.

## Historical notes

- The RNO0/RCEN freeze fix and the old zero-copy direct Azure tests are
  documented in `docs/RNO0_RCEN_FREEZE_RESEARCH.md` and the old sections of
  `docs/CURRENT_STATE.md`.
- Boot spawn points remain useful for bringing up large rooms (`top-big`,
  `rtop-big`, `nz1-big`, `rnz1-big`).
