# Research: music cost is NOT the main-thread audio lock

2026-11-18 (research mode). Follow-up to `docs/C3D_60FPS_RESEARCH.md`.

## New measurements

| config | result |
|---|---|
| audio thread pinned to core 1, priority 0x34, `no-decode` | music rooms still ~30 fps, CD room ~60 |
| `AudioLockStats` build, music room | `alock=0.0ms/s calls=2 blocked=2 max=8ms` — **only once at boot** |

Conclusion 1: **The game main thread does not call `Psyz_AudioLock` during
gameplay.** Lock contention with `xa_pull_samples`/`cdda_pull_samples` is not
the music FPS cost. (It may matter during CD commands, but that is not the
steady-state penalty.)

Conclusion 2: Pinning audio to core 1 + lowering priority did **not** recover
music-room FPS, so it is not preemption either. The remaining candidates:

1. **SD/I/O contention**: the audio thread `fread`s CDDA/XA music from the
   same SD card the game uses for ISO asset reads. Music starts → bursty SD
   reads → main-thread asset reads stall. CD room has no music → ~60.
2. **Mixer / memory bandwidth**: 24-voice SPU mix + resampling + reverb at
   44.1 kHz on core 1 could contend for shared memory/L2, but that seems too
   large for ~30 fps and does not explain the CD-room difference by itself.
3. Something in CD command handling during music playback (callback/polling).

## Diagnostic build

Two builds:

- `dist/SOTN3DSGPUAudioNoStream.3dsx` — **decode ON** (34 fps ceiling; only a
  sanity check, masks real gains).
- `dist/SOTN3DSGPUAudioNoStreamNoDecode.3dsx` — **decode frozen + audio core
  fix + `nostream`**, the meaningful test: only this can show an audio gain
  beyond the ~34 fps decode ceiling.

Both keep the audio thread and full SPU mixer running but, when
`sdmc:/3ds/SOTN3DS/nostream` exists, make `Psyz_CdPullSamples` return silence
without reading the track file. Music is silent, but all other audio/mixer
work continues.

Measured with the **no-decode combo** (`AudioNoStreamNoDecode`):

| `nostream` file | result |
|---|---|
| absent | ~30 fps (music streaming) |
| **present** | **~60 fps, SFX still audible** |

**Confirmed: the CDDA/XA music stream path is the entire music penalty.**
With reads suppressed, the mixer and SFX still run and FPS returns to ~60.
Extracted game files are irrelevant; the trace is the stream read/decode path.

## Remaining question: CPU decode vs SD I/O

`nostream` also removes XA/CDDA decoding, so it does not distinguish:

- **SD I/O stalls** (small XA sector reads contending with game ISO reads), vs
- **XA decode CPU** on the audio thread.

First stats run (decode frozen, music playing) measured:

```
gpu_fps=29..32
amix=946..1258ms/s  max=242..484ms  calls=9..12
```

`amix` is wall time inside `Psyz_SpuPullSamples` **per second** — the audio
thread is blocked/slow for essentially the whole second, and only completes
~12 of the ~43 buffers needed per second (hence chopped audio). This is not
normal mixer cost; it is dominated by the CD pull inside the mix. `cdio`
did not print because it was guarded by `SOTN3DS` (not defined for PsyZ);
the correct macro is `__3DS__`.

Updated diagnostic build `dist/SOTN3DSGPUAudioStatsNoDecode.3dsx` prints:

- `amix=%.1fms/s max=%llums calls=%u` — audio-thread time in
  `Psyz_SpuPullSamples`
- `cdio=%.1fKB/s reads=%llu pulls=%llu cdms=%llums max=%llums` — music
  bytes, `fread` count, and **time spent in `Psyz_CdPullSamples`**

This splits CD I/O/decode (`cdms`) from voice mixing (`amix - cdms`).

Interpretation:

| signal | meaning |
|---|---|
| `amix` near the ~33 ms/frame budget (hundreds of ms/s) | mixer/XA decode CPU is the cost |
| `amix` small (<30 ms/s) but `cdio` large or FPS low | SD I/O stall; batch/prebuffer |
| `cdio` enormous (many MB/s / thousands of reads) | XA scan bug: filter/channel mismatch causing the whole image to be scanned |

## If SD streaming is confirmed

Options, best first:

1. **Prebuffer the whole track** (CDDA/XA) into RAM before playback; the
   tracks are only a few MB and the New3DS has enough heap. Removes all
   music-time SD reads.
2. Double-buffer larger XA chunks and read them in fewer, larger `fread`s,
   at lower priority, so SD accesses do not interleave with asset reads.
3. Store music in a memory-mapped/contiguous file and read with large
   sequential chunks (extracted per-file layout does **not** help by itself).

## If mixer is confirmed

- Reduce reverb quality / voice count, mix at 32 kHz, or move mixing to
  smaller chunks with lock-free SPSC rings. Re-evaluate after SD test.

## Do not retry

- Extracting the game ISO into thousands of files: does not help; the single
  `.bin` is the best layout for sequential SD reads.


## Second stats run (2026-11-18, music room)

```
gpu_fps=13
amix=344.0ms/s max=8ms calls=43
gpu_fps=30
amix=352.0ms/s max=8ms calls=44
gpu_fps=27
amix=1000+ms/s max=458ms calls=9
gpu_fps=31
amix=566ms/s max=472ms calls=8
gpu_fps=30
amix=1212ms/s max=458ms calls=12
...
```

Two distinct phases:

- **healthy**: `amix≈344–352 ms/s`, `max 8 ms`, `calls 43–44` — all buffers
  complete; mixer is not the problem.
- **music**: `amix≈960–1212 ms/s`, `max≈450–472 ms`, `calls 8–12` — a single
  `Psyz_SpuPullSamples` call blocks for almost half a second; only a quarter
  of the required buffers are produced. This is a blocking I/O stall, not
  CPU mixing (mixing 1024 frames cannot take 450 ms).

`cdio` did not appear in the console capture even though the code should
print it; the stats build needs a follow-up to confirm libcd's `printf` is
actually linked/executed (possibly `__3DS__` guard or build-order issue).
However, the wall-clock max is already conclusive: the XA/CDDA pull blocks
on the SD read path.

## Research question for the next (research-only) pass

Design a fix that removes SD reads from the music hot path without breaking
PS1 CD/XA semantics:

1. Determine where SOTN XA music lives (Track 1 ISO files vs separate track),
   how `XA_CONFIG.cd_addr`/`filter_file` map to sectors, and typical track
   length in sectors/MB.
2. Decide between:
   - prebuffering a whole XA music stream into RAM on `CdlReadN` (need end
     detection and memory budget), or
   - a large read-ahead ring/batched sector reads (64–256 sectors) that
     keeps `xa_read_and_decode_sector` off the SD hot path,
     or
   - extracting only the XA/music assets to separate SD files and reading
     them with large sequential chunks (not full game extraction).
3. Account for seeking/looping/pausing (`CdlSetloc`, `CdlPause`,
   `CdlSeekL`, `CdlDataEnd`), and the 3DS heap budget.
4. Produce a code-level design in `docs/` before implementation; no source
   changes in research mode.
