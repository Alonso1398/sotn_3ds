# KNOWN ISSUE (parked): XA music loop point calibration

Status: **parked by user decision (2026-11-18)**. The current behavior is
good enough: music loops near the intended point, SFX and voices are
fully working. If loop issues resurface, this file is the complete resume
guide. Do not re-derive from scratch.

## Current state

- All audio fixes are in the tree (patches listed at the bottom).
- The auto-rewind loop target = game's configured loop address,
  **minus 256 sectors** (baked default in `libcd.c`
  `xa_loop_shift = -256`).
- `sdmc:/3ds/SOTN3DS/loopshift` (text file, one integer, sectors) overrides
  the default per install; read once at the first loop; the console
  prints `loopshift=N` when loaded.
- Stable build: `dist/SOTN3DSGPU.3dsx` (from the LoopFinal lineage).

## What we know (all hardware-verified)

1. `VSync(-1)` originally always returned 0 → the game's music loop
   timer never advanced → the game never issued its own loop command.
   Fixed with a real VBlank counter (`0011-vsync-clock.patch`).
2. The game's loop addresses include the 150-sector CD pregap while
   `CdPosToInt` strips it; targets need `-150` (proven by trace +
   `CdPosToInt` source).
3. `close_track_file()` cleared the loop target on every `CdlReadN`
   (including the one right after setting it) → the auto-rewind fell
   back to the stream start. Fixed: only `psyz_stop()` clears it.
4. Mode-2 tracks (voices/SFX, 506 entries) must NOT get a loop target
   from `config[id+1]` (wrong file/channel → reader livelock). The hook
   sets a target only for mode-1 music and invalidates otherwise; with
   no target the reader stops at region end instead of rewinding.
5. End-of-region detection: > 8 consecutive filter misses (one XA
   interleave cycle; max interleave = 8 channels).
6. Phase trace proved the seek lands on the exact configured sector
   (`xamatch first == target`), i.e. the address math is bit-exact.
7. By-ear calibration vs. the retail loop point: the perfect loop is
   **-256 sectors** relative to the configured address. Suspiciously
   round (0x100); cause unknown (see open questions).
8. CD ring enlarged to 372 ms (`0012-cd-ring-headroom.patch`) to absorb
   SD hiccups (music batch reads vs. game asset reads).

## Open questions if we tackle this again

- Is -256 universal across all looping tracks, or per-track? Only
  Dance of Gold (Alchemy Lab) was calibrated by ear. Test a second
  looping track with the file override set to `0` and listen.
- What is the -256 structurally? Hypotheses: (a) the mod's XA loop
  regions were authored 256 sectors after the musical loop point;
  (b) a 0x100 flag packed into a channel/addr field somewhere in the
  loop config path (`CdSoundCommand6`'s
  `config[+1].filter_channel_id + cd_addr` vs. what the retail drive
  actually did); (c) 256 sectors = 0x100 units of some other measure
  in the mod's build scripts (check
  `mods/sotn-ultimate/tools/*xa*` and the xa_music_config.yaml
  generator).
- The game's own loop command (xa6, mode-1 re-arm then mode-0 seek)
  still fires at presentation fps, not wall time: it re-seeks late
  (~1.8x) and occasionally restarts the loop section mid-way. Proper
  fix: wall-clock-based `VSync(-1)` (`osGetTime()` x 60) — also makes
  every other VSync-based game timing retail-exact. Implement in
  `3ds_gpu.c` `Psyz_VideoVSync(-1)`.
- Micro-stutters (rare): likely FS contention between the 150 KB music
  batches and game asset loads, or the 30% core-1 quota. Instrument
  with the audio-thread stall counter before touching.

## History (for context, all merged into 0010-xa-loop-point.patch)

- Region-length stop attempt (unk228 × 75/60 sectors): wrong semantics
  (PS1 streams through region ends); reverted.
- Auto-rewind to stream start: replays the intro (observed).
- Config-address target without -150: ~2 s late (observed "after the
  expected point").
- +64-sector scan threshold: ~0.85 s late (observed "half second late");
  now 8.
- -256 calibration: "perfect" per user on Dance of Gold.

## Patches (canonical)

- `patches/psyz/0005-xa-batched-reads.patch` (64-sector I/O batching)
- `patches/psyz/0007-spu-lock.patch` (SPU mixer/write synchronization)
- `patches/psyz/0008-spu-voice-release.patch` (one-shot voice slots)
- `patches/psyz/0009-xa-auto-rewind.patch` (loop safety net, folded into 0010)
- `patches/psyz/0010-xa-loop-point.patch` (loop target + calibration)
- `patches/psyz/0011-vsync-clock.patch` (real VBlank counter)
- `patches/psyz/0012-cd-ring-headroom.patch` (372 ms ring)
- `patches/sotn-ultimate/0029-xa-loop-point-hook.patch` (game-side hooks)

## New observation (2026-11-19): early restart after 2–3 loops

Loop **start** is correct (-256 calibration), but after a few passes the
music sometimes starts the next loop **before the current pass ends**.
This is a different symptom from the earlier "no loop / replay intro".

Likely causes (investigate in this order):

1. **End-of-region threshold (8 sectors) is too aggressive.** XA interleave
   can exceed 7 non-matching sectors in places (data gaps, channel
   patterns); the auto-rewind then fires mid-loop and jumps to the loop
   point early. Try 16/24, or gate on the game's loop target distance.
2. **Audio clock vs game clock drift.** Auto-rewind runs on audio
   consumption; the game's `xa6` loop command runs on VSync frames
   (present rate ~50 fps, not 60). Over 2–3 loops these clocks drift and
   either the auto-rewind or the game seek lands early. The long-term fix
   is wall-clock `VSync(-1)` (`osGetTime()*60`) or disabling auto-rewind
   for mode-1 tracks and trusting the game command once VSync is
   wall-clock based.
3. **Game `xa6` seek** itself may fire early relative to the stream; a
   trace with timestamps distinguishes it.

Diagnostic: build a loop trace printing `xarewind`/`xamatch`/`xa6` with
`osGetTime()` and a loop counter; compare expected loop duration vs
observed. Do not tune blindly; the start point is already exact.

## Micro-stutters after the 60 fps fix

The per-frame replay SD `fflush` was removed (major source of SD
contention), so micro-stutters are now rare. Remaining ones are likely
occasional FS/FCRAM contention or the XA batch read; document, don't
block. The early-loop-after-2-3-passes issue still stands (see above).
