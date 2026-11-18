# Research: music loop failure and SFX death after audio-core move (2026-11-18)

Research-only pass. Follows `C3D_XA_STREAM_RESEARCH.md`.

## Symptoms (hardware, region-boundary builds)

- `SOTN3DSGPUAudioRegion*`: music ends **prematurely**, does not loop.
  FPS stable. No stray voice lines.
- Both batch builds (region and non-region): after some gameplay, **SFX stop
  working** (e.g. sword swings), possibly right after hearing some sounds.

## Finding 1 — the region-end design was wrong (premature stop)

SOTN's BGM = two contiguous XA regions (intro `unk230=1`, loop `unk230=0`)
inside one XA file. On real hardware the drive **does not stop at region
ends** — it keeps reading sequentially; the *game's VSync timer*
(`D_8013AE90` vs `VSync(-1)-D_8013AEF4` in `CdSoundStartXaPlayback`) drives
looping by re-issuing `CdlSetloc`+`CdlReadN` (CdSoundCommand6).

My region-boundary patch stops the stream at `start + unk228*75/60` sectors,
which:

1. assumes a 75-sectors/s scan rate (stereo XA decodes 2016–4032 frames per
   sector depending on channel interleave; the real scan rate is
   9.375–150 sectors/s and not yet measured), and
2. breaks the intro→loop continuity the game relies on (intro region flows
   straight into the loop region on disc).

Also note the game registers **no** `CdlDataEnd` callback
(`CdReadyCallback(NULL)` everywhere in the game path), so nothing catches a
stream stop except the game timer, which by design fires *later* than my
boundary → silence, and the re-seek must come from the timer chain
(case 1 re-arms timer2 = loop length, then case 0 queues command 6 — a full
loop-length of silence before any retry if the stream died early).

## Finding 2 — CD_cbready is invoked from the audio thread

`xa_pull_samples`/`cdda_pull_samples` call `CD_cbready(CdlDataEnd, NULL)`
**from the audio thread**. During data loads the game registers
`CdReadyCallback(func_80107460)` (cd.c:1098) — a callback that itself does
`CdGetSector` and mutates `g_Cd` load state. An audio-thread call into that
callback runs concurrently with the main thread's CD state machine → state
corruption. This can kill both the sound-command queue (→ no music loop,
SFX command loss) and data loads. **The premature region end made this fire
where it never fired before.**

## Finding 3 — SPU writes are unsynchronized with the mixer (SFX death)

`psyz_spu.c`:
- Game thread: `Psyz_SpuWrite` (voice regs, key-on/key-off),
  `Psyz_SpuMemWrite`/`Psyz_SpuFifoWrite` (sample data into `spu.ram`).
- Audio thread (core 1, since the audio-core patch): `spu_tick` reads and
  **writes** the same structs (`spu.voice[v]`, `rxx->voice[v].volumex`,
  envelope state, key_off flags).
- **No lock anywhere in psyz_spu.c.** Before the audio-core move, both
  threads shared core 0, so races were rare; with true parallelism on
  core 1 they are constant. A lost key-on update (mixer clears/advances
  envelope state while the game arms the voice) makes voices never sound
  again — matching "after hearing some sounds, SFX stop working".

Also relevant: `Psyz_SpuPullSamples` → `Psyz_RcntAdd` — the audio thread
advances the VSync/root-counter accumulators, so game timers (music loop!)
advance in 1024-frame (23 ms) steps driven by audio pacing.

## Proposed fix design (implement in this order)

### A. Defer `CdlDataEnd` to the main thread (correctness, small)

- In `xa_pull_samples`/`cdda_pull_samples`, on end set a pending flag
  (`cd_data_end_pending`) instead of calling `CD_cbready`.
- Deliver it from `CD_cw`/`CD_sync`/`CD_ready` (the game polls these every
  frame via `DoCdCommand`), under the audio lock, on the main thread.

### B. Synchronize SPU writes vs mixer (SFX fix, medium)

- Add a dedicated `LightLock spu_lock` in `psyz_spu.c`.
- Game-thread entry points take it: `Psyz_SpuWrite`, `Psyz_SpuRead`,
  `Psyz_SpuMemWrite`, `Psyz_SpuFifoWrite`, `Psyz_SpuSetTransferAddr`.
- Mixer takes it per output frame in `Psyz_SpuPullSamples` (or per
  spu_tick) — held only ~µs at a time so game writes never block long.
- Lock order rule: audio thread takes audio lock → spu_lock; game thread
  never takes audio lock while holding spu_lock (verify libcd paths).
  `Psyz_SpuWrite` must not internally take the audio lock.

### C. Replace the region-end stop with end-of-file silence (loop fix)

- Revert the region-boundary stop (patch 0006) — it breaks intro→loop flow.
- Instead: while scanning, if **N consecutive sectors fail the filter**
  (e.g. 512 sectors ≈ 1.2 MB scanned with no match, well beyond any
  intra-file gap), treat as end-of-stream: stop reading, emit silence,
  set the deferred DataEnd pending flag (A). No scanning through other
  XA files/dialog channels, no FPS cost.
- The game timer then re-seeks for the loop as on real hardware.
- Optionally keep `Psyz_CdSetXaRegion` unused (or delete it) — the game
  timer already handles all looping.

### D. Measurement to close the scan-rate question (optional but cheap)

- Instrument the reader to print `scanned sectors/s` and `matched sectors/s`
  while music plays; confirms the 75/s assumption and validates C's
  threshold. (`cdio` never printed on hardware — re-check that printf path
  when adding this.)

## Regression notes

- Keep batching (0005) and audio-core move + `APT 30` — those are the
  verified 60-fps wins.
- Revert of 0006 also reverts `sound.c` hooks (0028) — keep the game-side
  patch file in sync with the tree.
- After B, verify no audio underruns (lock adds jitter to the mixer) and
  that SFX survive several minutes of combat.

## Test plan

1. A+B+ C build, normal decode: play 5+ minutes in a music room: music
   loops at the right points, no stray voices, SFX keep working, FPS stable.
2. Boss room transitions with data loads while music plays (exercises A's
   callback deferral + load state machine).
3. no-decode combo for FPS headroom verification.
