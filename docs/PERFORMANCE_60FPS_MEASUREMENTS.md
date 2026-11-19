# 60 fps measurements (2026-11-18, evening)

Hardware: New 3DS. Builds: `SOTN3DSGPUBudget2*` (same renderer/audio
fixes; no-decode variant freezes page decoding after first use). Console
line: `gpu_fps frame sync loop dec fulls tiles ld`.

## Matrix (Alchemy Lab, idle/jumping, representative lines)

| config | fps | loop ms | frame ms | sync ms | dec | tiles/s | ld ms/s |
|---|---|---|---|---|---|---|---|
| **decode ON, audio ON** | **29–30** | **34** | **13–15** | **12–13.7** | 0 ms* | 3.7–4.3k | 18–30 |
| **no-decode, audio ON** | **41–45** | **22.4–26.6** | **5–6.6** | **4.4–6.9** | 0 | **0** | 16–29 |
| **no-decode, audio OFF** | **52–54** | **18.5–19.3** | **2–3.3** | **1.6–3.4** | 0 | **0** | 22–41 |

\* `dec` reads 0 ms because each per-frame decode is sub-millisecond at
`osGetTime()` granularity; the cost is nonetheless real (see below).

## Conclusions

1. **Texture decode/flush costs ~9–11 ms/frame**
   loop 34 → 23 ms when decoding is frozen (same audio on).
   It does **not** show in `dec` (CPU timer) but in **`sync`**
   (12–13 ms → 4–7 ms) and `frame` (13–15 → 5–6 ms): the work manifests
   as GPU-side texture upload/flush + `C3D_FrameBegin` wait, not CPU
   decode time. 3.7–4.3k tile decodes/s still force ~30 texture flushes/s
   (each `C3D_TexFlush` pushes the whole 256 KB texture).
2. **Audio costs ~4–5 ms/frame** even with decode frozen:
   loop 23 → 18.5 ms (audio ON → OFF), frame 5–6 → 2–3 ms.
   (Batching fixed the old 30 ms stall; this is the residual.)
3. Both are needed: no-decode+noaudio = 18.5 ms loop, i.e. still not 60
   (16.67 ms). ~2 ms remains before even the "everything off" build hits
   60; the rest is shared game logic.
4. No-decode at ~53 fps confirms the old ~60 result was the same build
   family; with audio it lands ~42 fps.

## Next research questions

1. **Why does decode cost GPU sync time?** `decode_texture_rect()` calls
   `C3D_TexFlush(&t->tex)` for every partial decode batch. Flushing the
   full 256×256 RGBA8 texture (256 KB) ~30×/s = ~7.7 MB/s to GPU + cache
   maintenance. Options: flush **once per texture per frame** (defer),
   only flush when the texture is actually bound, use smaller dirty
   regions / dedicated CLUT textures instead of full-page RGBA8, or
   double-buffer textures.
2. **Audio residual 4–5 ms/frame**: with batching + core1 30% quota. The
   audio thread still shares memory bandwidth / FS with the main thread.
   Measure audio-thread CPU vs main stalls under no-decode.
3. **Baseline 18.5 ms** with everything frozen: identify the remaining
   ~2 ms + game logic with a main-loop profile (VSync(0) to VSync(0)),
   perhaps encoder/callback overhead.
4. Note: `C3D_FrameBegin(SYNCDRAW)` wait is where GPU pacing appears;
   `sync` shrinking with decode frozen is the strongest signal that
   texture upload/flush work is the renderer's real 10 ms.

## Artifacts

- `dist/SOTN3DSGPUBudget2.3dsx` (decode ON, audio ON)
- `dist/SOTN3DSGPUBudget2NoDecode.3dsx` (no-decode)
- `dist/SOTN3DSGPUBudget.3dsx` (earlier CLUT-tile build)

## Final post-optimization result (2026-11-19)

After NONBLOCK CPU/GPU overlap + per-texture flush coalescing + dirty
tile-range flush:

- **~49–50 fps idle**, CD/no-music rooms similar.
- `sync≈0`; renderer/GPU no longer the steady-state constraint.
- Remaining: recoverable dips while moving (audio/FCRAM bus + game logic),
  ~1–3 ms CPU above the 16.6 ms budget.
- Audio with music costs ~4–5 ms/frame in the old measurements; quota 60
  makes it worse (bus contention), so it is not a simple scheduling knob.

## CPU/game-logic split (2026-11-19, ~50 fps stable + prim stats)

| config | loop | frame | sync | prim (CPU/s) | fps |
|---|---|---|---|---|---|
| idle, audio | 20.8–33.7 | 2.1–2.4 | 0 | 105–187 ms/s | 38–48 |
| moving, audio | 21–22 (spikes 32) | ~2 | 0 | 109–159 ms/s | 44–50 |
| idle, no audio | 19.1–21.7 | ~2 | 0 | 103–117 ms/s | 47–52 |

`prim` ≈ 2–3 ms/frame (24k calls/s ≈ 480/frame). Remaining
`loop − frame − prim` ≈ **15 ms/frame = game simulation/emulation**, the
dominant term. Audio costs ~2 ms/frame; present ~2 ms; to reach 60 from
19.2 ms (no audio) needs ~2.6 ms, so prim + audio are the practical targets.
Idle loop spikes to 33 ms cause the occasional fps dips.

Next experiment: one-entry fast path in `get_texture()` (most consecutive
primitives reuse the same tpage/CLUT) to cut the primitive-building cost.

## FINAL (2026-11-19): 60 fps stable, 120 uncapped

Root cause of the last 15–20 ms: the PC replay recorder wrote and
`fflush`ed a pad+drift record to SD **every frame** (`Replay_Init`
defaults to recording). Disabled on 3DS → **120 fps uncapped**; added a
60 Hz VBlank cap → **stable 60 fps**. Renderer work (NONBLOCK + flush
coalescing) provides the headroom that makes 60 comfortable.
