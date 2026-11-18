# Research: XA music streaming fix design (2026-11-18)

Research-only pass; no code changed. Read after `SESSION_STATE_2026-11-18.md`
and `C3D_AUDIO_RESEARCH.md`.

## Evidence recap

- With music: `amix≈960–1212 ms/s`, `max≈450–472 ms` per pull, `calls=8–12`
  (need 43). Without music: `amix≈344 ms/s`, `max=8 ms`, `calls=43–44`.
- `nostream` (suppress CD reads only) → near 60 fps, SFX fine.
- Main thread never blocks on the audio lock during gameplay (`alock=0`).
- One 1024-frame pull taking 450 ms cannot be voice mixing or ADPCM decode
  (~1 sector = 4032 frames = 106 ms of audio per decode, integer math).
  The only blocking syscall inside `xa_pull_samples` is `fread`.

## Root cause chain

1. `xa_read_and_decode_sector()` (libcd.c) does **one `fread(2352)` per
   sector**, synchronously, inside `xa_pull_samples`, which holds the audio
   lock for the whole pull.
2. XA sectors are **interleaved by (file, channel)**: SOTN XA files carry up
   to 8 channels (channel ids 0–7 in `xa_music_config.h`); the filter
   (`CdlModeSF` + `CdlSetfilter`) means the reader must consume and skip all
   interleaved sectors of other channels. Matched-sector rate is fixed
   (9.375/s stereo), but total `fread` rate is 2–8× that, plus data-sector
   skips: realistic **20–150 small reads/second**.
3. On 3DS, each small `fread` is a synchronous `FSUSER_ReadFile` service
   round-trip; 2352 bytes is not 512-aligned (spans 5–6 SD sectors, RMW
   path in the FS). Small unaligned reads cost **~1–10 ms each** on SD.
   20–150 reads/s × several ms ≈ the measured 600–900 ms/s of stall.
4. Extra pathology: **PsyZ never uses the region length** (`unk228`).
   The XA stream reads sequentially until the end of Track 1, skipping
   everything that doesn't match. After the BGM's region ends, the reader
   keeps scanning the rest of the disc image sector-by-sector until EOF
   (that's when `CdlDataEnd` fires). SOTN normally re-issues Setloc/ReadN
   for its loop, but any period where the game doesn't re-seek means the
   audio thread is grinding through the whole disc — worst case for both
   I/O calls and memory bus.

## SOTN XA disc layout (from `src/dra/gen/us/xa_music_config.h`)

Each `XaMusicConfig`:
- `cd_addr` — absolute sector where this BGM's region starts
- `unk228` — region length in sectors (values 0x0580–0x3569)
- `filter_file` (1–6), `filter_channel_id` (0–7 + file*0x100 in id form)
- entries come in **pairs** (same file/channel, two address ranges):
  intro part then loop part (SOTN BGM = 2 XA regions per track)
- `unk230` — playback mode (loop flag seen 0/1/2)

Region sizes: 0x0580 = 1408 sectors (3.3 MB) … 0x3569 = 13,673 sectors
(32 MB, interleaved). Matched-channel PCM for a typical 3-min loop ≈
9.375 sectors/s × 180 s × 4032 frames = 680k frames ≈ 15.5 MB decoded
(44.1 kHz stereo s16 ≈ 172 KB/s).

## 3DS architecture constraints (relevant facts)

- No L2 cache on the ARM11 MPCore; memory-bus contention between cores is
  real but our data volumes are small (≤ 200 KB/s) — not the main issue.
- `fread` → devoptab → `FSUSER_ReadFile`: one synchronous service call per
  `fread`, small unaligned reads are the worst case. Large sequential reads
  reach multiple MB/s.
- The FS sysmodule serves all processes; a thread issuing ~100 small
  reads/s keeps the FS busy and can slow **any** other file I/O in the
  process (our ISO asset reads at room transitions / pending gfx loads).
- **Core-1 quota discovery**: `APT_SetAppCpuTimeLimit(30)` gives app
  threads at most 30% of core 1. The *healthy* mixer alone needs 344 ms/s
  (≈34%). So even without music the audio thread is over quota → the
  chopped audio. With music it needs >130%. **We must raise the limit**
  (e.g. 80) regardless of the I/O fix.

## Why does the *game* thread drop to ~30 fps? (open, but bounded)

The game thread doesn't block on the audio lock. Candidates, in order:

1. FS service contention: the game does read the disc during play
   (LoadPendingGfx during movement, room transitions); with the FS busy
   servicing ~100 tiny audio reads/s, those reads stall.
2. If the stream is past the BGM region (see root cause 4), the audio
   thread scans megabytes/second through RAM buffers — memory bus + cache
   pressure on a cache-less MPCore.
3. `CdlDataEnd` callback (SOTN code) fires from the audio thread — only
   at EOF, not steady state.

The fix below removes 1 and 2 by construction; a follow-up measurement
(see test plan) can confirm.

## Fix design (phased, recommended order)

### Phase 1 — batched sector reads (small, safe, big win)

Replace the per-sector `fread` with a **64-sector read buffer**
(64 × 2352 = 150 KB static):

- `xa_read_and_decode_sector()` refills the batch buffer with one
  `fread` of 150 KB when exhausted and scans sectors **in RAM**
  (submode/filter checks are trivial pointer work).
- Same treatment for CDDA: `BUFFER_SECTORS` 8 → 64 (`cd_buf` becomes
  static 150 KB instead of a 18 KB static; check bss/heap fit — it's
  currently a static array so growth is fine).
- Keep everything inside the existing audio lock (uncontended).
- Result: FS calls drop by up to 64×: one 150 KB read every ~0.85 s
  (75 sectors/s at interleave 8) at ~2–5 MB/s = 30–75 ms of stall per
  second, amortized. Expected: music rooms back near 60 with no-decode.

### Phase 2 — region-aware EOF (correctness + removes pathological scan)

- Track remaining sectors from `XA_CONFIG`: when the game issues
  `CdlReadN`,PsyZ knows start (CD_pos) but not length. The game-side
  config has `unk228`. Options:
  a. (preferred, PsyZ-only) fire `CdlDataEnd` when the reader crosses into
     sectors where no match occurs for a full batch **and** playback has
     consumed more than a threshold — hacky.
  b. (clean) expose region length from the game side: `sound.c` already
     knows the config; when PsyZ lacks length, fall back to EOF. Since we
     own both sides, add a tiny `Psyz_CdSetRegionLength(sectors)` hook
     called from `CdSoundCommand5/6` (guarded by `#ifdef SOTN3DS` or a
     runtime hook). This makes loop re-seeks exact and stops the
     end-of-region disc scan.

### Phase 3 — raise core-1 quota

- `APT_SetAppCpuTimeLimit(80)` in `game_main.c` (was 30). The mixer needs
  34%+; with Phase 1 the total audio thread need should be ~40–50%.

### Phase 4 (only if needed) — reader thread / prefetch ring

- SPSC raw-sector ring (~2 s ≈ 350–800 KB) filled by a low-priority
  reader thread; `xa_pull_samples` never blocks on FS. Guards against SD
  hiccups during room transitions. Only if Phase 1+3 don't reach 60.

### Rejected / deferred alternatives

- **Preloading whole BGM region into RAM**: 3–32 MB per region, seconds of
  load at music start; heap already carries a 40 MB worst-case texture
  budget. Revisit only if streaming still stalls.
- **Builder-side music extraction** (decode XA → PCM files at install
  time): clean I/O but ~0.7–1.4 GB as raw PCM, needs a codec for less,
  and duplicates the user's disc data. Only as a last resort.
- **32 kHz mixing / mixer optimization**: the mixer is 344 ms/s healthy;
  not the bottleneck. Don't touch.

## Test plan (per phase)

1. Phase 1 build (decode ON, normal music): music should stop being
   chopped; measure `amix` (expect < 500 ms/s, max < 60 ms) and fps.
2. Phase 1 + no-decode: music room fps — target near 60. This validates
   the whole audio story the same way `nostream` did.
3. Phase 1 + stable decode: overall fps (expect ≥ 34, the decode ceiling).
4. Phase 2: verify BGM loops correctly (loop point re-seek) and
   `CdlDataEnd` timing in the long-CD-audio rooms.
5. Phase 3: confirm audio not chopped at 60 fps.
6. Instrumentation debt: `cdio` line never appeared on hardware — verify
   the printf path (libcd.c IS compiled with `__3DS__` via the common
   PSYZ_SOURCES; check console line width/scrolling before assuming the
   code is wrong).

## Risks / regressions to avoid

- Do not change `xa_pull_samples`' lock discipline (it protects `track_file`
  shared with the main thread's `CdRead`/`read_raw_sector`).
- Do not change decode timing semantics (decode-on-use texture lesson).
- Batch buffer must be static, not heap (heap pressure: MAX_TEX worst case).
- Keep `hermite4` as is for now (float on VFP is fine; sub-ms per pull).
- After Phase 2, CDDA and XA paths must both still honor `CdlSetloc`
  seeks (drop buffer, re-seek — a batched buffer makes seeks slightly
  less frequent; make sure `open_track_at_cd_pos` invalidates it).

## Recommended sequence

Phase 1 + Phase 3 together (both trivial), measure; then Phase 2
correctness; Phase 4 only if measurement demands it. Estimated: Phase 1 is
a ~40-line change in `libcd.c` (+ patch `patches/psyz/0005-xa-batched-reads.patch`).

## Implementation result (2026-11-18)

Phase 1 (64-sector XA/CDDA batches) + Phase 3 (`APT_SetAppCpuTimeLimit`)
implemented.

**Important correction from hardware testing:** `APT_SetAppCpuTimeLimit(80)`
is rejected/ineffective on this setup and silently leaves the audio thread on
core 0, which caps the *entire* game at ~30 fps (even in rooms with no music).
**30 is the safe stock value.** Do not raise it without verifying success.

Measured with **batched reads + quota 30 + decode frozen**:

- near 60 fps
- music smooth, no chopping
- SFX working

So batching removed the XA stall; the core-1 quota only needs to remain at
30. With normal decode the ceiling is now the texture-decode cost (~34), and
the next performance task is the texture-cache indexing work in
`docs/C3D_60FPS_RESEARCH.md` Part 1.

Implementation:

- `patches/psyz/0005-xa-batched-reads.patch` — 64-sector static batch buffer
  for XA, CDDA buffer 8→64 sectors (150 KB each), scan/filter in RAM.
- `port/3ds/source/game_main.c` — `APT_SetAppCpuTimeLimit(30)` before audio
  init.
- Test artifacts: `SOTN3DSGPUAudioBatchApt30NoDecode.3dsx` (~60), and
  `SOTN3DSGPUAudioBatchApt30.3dsx` (normal decode).
