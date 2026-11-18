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
`sdmc:/3ds/sotn/nostream` exists, make `Psyz_CdPullSamples` return silence
without reading the track file. Music is silent, but all other audio/mixer
work continues.

Test matrix with that build:

| `nostream` file | expected signal |
|---|---|
| absent | normal music, ~30 fps (baseline) |
| present | if ~60 → **SD streaming** is the cost; prebuffer music into RAM |
| present | if still ~30 → mixer/memory-bandwidth cost; optimize mixer |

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
