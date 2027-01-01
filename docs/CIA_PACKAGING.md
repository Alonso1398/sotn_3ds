# CIA packaging

Status: **working**, hardware-confirmed by the user (2026-12-26) after Azahar
validation; the packaging was promoted with wide/HUD to `develop` (`277fec6`).
The current `develop` build includes the rebuilt CIA with the wide-view
polish (`0028`..`0034`), the native BO7/Cerberus (`0035`),
BO4/Doppelganger (`0036`), BO2/Minotaur & Werewolf (`0037`) and BO0/Olrox
(`0038`) boss overlays, FPS COUNTER setting and renderer fixes, included in
the user's hardware-confirmed wide build. The stable 0.0.1-beta release on
`main` remains 3DSX-only; this document covers the current v1.6/wide branch.

## Tools

Not committed to the repository (they go under gitignored `build/tools/`):

- **makerom v0.19.0** — `3DSGuy/Project_CTR`, release
  `makerom-v0.19.0-ubuntu_x86_64.zip`, binary `build/tools/makerom`.
- **bannertool v1.2.3** — `carstene1ns/3ds-bannertool`, release
  `bannertool-1.2.3-linux.tar.gz`, binary `build/tools/bannertool`.

`build_3ds.sh` searches `build/tools/`, its common platform subdirectories,
and `PATH`, or accepts `MAKEROM=` / `BANNERTOOL=`.

## Build

From the repo with the v1.6/current ELF and SMDH built:

```sh
build/tools/bannertool makebanner \
  -i /tmp/sotn-clean-v16/port/3ds/assets/banner.png \
  -a /tmp/sotn-clean-v16/port/3ds/assets/banner.wav \
  -o /tmp/sotn_banner.bnr

build/tools/makerom -f cia -o dist/SOTN3DS.cia -target t -exefslogo \
  -rsf port/3ds/cia/app.rsf \
  -elf /home/luis/Workspace/3ds/sotn-clean-build/sotn3ds-game.elf \
  -banner /tmp/sotn_banner.bnr \
  -icon /home/luis/Workspace/3ds/sotn-clean-build/SOTN3DS.smdh \
  -ver 2          # packed major<<10 | minor<<4 | micro: 0.0.2 -> 2
```

`build_3ds.sh --cia` also works on a bootstrapped v1.5 tree; it converts
`$VERSION` (`0.0.2`) to the packed `-ver` value. makerom's BLZ compression of
the large v1.6 ELF takes about 70 seconds, so don't mistake it for a hang.

The generated artifact is `dist/SOTN3DS.cia` (install with FBI/Luma on
hardware; Azahar accepts it with `azahar -i <cia>` and can launch the installed
`.app`).

## RSF changes that fixed the CIA

`port/3ds/cia/app.rsf` now configures the New 3DS target and all process
permissions/mappings the game actually uses:

- **New 3DS mode:** `SystemModeExt: 124MB`, `CpuSpeed: 804MHz`,
  `EnableL2Cache: true`, `CanAccessCore2: true`, `SpecialMemoryArrange: true`,
  `MaxCpu: 0x9E`.
- **DSP I/O mapping:** `IORegisterMapping: 1ff00000-1ff7ffff` — without this,
  libctru NDSP accessed unmapped `0x1FF...` addresses (about 70,000
  `UnmappedAccess` errors per Azahar boot; no audio).
- **VRAM mapping:** `MemoryMapping: 1f000000-1f5fffff:r` — for citro3d/GSP.
- **Filesystem:** `DirectSdmc` + `DirectSdmcWrite` so `sotn3ds.cfg`, traces and
  PS1 memory-card files can be written under `/3ds/SOTN3DS/`.
- **Services:** added `ptm:sysm`, used by `osSetSpeedupEnable` for
  `ConfigureNew3DSCPU`; without it the New 3DS speedup request fails on
  hardware.
- **Version:** makerom `-ver` expects a packed integer (`major<<10 |
  minor<<4 | micro`), not a dotted string; `0.0.2` is `2`.

## Validation

- `ctrtool` reports exheader: New3DS `snake prod` 124MB, 804MHz, L2 YES,
  core 2 YES, I/O mapping `0x1FF00000-0x1FFFFF`, static mapping
  `0x1F000000-0x1F5FFFFF:r`, `ptm:sysm`, Direct SDMC read/write.
- Current artifact: `dist/SOTN3DS.cia`, md5
  `180b581c9c50f1aa4b49553e668f817a`, 9,592,256 bytes, version `0.0.2`
  (rebuilt with patches `0028`..`0041`, renderer fixes including the
  `DRAWENV` background-fill sky fix, the bottom-screen FPS COUNTER setting,
  the wide-room slide/dash edge fix, the native BO7/Cerberus +
  BO4/Doppelganger + BO2/Minotaur & Werewolf + BO0/Olrox links, the
  PlaySeq NULL-SEQ guard, the native confessional bells chime player and the
  XA voice-dialogue teardown fix; version stays 0.0.2; included in the
  hardware-confirmed build and merged into `develop`).
- Azahar install (`azahar -i`) and launch of the installed `.app`: title
  screen and NO3 stage boot; trace shows `boot: ...`, `MODULE open=sel/no3`;
  zero `UnmappedAccess` log lines (previously ~70k from NDSP).
- Hardware: user confirmed the CIA works perfectly on New 3DS/New 2DS XL
  (2026-12-26). Keep the standard install/gameplay/audio/save/settings and
  suspend/resume checklist for future CIA rebuilds.
