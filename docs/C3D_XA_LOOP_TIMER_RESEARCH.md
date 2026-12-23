# Research: XA music never loops — the broken playback clock (2026-11-18)

Research-only. Follows `C3D_AUDIO_LOOP_RESEARCH.md`.

## The mystery chain

1. "Music ends at the proper point, doesn't loop" — looked like an exact
   region end (we tried `unk228` region math).
2. "Music restarts but replays the intro" — auto-rewind to stream start.
3. "Music restarts from the middle of the intro" — even `Psyz_CdSetXaLoop`
   with the next config's address restarts mid-intro.

**Resolution: none of those were real boundaries.** The music ends when the
XA stream simply runs out of matching sectors *at our actual frame rate*,
and everything about "where" it restarts depends on how long the game has
run. The track always dies after the same *wall-clock* duration, not at a
disc position.

## Root cause: `VSync` is not a clock

SOTN loops XA music by comparing `unk228` against elapsed 60 Hz frames
(`CdSoundStartXaPlayback`): `VSync(-1) - D_8013AEF4 >= D_8013AE90`.

PsyZ 3DS:

```c
int VSync(int mode) {
    if (mode < 0) return Psyz_VideoVSync(-1);   // ← always returns 0!
    ...
    return elapsed;                              // also always 0
}
```

`Psyz_VideoVSync` is implemented as: `mode==0 → Sotn3dsPresent(); return 0`.
There is **no VBlank counter anywhere**. The game's "elapsed frames" is
therefore **always 0**:

- `D_8013AEF4 = VSync(-1)` records 0 at music start.
- `VSync(-1) - D_8013AEF4 = 0 - 0 = 0` forever.
- `D_8013AE90 >= 0` is always true → `CdSoundStartXaPlayback` returns
  early every frame → **no loop command is ever queued**. This also
  explains all previous "ended at proper point" observations: the game was
  never timing anything; only the audio thread's own consumption ended the
  stream.

The audio thread has the only functioning timebase
(`Psyz_RcntAdd(num_frames)`), and it feeds the real-time SPU/root-counter
interrupts (CD step timers etc.) — but NOT the VSync frame counter the
music loop uses.

## Why the auto-rewind lands "mid-intro"

The rewind only fires after the stream has run out (64 non-matching
sectors), i.e., after ~intro+loop sectors have been consumed *at our
wall-clock rate*. The position where the disc happens to end has nothing to
do with the game's intended loop point — hence "middle of the intro" was
just where the last scan ended. All address arithmetic (channel additions,
pregap, ×1.25) was a red herring; the addresses in `Psyz_CdSetXaLoop` are
probably fine.

## The fix: a real VSync counter (small, correct)

Make `VSync` return real elapsed VBlank frames:

1. In `Sotn3dsGpuPresent` (or `Sotn3dsPresent`), which runs once per
   presented frame on the main thread, increment a global counter.
   `VSync(0)` already calls it. Use the 3DS VBlank-count (e.g. from
   `gspGetVBlankCount()` — cheap, no waiting) or count presentations.
2. `VSync(-1)` returns that counter; `VSync(0)` returns the *delta* since
   the previous `VSync(0)` call (typically 1, matching PS1 semantics where
   VSync(0) returns the number of frames passed... on PS1, `VSync(0)`
   blocks until VBlank and returns elapsed VBlanks since the last call).
3. Keep everything else unchanged. The game's loop timer then advances at
   our true frame rate: at ~34 fps the track that loops after 57 s of 60 Hz
   frames loops after ~100 s wall-clock. Optionally scale by 60/real_fps to
   loop at real-time — but PS1 semantics is frames, so a 30 fps port loops
   music slower; the auto-rewind safety net stays for when the stream ends
   before the timer.

Design choice documented, not yet implemented (research mode).

## Rejected/deferred

- Region-length stops (0006, tried; wrong semantics, reverted).
- Trusting `D_8013B65C`/`Sotn3dsPresent`'s wall clock: we already print
  `gpu_fps`; do NOT convert the game to wall-clock pacing — the whole game
  is frame-driven; faking only VSync(-1) is minimal and exact.

## Validation plan

1. Implement the VBlank counter; instrument `xa4`/`xa6` debug prints
   (`SOTN3DSGPULoopDebug` already built but unrun — reuse if handy).
2. On hardware: enter a music room, wait ~2× intro duration; expect an
   `xa6` print (game-issued loop command) and a correct loop jump.
3. Verify `SoundWait`/`CdStep_DiskErr` paths still behave (they consume
   `VSync(-1)` deltas too: `D_8013B65C`, `D_8013AEF4`).
4. At 60 fps, loop timing equals PS1 exactly; at ~34 fps loops occur at
   ~1.76× wall time — acceptable, and the 64-sector auto-rewind keeps music
   continuous meanwhile.

## Implementation (work mode)

Implemented `patches/psyz/0011-vsync-clock.patch`:

- `3ds_gpu.c` keeps `g_vblank_count`, incremented at the top of
  `Sotn3dsPresent` (once per presented frame).
- `Psyz_VideoVSync(-1)` returns it; `VSync(-1)` therefore advances at the
  port's real presentation rate.
- `VSync(0)` behavior is unchanged (presents, returns 0).

Builds:

- `dist/SOTN3DSGPUVSyncClock.3dsx` — normal
- `dist/SOTN3DSGPUClockDebug.3dsx` — same + `xa4`/`xa6` loop-command logs

Expected now: the game's loop timer advances, `CdSoundStartXaPlayback`
queues the loop command, and `CdSoundCommand6` re-seeks to the configured
loop point. At 30–34 fps the loop period is stretched by 60/actual_fps
(frames, not wall time), which matches PS1 timer semantics; the auto-rewind
safety net remains for any gap before the command.

## Addendum: why the loop point is still wrong (2026-11-18, research)

With the VSync clock in place the game loop timer should finally advance,
yet hardware still reports "restarts before the intended loop point".
Re-reading `func_80133FCC` with the clock in mind:

```c
if (g_PlayingXaBgmId == 0) return;       // music active
if (D_801390A0 != 0) return;             // CD command machine idle
D_8013B65C = VSync(-1) - D_8013AEF4;
if (D_8013AE90 >= D_8013B65C) return;   // elapsed < track length
switch (D_80139014) { case 1: re-arm timers; case 0: queue loop command; }
```

Two failure modes remain, and both match the symptom:

### Failure mode A: the loop command *is* issued, but early

The elapsed-time clock now advances at our true frame rate, but the
*audio* consumed sectors at the audio thread's own real-time rate. These
are different clocks:

- Timer clock: main thread VSync ticks (~30–34/s).
- Stream clock: audio thread pulls (44100/s *pulls* — with quota/batching,
  roughly real time).

On real PS1 both clocks are locked (drive speed = 75 sectors/s = wall
time = VSync 60). In our port, if the audio thread stalls or runs at a
different rate than the main thread's VSync counter, `D_8013AE90` frames
expire **before** the audio consumed the full track region, and the game
issues its loop command (or re-arms) while the stream is still in the
middle of the intro → seek to the loop target lands "before" the intended
musical point, exactly as observed ("restarts before the loop point").

Sub-causes to check: audio pull rate != 44100/s sustained (quota 30%!
batched reads of 150 KB per ~0.85 s — any hiccup stretches wall-time vs
frame-count), or `VSync(0)`'s counter advancing slower than real time
(SYNCDRAW pacing at 30 fps).

### Failure mode B: `D_801390A0` stuck / command queue drops the loop

If the loop command (case 0/1) is processed while another CD sound command
is mid-step, `AddCdSoundCommand` may be skipped; with the auto-rewind
active the music restarts early regardless, masking the game's own (never
or late) loop.

## Discriminating test (use `SOTN3DSGPULoopTrace.3dsx`)

- `xa6` printed **at the wrong time / before `xarewind`**: failure mode A
  — clocks unsynchronized. Fix options:
  1. scale `VSync(-1)` by the true elapsed wall-time × 60 (make the game
     timer real-time instead of frame-count) — small change in the 3DS
     VSync, keeps PS1 behavior at 60 fps;
  2. or feed the elapsed count from the audio thread's consumed sector
     count (audio-clock-driven looping, exact but coupled).
- `xa6` **never printed** while `xarewind` fired: failure mode B —
  investigate `D_801390A0`/command-queue, not the clock.
- `xa6` printed **after `xarewind`, close to the full track length**:
  clocks fine; the loop seek itself is landing early — then check the
  `xa6 pos`/`cdloop target` values against config 47 (`0x26078` +
  channel + pregap + curpos).

Note: `SOTN3DSGPULoopTrace.3dsx` prints `xa4` (start), `cdloop target`
(loop address at start), `xarewind cur/target` (auto-rewind), `xa6` (game
loop command). The transcription of a single loop cycle will identify the
failure mode conclusively.

## Trace result (2026-11-18): loop target is cleared before playback

`SOTN3DSGPULoopTrace.3dsx`, Alchemy Lab:

Start:

```
cdloop target=208509
xa4 id=46 addr=192869 loop=208509 curpos=52588 len=6256 mode=1
```

After the stream ran out:

```
xarewind cur=223448 target=192719
```

`target=192719` is the **stream start**, not the `208509` loop address. Cause
is ordering, not address math:

1. `CdSoundCommand4` case 4 calls `Psyz_CdSetXaLoop(loop)` → sets
   `xa_loop_valid=1`, `xa_loop_sector=208509`.
2. case 6 issues `CdlReadN`.
3. `psyz_xa_read()` → `open_track_at_cd_pos()` → `close_track_file()`,
   and **`close_track_file()` clears `xa_loop_valid=0`**.
4. Playback starts with a valid stream but no loop target; `xarewind` falls
   back to `xa_stream_start_sector` (the intro start, 192719 after the
   pregap adjustment).

That is exactly the observed "restarts before the intended loop point".

### Fix (one-line ordering bug)

- Do **not** clear `xa_loop_valid` in `close_track_file()`. A track close
  happens on every `CdlReadN` (including the loop command's own read), so
  the target must survive it.
- Clear the loop target only in `psyz_stop()` (explicit stop/new track);
  `Psyz_CdSetXaLoop()` is called before every XA start/loop anyway.
- Keep the `xarewind` fallback to stream start only when no target was ever
  supplied.

Expected after fix: `xarewind target=208509`, matching the game's configured
LOOP_POINT, and the loop lands on the intended musical point. `xa6` may or
may not appear depending on the timer, but it is no longer needed for
correctness—the safety net uses the same target as the game would.

## Fix applied

`patches/psyz/0010-xa-loop-point.patch` now also preserves `xa_loop_valid`
across `close_track_file()` (moving the clear to `psyz_stop()`), so the
`CdlReadN` issued right after `Psyz_CdSetXaLoop()` no longer erases the
target. Expected xarewind target: `208509` for Alchemy Lab.

## Final pregap correction

The trace's fallback target (192719) vs printed address (192869) showed the
150-sector pregap: config addresses passed through `MakeCdLoc` include it,
but `xa_stream_start_sector`/`file offset` are LBAs after
`CdPosToInt` strips it. The loop target therefore landed 150 sectors
(~2 s) late. Both loop hooks now subtract 150 before storing the target.

## Review pass fixes (LoopFix4)

1. Verified by source arithmetic: `CdPosToInt` subtracts 150 (sys.c), so the
   `-150` on loop targets is correct.
2. Mode-2 tracks (506 one-shot voice/SFX entries) must NOT get a loop
   target from `config[id+1]` (wrong file/channel → reader livelock at
   region end). The hook now sets the target only for mode-1 music and
   invalidates it (`Psyz_CdSetXaLoop(0)`) otherwise.
3. `xarewind` now stops the stream (EOF-silence + deferred DataEnd) when
   no valid loop target exists, instead of rewinding to the stream start.
4. Residual, deferred: the game's own loop timer advances at presentation
   fps, so its re-seek fires ~1.8x late and occasionally restarts the loop
   section mid-way. Follow-up: wall-clock-based `VSync(-1)`.

## Phase trace result and final threshold

```
xarewind cur=208358 target=208359
xamatch first=208359
```

Target and first matched sector are identical: the loop address is exact
and there is zero channel-phase error. The perceived ~0.5 s lateness was
the **scan threshold**: after the loop region, the reader waited for 64
non-matching sectors (~0.85 s of silence) before rewinding. XA interleaves
at most 8 channels, so 7 misses between matches is normal; the threshold is
now **8 consecutive misses** (~0.1 s worst case). LoopFix5.

## Ring headroom (micro-stutters + loop first note)

Micro-stutters and the "loop starts at the second note" share a cause: the
CD audio ring held only 93 ms (4096 frames), while each rewind does an
fseek + 150 KB SD read and each music batch read can collide with game
asset reads on the FS. A cold read over 93 ms drained the ring exactly at
the loop transition, swallowing the loop's first note. The ring is now
16384 frames (372 ms) with a 4096-frame low-water mark (64 KB extra static
memory). `SOTN3DSGPURingHeadroom.3dsx`.

## Loop calibrated: -256 sectors

By-ear calibration with the loopshift file (vs. retail loop point): the
correct auto-rewind target is the configured loop address **minus 256
sectors** (~3.4 s). The value is suspiciously round (0x100) — likely how
the mod's XA loop regions were authored relative to the game's loop
address formula. `-256` is now the built-in default; the
`sdmc:/3ds/SOTN3DS/loopshift` file remains as a per-install override.

TODO: verify the shift is universal by listening to a second looping
track (e.g., another stage or a boss room). If per-track shifts are ever
needed, the hook in `sound.c` can key on `g_CurrentXaConfigId`.
