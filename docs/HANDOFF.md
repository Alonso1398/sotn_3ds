# Session handoff

This page is the quickest way to resume work without re-deriving the current
state. It reflects the `main` branch at the time of writing; run `git log -1`
for the exact commit.

## Current state

**Boot (2026-12-17):** normal boot goes through the SEL title screen
(`Game_Title` / `HandleTitleScreen`) and then START -> main menu. The old
`InitSel` "direct NZ0 unless `sdmc:/3ds/sotn/title`" hook is REMOVED — it
landed on the debug stage-select black screen (`Play_Init`), not NZ0. Direct
stage boot for dev is only `sdmc:/3ds/sotn/boot.txt` (`stage=`/`player=`/
`demo=` in `port/3ds/source/game_main.c`). The Konami logo FMV is still the
`func_801B9C80` stub in `src/pc/stages/stage_sel.c`.

**Display:** the top screen must be RGB565 and is stored 240x400 in
memory; the presenter transposes it into 400x240. Raw `gfxInitDefault()`
uses BGR8, which was the source of the long-standing scrambled image.

**Static weapon overlays:** all 59 retail weapon IDs + Saturn mod weapons
60-63 are linked for both hands (126 modules), generated into
`port/3ds/source/weapons/` and registered through
`static_weapon_entries.inc`. Saturn item art is loaded from
`BIN/WEAPON2.BIN` (patch `0085`). Missing weapon data from
`asm/us/weapon/data/w_XXX.data.s` is converted into C under
`port/3ds/source/weapons/data/` (see `docs/ALL_WEAPONS_LINK_RESEARCH.md`).
Each wrapper prefixes the overlay's global/data symbols; per-hand
`g_HandId`/`g_WeaponCluts` and BSS state are separate.

- **Ultimate PC build:** validated. The full Ultimate v1.4 disc rebuilds
  bit-identically (`901d7465…`), and the modded PC PsyZ target boots NZ0.
- **3DS backend:** builds. `sotn3ds-game` statically links DRA + RIC + SEL +
  NZ0 and has a static overlay registry.
- **3DS runtime data:** single-copy `game.bin` + `game.cue`. A native ISO9660
  reader (`port/3ds/source/iso_3ds.c`) feeds `src/pc/io.c`; the CD/XA/FMV layer
  reads raw sectors from the same image.
- **Hardware progress:** the `.3dsx` reaches the Konami logo and the
  `entering title loop` log. The logo is still garbled and ~1 fps. The
  single-bin + ISO reader + CD path builds have been tested; SEL then crashed
  on `MOD_MENU_STR` (fixed) and `MOD_MEMCPY` (fixed). Audio has not worked in
  the reported runs.
- **CIA:** still crashes / is deferred. Use the `.3dsx` for development.

## Build and run

```sh
# once, or after changing the upstream pin
python tools/bootstrap.py

# game target -> dist/SOTN3DS.3dsx (+ .smdh, .cia if tools exist)
./build_3ds.sh
./build_3ds.sh --no-cia       # skip CIA
./build_3ds.sh --test         # M2 bring-up harness instead
./build_3ds.sh clean
```

The builder stages the app and the single data image:

```sh
python -m builder.sotn3ds_builder \
    --bin "output/SOTN Ultimate (PS1 Version) v1.4.bin" \
    --sd /path/to/sd
```

SD layout:

```
sdmc:/3ds/sotn/
  SOTN3DS.3dsx (or .cia)
  game.bin                 the only game-data copy
  game.cue
  sotn3ds.cfg
  saves/
  logs/
sdmc:/3ds/dspfirm.cdc      required for NDSP audio
```

Delete any old `sdmc:/3ds/sotn/disks/us` tree; the runtime no longer uses it and
it duplicates ~586 MB.

## What was fixed during the first hardware runs

| Symptom | Cause | Fix |
|---|---|---|
| Crash in `ndspInit` | no `sdmc:/3ds/dspfirm.cdc`; libctru writes through a bad DSP pointer | check the firmware before `ndspInit`; skip audio if absent |
| START froze | `threadJoin(U64_MAX)` on the audio thread | bounded wait + detach |
| Hard freeze in `DoCdCommand` | audio thread held a non-recursive lock, `Psyz_CdPullSamples` re-locked it | `RecursiveLock` |
| Crash in `ModJpDubCopy` | `MOD_DUB_STATE` hard-coded to PS1 `0x8013644C` | use native `g_ModDub` on PC/3DS |
| Crash in `ModDubTextCopy` | wrote into `g_RelicDefs`, which is `const`/rodata on native | keep the relic table writable on native |
| Crash reading `0x800A8458` | `MOD_MENU_STR` fixed at PS1 `0x800A838C` | point it at native `g_MenuStr` |
| Save/status conversion | `MOD_MEMCPY` called PS1 BIOS `0x800160C4` | use native `memcpy` on PC/3DS |
| Crash writing `0x05224EF8` | `AllocPrimitives()` returned -1 (primitive pool exhausted); SEL wrote through `&g_PrimBuf[-1]`, which aliases `g_GpuUsage` | reset `g_GpuUsage` per SEL frame / at menu init, clear primitives, and return a dummy slot instead of -1 on native |
| Intro video | PsyZ `libpress` MDEC functions are `NOT_IMPLEMENTED` stubs; `func_801B9C80` in `src/pc/stages/stage_sel.c` just ends the intro | FMV/MDEC is currently skipped/broken; the garbled "logo" is the title screen, not decoded video |
| Title screen extremely slow | `func_801B1FD8` stubbed and `fputs()` to stderr for every glyph; the 3DS bottom console redraw dominates | keep the PC diagnostic but stay silent on 3DS |
| Possible CPU starvation | audio thread priority `-2` (higher than main) running the software SPU mixer | lower to `0x3A` and print a once-per-second game-state line |
| RIC2 path | fixed PS1 pointer `0x8013C000` | disabled the unused native CD overlay path |
| Konami logo garbage | the game had no CD path, so CD-streamed FMV had no data | pass `game.cue`; builder copies `game.bin`; direct ISO reader |

## Known issues / next steps

1. **Test the current build on hardware.** Use `dist/SOTN3DS.3dsx`, `game.bin`,
   `game.cue`; no `disks/us`.
2. **Title screen / FMV.** PsyZ's `libpress` MDEC entry points are stubs, so
   the Konami FMV is skipped by the PC SEL stub and any `Game_VideoPlayback`
   cutscene cannot decode. The garbled image is the title screen. Fix the
   title-screen texture/VRAM path first; then implement MDEC (`DecDCTin`,
   `DecDCTout`, `DecDCTvlc`, sync) or a pre-decoded video path.
3. **Sound.** Confirm `sdmc:/3ds/dspfirm.cdc`, look for the `dspfirm` warning,
   then verify NDSP/SPU and the CD/XA path.
4. **Remaining PS1 assumptions.** Continue the audit for:
   - fixed `0x80xxxxxx` pointers used as writes;
   - `const` tables written at runtime (PS1 RAM was writable);
   - overlay CD-load paths that assume PS1 destination addresses.
   The main remaining fixed macros are already mapped in `include/game.h`'s
   `VERSION_PSP || VERSION_PC` branch. `FAMILIAR_PTR`/`WEAPON0_PTR` are still
   fixed but are only used by CD overlay callbacks the PC/3DS path does not
   take.
5. **Overlays.** Only SEL + NZ0. Add other stages/weapons/servants/bosses as
   static modules using the same duplicate-symbol rename scheme.
6. **CIA.** Investigate the separate `.cia` boot issue later.
7. **Trace prints.** `SoundInit` and `MainGame` currently print step markers;
   remove them once the title screen is stable.

## Debugging playbook

Crash dump parser (Luma3DS):

```sh
# easiest: tools/parse_crash_dump.sh dumps/crash_dump_XXXX.dmp
# (caches LumaTeam/luma3ds_exception_dump_parser under ~/.cache/sotn3ds/)
python3 -m luma3ds_exception_dump_parser dumps/crash_dump_XXXX.dmp
```

If the parser package is not installed, clone
`https://github.com/LumaTeam/luma3ds_exception_dump_parser` and run it from
there.

Map a fault PC:

```sh
export PATH=/opt/devkitpro/devkitARM/bin:$PATH
arm-none-eabi-addr2line -f -C -e build/upstream/build/3ds-test/sotn3ds-game.elf <pc>
```

Important: addresses change when the game is rebuilt. A dump is only meaningful
against the ELF from the same build. The 3DS clock may be off relative to the
PC, so use the dump number/latest file rather than timestamps.

Useful trace points already in place:

- `SoundInit: ...` in `src/dra/sound.c`
- `MainGame: ...` in `src/dra/42398.c`
- `Psyz` logs use the source basename and `PSYZ_LOG_LEVEL_W` for the 3DS target.

## Architecture decisions

- **One `.bin` on SD.** The runtime reads ISO9660 files and raw CD/XA/FMV
  sectors from it. `disks/us` is developer-only via `--extract`.
- **Static overlays.** No `dlopen` on 3DS; each stage's globals are renamed per
  stage with `port/3ds/stage_dup_syms.cmake`.
- **PC baseline first.** PsyZ PC builds and runs; use it for correctness before
  blaming the 3DS backend.
- **CIA deferred.** The 3DSX is the development path.
- **No game data in git.** Discs, extracted trees, dumps, reports and builds
  are ignored.

## Important files

| Path | Role |
|---|---|
| `port/3ds/source/game_main.c` | 3DS game entry, `chdir`, ISO init, `InitGame` |
| `port/3ds/source/iso_3ds.c` | ISO9660 reader over `game.bin` |
| `src/pc/io.c` (patched) | 3DS file loader uses the ISO reader |
| `src/pc/sim_pc.c` | PC/3DS file/overlay loader, `g_ModDub` |
| `port/3ds/CMakeLists.txt` | game/test targets, static overlay renames |
| `port/3ds/stage_dup_syms.cmake` | per-stage duplicate globals |
| `port/3ds/source/3ds_audio.c` | NDSP + recursive audio lock |
| `build_3ds.sh` | one-command outputs |
| `builder/` | validate `.bin`, copy app + single data image |
| `patches/sotn-ultimate/*` | native portability fixes |
| `patches/psyz/0001-3ds-platform.patch` | PsyZ 3DS backend |
