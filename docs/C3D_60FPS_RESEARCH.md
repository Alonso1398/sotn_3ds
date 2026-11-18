# Research: the path to 60 fps — decode + audio contention

Written 2026-11-18 (research mode, no code changed).

## Measured matrix (hardware, latest builds)

| config | FPS |
|---|---|
| latest stable, audio ON | ~30 |
| latest stable, `noaudio` | ~30–34 |
| no-decode diagnostic, audio ON | ~30 in music rooms, high in no-music rooms |
| no-decode diagnostic, `noaudio` | **near 60** |

Conclusions:

1. **Decode is the main blocker** (stable+noaudio is still ~30; no-decode+noaudio is 60).
2. **Audio adds a full ~30 fps of load when music plays** (no-decode: high without music, ~30 with).
3. The two costs are roughly additive; both must be fixed for 60.

## Part 1: where decode time actually goes (hot path audit)

The perf stats measured `frame≈18 ms` present-side with `sync=0, draw=0` and
`dec≈2–3 ms/frame` while moving — but `no-decode` frees far more than that.
The gap means the cost is **not only `decode_texture_rect`**; the decode
pipeline has per-frame fixed costs even when little decodes:

### a. `mark_textures_dirty` runs on every VRAM write, scanning all entries

Every `LoadImage`/`ClearImage`/`MoveImage` (dozens per frame: player slots,
afterimage slots, border clears, palette ticks) iterates **all ~160 cache
entries** with rect-intersection tests and mask updates. With the page
metadata now large (`used_mask[4]`, `pending_tiles[16]` = 160 bytes/entry),
each scan touches ~25 KB of cache lines per write, dozens of times per frame.

### b. Player/afterimage `LoadImage` memcmp+memcpy every frame

Even when pose data is identical frame-to-frame (idle), the game re-issues
`LoadImage` for all 4 slots; each does row memcmp over the sprite (cheap-ish)
plus the entry scan in (a). 4 slots × N writes per frame.

### c. Palette ticks (always-on op 0x17)

`LoadClut` writes hit `hit_clut` → per-entry `used_mask` scan (256 indices ×
entries) unless gated. HUD page is gated by the 0x1F workaround; other pages
are not.

### Part 1 fixes (in order)

1. **Index the cache by (tpage, clut)** — hash map instead of linear scan;
   `mark_textures_dirty` intersects only entries whose page/CLUT rect is
   hit (a per-write rect test over a small candidate list, or a
   16×32-tilepage → entry bitmap index). Removes (a) almost entirely.
2. **Cache-compare per slot write**: in `C3D_LoadImage`, if the row memcmp
   shows no change, skip `mark_textures_dirty` entirely (currently `changed`
   gates dirty marking but the entry scan already ran — with (1) this becomes
   near-free).
3. **Skip identical palette writes**: `LoadClut` data already differs rarely;
   memcmp before touching VRAM (same pattern as `C3D_LoadImage`).
4. Only then: predecode stage/static pages at load time (removes first-use
   spikes, not steady state).

## Part 2: audio cost with music (~30 fps of load!)

The audio path with music:

- **Audio thread priority 0x2C (higher than main), affinity -2** — created in
  `3ds_audio.c` `threadCreate(AudioThread, NULL, 32*1024, 0x2C, -2, false)`.
  Affinity -2 = any core; **on core 0 it preempts the game thread**.
- `AudioThread` loops `Psyz_SpuPullSamples(1024 frames)` and sleeps only
  3 ms — at 44.1 kHz, 1024 frames = 23 ms of audio, so it wakes ~every 23 ms;
  but each pull also runs `spu_tick` per frame with a **CD ring refill
  (`Psyz_CdPullSamples` → SD `fread` of XA sectors)** under the recursive
  lock. SD reads of XA data on the audio thread while it can preempt the
  main thread = large, bursty stalls.
- The game's `DoCdCommand`/`libcd` paths also take `Psyz_AudioLock`
  (`libcd.c` ~20 call sites) — CD commands and audio pulls contend on one
  recursive lock.
- The mixer itself (24 voices + reverb at 44.1 kHz) is nontrivial but should
  be a few ms per 23 ms batch — the SD reads and scheduling are the likely
  main costs.

### Part 2 fixes (in order)

1. **Pin the audio thread to core 1 (the system/app core)** and/or **lower
   its priority below the game thread** (e.g. 0x2F–0x38). One-line change in
   `threadCreate`. Verify no underruns (log or listen).
   - Note: `APT_SetAppCpuTimeLimit` is required to use core 1 for app
     threads; without it the thread stays on core 0 competing with the game.
2. **Prebuffer XA/CD audio**: enlarge the CD ring and do refills in bigger,
   less frequent chunks (or refill on a lower-priority schedule), keeping SD
   `fread` off the critical mixing window.
3. **Reduce lock contention**: make CD ring fill lock-free (SPSC ring) so
   `Psyz_CdPullSamples` and `DoCdCommand` don't serialize with mixing.
4. If needed: mix at 32 kHz (SOTN's assets are 44.1 kHz ADPCM but voices are
   limited; may be inaudible) — last resort.

## Expected outcome

- Part 1 (cache indexing + compare-skips): removes the fixed per-write
  overhead; decode cost becomes proportional to actually-changed tiles
  (small). Stable+noaudio should approach no-decode levels (~50–60).
- Part 2 (audio thread pinning/priority): restores most of the ~30 fps
  music penalty; verify by comparing music ON/OFF after the change.
- Both together: 60 fps in most rooms is plausible; complex rooms may need
  the remaining item — game logic itself — assessed afterward.

## Test plan

1. Audio fix alone (priority/affinity one-liner) → measure music rooms.
2. Cache indexing → measure stable+noaudio vs no-decode gap.
3. Combined → measure all rooms; update `docs/PERFORMANCE.md`.

## Note on the earlier stable+noaudio ≈ 30–34

The old "stable" 3dsx predates the afterimage tile-mask fix (user's note).
The rebuilt latest stable measured ~30–34 with noaudio — still short of 60,
confirming decode fixed costs (Part 1) are real and independent of audio.
