# Intermittent full-system freeze between Black Marble Gallery and Reverse Castle Center (2026-12-22/23)

Status: **FIXED and hardware-confirmed (2026-12-23)**, promoted to stable
`a095d493cbff` (81 SOTN / 21 psyz patches). Hardware retested the RNO0 -> RCEN
center transition multiple times with no freeze. Fix is psyz patch `0022`
(one loop rewind attempt before stopping XA instead of livelocking under the
audio lock); boot spawn hook fix is patch `0087`. Test/diagnostic artifacts
removed.

## Report (hardware, stable `5893861dcf75`)

Playing as **Maria** in the inverted castle:
- Saved near the center of Black Marble Gallery (`RNO0`) after the clock
  room, just before the final battle area.
- After loading the save, going **directly** from Black Marble Gallery toward
  Reverse Castle Center (`RCEN`) froze the whole 3DS.
- If the player first went to the clock room and then back toward the center,
  `RCEN` loaded fine.
- Going back from `RCEN` to Black Marble Gallery also froze.
- The regular-castle counterpart (`NO0` <-> `CEN`) was tested and works.
- No crash dump was produced (not a data abort/exception); the system was
  hard-frozen.

Later attempts to reproduce the freeze were unsuccessful. A diagnostic trace
build (`dist/SOTN3DSGPU-v15-RNO0RCENTrace.3dsx`, md5
`47764500b8e494e7d7cc95258b2bf34a`) was provided; the first log captured
later turned out to be from the normal build (only the permanent
`MODULE open`/`GPU ot` lines, no detailed trace markers).

## Current assessment

No fix has been made. This is currently an **intermittent/unreproduced**
transition hang, not a deterministic RNO0/RCEN link bug:
- normal-castle transition works;
- a retry with the same area/save did not reproduce;
- no exception dump means it is not a memory fault caught by Luma.
Likely timing-sensitive paths include audio/VAB/SPU lockup, SD/FS contention,
or a transition-state race rather than a missing stage/overlay (both `RNO0`
and `RCEN` are statically linked and their normal entry paths work).

The transition itself uses the standard warp-room path:
`D_800A245C[5]` (`NO0 -> CEN`; inverted `RNO0 -> RCEN`) outbound and
`D_800A245C[7]` (`CEN -> NO0`; inverted `RCEN -> RNO0`) return.

## Diagnostic trace build

`dist/SOTN3DSGPU-v15-RNO0RCENTrace.3dsx` (md5
`47764500b8e494e7d7cc95258b2bf34a`) is stable plus event-only `Sotn3dsTrace`
logging to `sdmc:/3ds/SOTN3DS/trace.log` (no `perf.txt` needed; truncates on
boot):
- `PLAY gs=... step=... stage=... eng=... tele=...` on any HandlePlay state
  change;
- `WARP x=... y=... def=... tele=...` when entering a warp room;
- `OVERLAY <stage> -> 0/1` in `LoadStageOverlay`;
- `SIM_LOAD id=... type=... stage=...` in `LoadFileSim`;
- `VH_WAIT`/`VB_WAIT id=...` around VAB upload waits;
- `ENGINE_INIT stage=... tele=... room=...` at `RunMainEngine` init.

The instrumentation was built from temporary source edits and reverted
afterwards; source tree is clean (`verify_patches.sh` PARITY OK, 77 patches),
stable artifact untouched.

## Next steps if it recurs

1. Reproduce with the trace build and copy `sdmc:/3ds/SOTN3DS/trace.log` (last
   lines show the last transition/load step reached).
2. Note whether HOME responds (app hang vs system/GPU lock) and whether it is
   tied to Maria / a specific save / a specific room.
3. If the log stops at `VH_WAIT`/`VB_WAIT`, investigate SPU/VAB lock state
   (audio thread deadlock) and consider adding PS/SPU state tracing.
4. If it stops between play steps or at `ENGINE_INIT`, add fine-grained
   `Play_PrepareNextStage` substep tracing (LoadStageChr/Gfx/audio) and check
   SD access retry loops.


## 2026-12-23 reproduction log (normal build)

User reproduced the freeze again going toward the center of the inverted
castle and supplied `dumps/trace.log`:

```text
boot: SOTN 3DS native port (New 3DS speedup enabled)
boot: data sdmc:/3ds/SOTN3DS/game.bin (ISO9660)
boot: START + SELECT quits when the game returns
GPU ot last_slot=0
MODULE open=sel
MODULE open=rno0
MODULE open=rcen
MODULE open=rno0
MODULE open=rcen
```

This matches the normal build's permanent logs (it does not contain the
temporary `PLAY`/`STG`/`ENGINE_INIT` trace markers), so it only narrows the
hang to: after `Psyz_ModuleOpen("rcen")` is entered, before the next module
open; the module's `Psyz_ModuleStart` runs immediately after that trace line.
Sequence suggests the first `RNO0 -> RCEN` transition completed, then
`RCEN -> RNO0`, then the second `RNO0 -> RCEN` hung. No crash dump was
produced (hard freeze, not a CPU exception).

### Trace build 2 instrumentation crash (crash_dump_00000013)

The first fine-grained trace build (`RNO0RCENTrace2`, md5
`49bcd5454787abef81ec0ceb3f66d9e6`) crashed while loading a stage with
`crash_dump_00000013`: data abort, `FAR=0x3`, `pc=0x1b08f4`
(`ldrb r3, [r3, #3]`). That was a bug in the trace itself, not the game: the
new `ENGINE_INIT start` marker read `D_801375BC.def->objLayoutId` (offset 3 in
`RoomDef`) before `func_800F16D0()` had set `D_801375BC.def`. Removed/deferred
that dereference.

### Trace build 3 (fixed)

`dist/SOTN3DSGPU-v15-RNO0RCENTrace3.3dsx` (md5
`e8bd23f4365e2c3511d557813b6101ac`) is stable plus the fine-grained
event-only logging:
- `MODULE start/started/close`, `OVERLAY ... before open -> n/Failed`
- `SIM_LOAD`, `STG_PRG before/after`, `VH_WAIT/DONE`, `VB_WAIT/DONE`
- `PLAY gs=...`, `PREP_NEXT`, `STG_WAIT ...`, `PLAY_INIT ...`
- `ENGINE_INIT start` / `stage_now room` (guarded null check) / checkpoints
  around room layer, music, GFX, entities, servant, primitives
- `MAIN pre/post` markers around UpdateGame/render/VSync/LoadPendingGfx/
  DrawOTag during the transition (`gs <= Play_Init`)
- `HB` heartbeat every 120 frames with state/stage/engine/tele/CD step
- `PRESENT begin/end` every 120 frames

Temporary instrumentation was built and reverted; source tree is clean and
`verify_patches.sh` is PARITY OK (80 SOTN / 20 psyz). Stable artifact
untouched.

Next: reproduce with `RNO0RCENTrace3`, pull `sdmc:/3ds/SOTN3DS/trace.log`, and
note whether HOME responds, whether audio keeps playing, and whether the
freeze is tied to Maria/save/room. The last marker will identify the exact
phase (overlay start, engine init sub-step, render/VSync, audio, or SD).


## 2026-12-23 Trace3 reproduction log

`dumps/trace.log` from `RNO0RCENTrace3` (`e8bd23f4365e`) shows the full
transition completing cleanly both ways until the final RCEN entry:

- `RNO0` boot/load (`stage=20`, `tele=16`, Maria `p=2`) initializes fully.
- `RNO0 -> RCEN` (`stage=28`, `tele=5`): all `Play_*` steps, stage PRG/overlay
  (`rno0` closed, `rcen` opened/started), `Play_Init`, and every
  `ENGINE_INIT` checkpoint through `ENGINE_INIT done stage=28` complete.
- The next frame logs `PLAY gs=3 stage=28 eng=1 tele=5 d98=0 p=2`
  (`Play_Default` / `Engine_Normal` entry), then the log stops: no `HB`, no
  `PRESENT`, no crash dump. So the freeze is on the first `Engine_Normal`
  frame (or in the render/present/update phases of that frame), after RCEN
  engine init has finished.
- Note: `ENGINE_INIT stage_now=20 room=ffffffff` on RNO0 shows
  `D_801375BC.def` is not yet valid right after `func_800F16D0()` there; the
  trace now only reports it through a null guard.

### Trace build 4

`dist/SOTN3DSGPU-v15-RNO0RCENTrace4.3dsx` (md5
`fb06c3adfaad5b54a259b4c7e111d028`) adds per-frame phase markers while in
RCEN (`STAGE_RCEN`) and around `Engine_Normal`:
- `DEF pre DemoUpdate / pre RunMainEngine / post RunMainEngine`
- `EN enter`, `EN post_2014`, `EN pre/post_hit`, `EN pre/post_player`,
  `EN pre/post_update`, `EN pre/post_2860`, `EN pre/post_mapcheck`,
  `EN pre/post_entloop`, `EN pre/post_camshake`, `EN post_fade2`,
  `EN post_hud`, `EN post_414c`, `EN pre/post_musicresume`, `EN end`
- `MAIN pre/post UpdateCd`, `MAIN pre/post DrawSync`,
  `MAIN pre/post LoadPendingGfx`, plus the existing UpdateGame/render/VSync/
  DrawOTag phase markers extended to all RCEN gameplay frames.

Instrumentation was reverted after build; source tree is clean and
`verify_patches.sh` PARITY OK (80/20), stable artifact untouched.

Next: reproduce with Trace4 and pull `sdmc:/3ds/SOTN3DS/trace.log`. The last
marker should isolate the exact call inside the first RCEN gameplay frame.


## 2026-12-23 Trace4 reproduction log

`dumps/trace.log` from `RNO0RCENTrace4` (`fb06c3adfaad`) shows the first
several RCEN gameplay frames completing entirely:

- `ENGINE_INIT done stage=28` followed by full `Engine_Normal` phases
  (`EN enter` through `EN end`, `DEF post RunMainEngine`).
- Full `MainGame` phase sequence each frame: render, `UpdateCd`, `VSync` /
  `DrawSync`, `LoadPendingGfx`, `DrawOTag`.
- Three complete post-init frames are logged; the last line is
  `MAIN post DrawOTag` (stage 28, gs=3, eng=1). No next
  `MAIN pre UpdateGame` / `HB` / `PRESENT` follows, and no crash dump.
- So the hang happens after `DrawOTag` returns, before the next loop
  iteration: likely inside `func_800EA7CC()` (palette updates),
  `func_801361F8()` (sound/CD command update), the `CdInit/MuteSound` check,
  or the MainGame tail. It is not in engine/entity/render/DrawOTag.

### Trace build 5

`dist/SOTN3DSGPU-v15-RNO0RCENTrace5.3dsx` (md5
`c040c14f8bda53b074e51c6ff758ae91`) adds:
- `MAIN pre/post EA7CC`, `MAIN pre/post 1361F8`, `MAIN pre/post CdCheck`
  (with `func_80131F28()` value), `MAIN CdInit[/done]`, `MAIN loop_end`.
- Inside `func_801361F8`: `SND pre_010`, `pre_ExecSfx`, `pre_35D8C`,
  `pre_ExecSoundCommands`, `pre_33FCC`, `pre_ExecCdSoundCommands`,
  `pre_SpuSetKey`, `post_SpuSetKey`, `pre_31FCC`, `pre_SetCdVolume`,
  `SND done`.

Instrumentation reverted after build; source clean, `verify_patches.sh`
PARITY OK (80/20), stable artifact untouched.

Next: reproduce with Trace5; the last marker will be one of those calls (or
the exact audio subcall inside `func_801361F8`).


## 2026-12-23 Trace5 log — freeze is inside ExecCdSoundCommands

`dumps/trace.log` from `RNO0RCENTrace5` (`c040c14f8bda`, very slow because it
traced every frame) completes all RCEN engine/render/VSync/DrawOTag phases,
runs `func_800EA7CC()` and enters `func_801361F8()`, then stops at:

```text
MAIN pre 1361F8
SND pre_010
SND pre_ExecSfx
SND pre_35D8C
SND pre_ExecSoundCommands
SND pre_33FCC
SND pre_ExecCdSoundCommands
```

It never reaches `SND pre_SpuSetKey` / `SND done` on that frame. So the hang
is inside `ExecCdSoundCommands()`, not in `func_800EA7CC`, `SpuSetKey`,
`SetCdVolume`, render/VSync/DrawOTag, or Entity/engine updates.

Context from the same log:
- RCEN engine init queues music `currentMusicId = 0x325` (XA config 0x25:
  looping `unk230=1`, `cd_addr=0x22330`, file 4/channel 4; loop entry config
  0x26, `cd_addr=0x26100`).
- `ExecSoundCommands` adds `CD_SOUND_COMMAND_START_XA`; the next three
  `ExecCdSoundCommands` calls run steps of `CdSoundCommand4` and the third
  hangs (step 4/5: loop setup / `CdlSetloc`, or the audio lock inside it).
- No crash dump: hard freeze.

### Trace build 6 (lightweight)

`dist/SOTN3DSGPU-v15-RNO0RCENTrace6.3dsx` (md5
`2f61ee4e838518e478dfee02adca4824`) drops the per-frame spam from Trace5 and
keeps only low-volume markers:
- `CDQ enter/done cmd=... pos=... step=... playing/cur/queued`
- `CD4 enter/pre/post Setmode, Setfilter, loop, MakeCdLoc, Setloc, ReadN, Nop`
- `DOCD enter/sync/control com=...`
- `LIB pre/post XaLoopLock`, `SetmodeLock`, `XaReadLock`, `PauseLock`
- `PLAY` gs/stage/eng/tele changes, `HB` every 120 frames, `SIM_LOAD` /
  `STG_PRG before/after`.

Source tree restored clean; `verify_patches.sh` PARITY OK (80/20), stable
untouched.

Next: reproduce with lightweight Trace6 (normal speed) and pull
`sdmc:/3ds/SOTN3DS/trace.log`; the last marker will name the exact CD command
and subcall/lock.


## 2026-12-23 Azahar reproduction attempt

Azahar did not reproduce the freeze, but confirmed the RNO0 <-> RCEN
transition/music path works normally in the emulator:

- Direct RCEN boot (`boot.txt stage=0x28 player=2`): `CDQ`/`CD4` processed the
  RCEN music (XA config 0x25) through Setmode, Setfilter, XaLoop, Setloc,
  ReadN and Nop; ran 721+ frames with no hang.
- Automated elevator loop in Azahar: spawned in RNO0 room 0x15 on the elevator
  (`spawn=rno0-elevator`, temporary test only) with `RCEN_OPEN` forced and
  alternating 4s UP / 4s DOWN input; it completed three full RNO0 -> RCEN ->
  RNO0 round trips (6 transitions) in 50s, with all CD4 steps completing each
  time, no freeze and no crash.
- Found and fixed a test-harness issue while doing this: the boot spawn hook
  set `D_8003C730 = 1` and never cleared it after placing the player. That
  made `func_800F16D0()` return the current stage for every later warp (so
  the elevator transition reloaded RNO0 instead of RCEN and looked like the
  character being pushed down). Patch `0087` clears `D_8003C730` after
  `SpawnPoint_PlacePlayerNow()`.

Conclusion: the hang is hardware/timing-specific (likely the audio/CD lock
around `ExecCdSoundCommands` when RCEN XA music starts), not a missing
RNO0/RCEN stage link. Azahar is not a reliable reproducer for it.

### Clean Trace6 artifact

The earlier `RNO0RCENTrace6.3dsx` had stale per-frame objects from Trace5
(hence still slow). Rebuilt cleanly as lightweight:
`dist/SOTN3DSGPU-v15-RNO0RCENTrace6.3dsx`, md5
`cbd9d984dbf994494a741e83852d2519`, logging only `CDQ`, `CD4`, `DOCD`,
`LIB *Lock`, `HB` and `PLAY` state changes. Use this on hardware to identify
the exact CD subcall/lock where the freeze happens.


## 2026-12-23 Trace6 hardware log — root cause and fix

`dumps/trace.log` from clean `RNO0RCENTrace6` stopped at:

```text
CDQ enter cmd=4 ... queued=37
CD4 enter step=4 id=37 queued=37
CD4 pre loop mode=1 id=37
CD4 loop value=208661 curpos=52603
LIB pre_XaLoopLock sector=208511
```

There is no `LIB post_XaLoopLock`, so the main thread is blocked in
`Psyz_CdSetXaLoop()` waiting for `Psyz_AudioLock()`. The audio thread holds
that lock while pulling XA samples, and was livelocked here:

1. RNO0 had been playing music 0x338 (XA config 0x38). Its XA stream was still
   active in PsyZ's `libcd.c` (`xa.active=1` on the audio thread).
2. On the direct RNO0 -> RCEN center transition the usual CD loading room/mute
   step is skipped. `Play_PrepareNextStage` calls `MuteSound()`, which resets
   `g_PlayingXaBgmId=0` and clears the SOTN CD command queue, but does not stop
   the old XA stream in `libcd.c`; RCEN immediately queues START_XA for
   music 0x325 (config 0x25).
3. `CdSoundCommand4` runs `CdlSetfilter` for the new config (file 4/channel 4)
   while the bus libre cd audio thread is still reading the old RNO0 stream
   (file 1/channel 0).
4. `xa_read_and_decode_sector()` sees >8 non-matching sectors, rewinds to the
   old loop target, finds no matching sector there either, and loops that
   rewind forever while holding `Psyz_AudioLock`. The main thread then blocks
   acquiring the same lock in `Psyz_CdSetXaLoop` -> hard freeze.
   (Azahar did not hit it because in the spawn-hook test D_8003C730 skipped
   RNO0's music start, and later timing/host scheduling differs; the normal
   RNO0 <-> RCEN transition/music path works repeatedly there.)

Fix: psyz patch `0022-fix-cd-xa-loop-livelock.patch` limits XA loop rewinds to
one attempt per matching run. If the loop target still produces no matching
sector, `xa_read_and_decode_sector()` returns 0 (stream stops) instead of
spinning under the audio lock; a matching sector resets the retry counter so
valid loops still work. `loop_retries` is reset when `psyz_xa_read()` starts a
new stream.

Test artifact: `dist/SOTN3DSGPU-v15-RNO0RCENFix.3dsx` (md5
`a095d493cbff09e7bcb726ade80aaaa7`), stable untouched. If the freeze still
recurs, run the clean Trace6 (`cbd9d984...`) to confirm the new stopping point.


## Confirmation

User hardware-tested `dist/SOTN3DSGPU-v15-RNO0RCENFix.3dsx`
(`a095d493cbff09e7bcb726ade80aaaa7`) and could not reproduce the freeze over
multiple attempts. Promoted to stable (`dist/SOTN3DSGPU.3dsx` =
`dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`); test/trace artifacts removed.
