# Research: the architecture path to 60 fps (2026-11-18, deep pass)

Research-only; no code changed. Builds on
`PERFORMANCE_60FPS_MEASUREMENTS.md` (the matrix) and
`C3D_60FPS_RESEARCH.md` (older model, now partly superseded).

## Verified facts from this session

1. The measured budget (Alchemy Lab, all fixes in):
   - decode+audio: loop 34 ms = **~20 ms CPU** (game logic + prim build +
     VRAM writes) + **~13 ms present**, of which `sync` = 12.6 ms waiting
     in `C3D_FrameBegin(SYNCDRAW)`.
   - no-decode+audio: loop 23 ms; no-decode+noaudio: loop 18.5 ms.
   - `dec` timer ~0: pixel decoding is NOT the cost anymore.
2. Renderer architecture (verified in source + citro3d headers):
   - ONE shared linear `vertices` buffer + ONE command list per frame.
   - `C3D_FrameBegin(C3D_FRAME_SYNCDRAW)` = full CPU/GPU serialization:
     the CPU waits ~12.6 ms for the GPU to finish the *previous* frame
     before building this one. CPU and GPU never overlap.
   - Textures are `C3D_TexInit` = **linear heap (FCRAM)**, not VRAM.
     PICA200 has no L2; per-pixel texture fetches from FCRAM are slow.
     Every frame's tile updates + `C3D_TexFlush` (TEXFLUSH GPU cmd, cheap)
     still force re-fetch of changed textures from FCRAM each frame.
   - `C3D_FRAME_NONBLOCK` exists (`renderqueue.h`), as do
     `C3D_TexInitVRAM` and `C3D_SyncDisplayTransfer/TextureCopy`.
   - A custom vertex shader already exists (`vshader.v.pica`); adding a
     fragment shader (`shaderProgramSetFsh`) is standard citro3d.

## Why we are at 30

loop = CPU(20) + GPU(13) serialized, because SYNCDRAW waits for the GPU
before the CPU builds the next frame. Neither side is individually over
the 16.6 ms budget: CPU ~20 (borderline), GPU ~13 (fine). The 30 fps is
**serialization overhead**, not raw capability. This also finally
explains the old "no-decode ≈ 60": decoding raises GPU time via texture
upload/cache invalidation, and SYNCDRAW bills the GPU time to the frame.

## Strategy ladder (in order of implementation)

### A. Overlap CPU and GPU: NONBLOCK + N-buffered vertices (big win, low risk)

- Switch `Sotn3dsGpuPresent` to `C3D_FrameBegin(C3D_FRAME_NONBLOCK)` (and
  handle `false` by C3D_FrameSync + retry, per citro3d contract).
- Replace the single `vertices` buffer with 2 (or 3) rotating linear
  buffers, one per in-flight frame; `C3D_SetBufInfo` bound per frame.
- Expected: loop = max(CPU, GPU) instead of CPU + GPU → ~20 ms →
  **45–50 fps** with audio and decoding on, before any other change.
- Risk: texture data races. The CPU decodes frame N+1's tiles into
  textures the GPU may still be sampling for frame N → one-frame tearing
  on palette-animated sprites. Options, pick during implementation:
  1. Accept it (PS1-era animated sprites tearing for one frame is
     visually minor; test on hardware).
  2. Double-buffer only the hot textures' *staging* memory (the decoded
     tile staging, not the texture object) — needs an extra copy of the
     tile rows (cheap: only dirty tiles).
  3. A C3D fence/FrameSync before overwriting a texture still in use —
     reintroduces partial serialization; keep as fallback.
- Note: `DSP_FlushDataCache(vertices, ...)` per frame must move to the
  per-frame buffer; command list building already goes through citro3d's
  ring.

### B. Move the hot texture set into VRAM (GPU time + bus pressure)

- `C3D_TexInitVRAM` + write via a linear staging page then
  `C3D_SyncTextureCopy`/`DisplayTransfer` (DMA, does not stall the CPU).
- VRAM = 6 MB; at 256 KB per texture that is 16-20 live pages — enough
  for a room's active set with LRU (evict to linear or re-DMA).
- Expected: GPU texture fetches stop hitting FCRAM; GPU time drops
  (sync wait shrinks); FCRAM bus pressure drops — **which also helps the
  audio mixer** (see C) and the main CPU.
- Caveat learned: earlier render-target experiments froze on hardware —
  plain VRAM *textures* are a different mechanism (no target attach);
  still, validate with a standalone test binary first (the tree already
  has c3d test targets to copy from).

### C. Audio residual ~4.5 ms/frame CPU-side (with decoding frozen)

Facts: mixer runs on core 1 (30% quota), 344 ms/s busy, NDSP buffers
4×23 ms. The remaining main-thread cost is likely **FCRAM bus
contention**: `spu_voice_step` reads ADPCM blocks from `spu.ram` (512 KB,
FCRAM) at 44.1 kHz × up to 24 voices — continuous random reads from
core 1, competing with the GPU texture fetches and main-thread traffic.
Options, in order:
1. Do B first (removes the GPU's FCRAM fetches; contention drops) and
   re-measure before touching the mixer.
2. Retry `APT_SetAppCpuTimeLimit` with intermediate values (50, 60):
   80 was rejected on this firmware, but the accepted range may be
   larger than 30. One-line test.
3. Reduce NDSP service round-trips: larger BUF_FRAMES (1024→2048) halves
   wavebuf submissions; audio latency grows to ~190 ms (SOTN does not
   need tighter).
4. Only if still short: mixer micro-optimizations (mono-voice detection,
   envelope step throttling).

### D. The endgame: single VRAM texture + fragment-shader CLUT lookup

The DuckStation/emulator model, adapted to PICA200 fixed-function limits
via a small fragment shader:
- Upload the **PS1 VRAM itself** (1024×512 RGB565, 1 MB, PICA supports
  RGB565 textures natively) ONCE per frame (or per dirty rows) to VRAM.
- Bind a second 256×1 RGBA8 "CLUT" texture, updated on LoadClut.
- Fragment shader: fetch the VRAM texel, extract the 4/8-bit index per
  the primitive's depth mode (passed as a uniform or attribute), fetch
  the palette, multiply by vertex color. Texture-window masks are a few
  ALU ops.
- This **eliminates the entire decode pipeline**: no per-(tpage,clut)
  cache, no tile decode, no RGBA8 expansion, no TEXFLUSH, ~zero CPU
  texture cost, one texture upload/frame.
- CPU budget becomes: game logic + prim parse + one 1 MB (or less) VRAM
  write + DMA. GPU: 2 fetches/pixel from VRAM (fast) — trivially within
  16.6 ms.
- It is the right foundation for the roadmap (bottom-screen map = second
  render of the same VRAM texture; stereoscopic 3D = same geometry,
  shifted).
- Cost: a rewrite of the textured path of `c3d_rasterizer.c` and a new
  fragment shader; validation of shader-based CLUT sampling on hardware
  FIRST (standalone test: RGB565 VRAM texture + fsh palette; the RGBA5551
  failure taught us to validate texture formats before building on
  them).
- Sequencing: D subsumes A's texture-race risk (there is no decoded
  cache to race) and B (the VRAM texture IS the texture). If A alone
  gets us to ~50 and B/C close the gap, D can be deferred; if we keep
  hitting contention walls, D is the definitive answer.

## What NOT to do (revalidated)

- Optimizing `mark_textures_dirty`'s entry scan: measured negligible
  (no-decode builds kept it and still gained 11 ms).
- Offscreen render-target approaches: frozen on hardware (documented).
- RGBA5551: purple image; validate formats via standalone tests.
- Raising APT quota to 80: rejected by firmware; 30 is the safe default.

## Recommended execution order

1. A (NONBLOCK + double-buffered vertices) — expect ~45–50 fps; measure.
2. C.2 quota retry + C.3 NDSP buffer size — one-liners, measure.
3. B (VRAM pool) — after validating VRAM textures with a standalone test.
4. Re-evaluate: if ≥55 and stable, polish; otherwise commit to D
   (shader CLUT model) as the final architecture.

## Hardware results and reinterpretation (2026-11-18 night)

### CORRECTION (2026-11-18 night bisect): NONBLOCK was NOT the cause

The freezes in NonBlock/NonBlock2/Audio60/Quota60/"stable" were all one
regression: `BufInfo_Add` re-executed every frame inside
`Sotn3dsGpuPresent` instead of once at init. That line placement was
introduced with the NONBLOCK commit and carried through every "revert".
With it fixed, the build is stable again (BisectCheck, hardware-verified
incl. HOME close).

Consequences:
- **NONBLOCK is un-convicted** — the 3 s of `sync=4.5 ms` overlap before
  the freeze was likely a REAL result. Retry with the fixed base.
- `APT_SetAppCpuTimeLimit(60)` and NDSP 2048 are also un-convicted (they
  were tested on the poisoned base); retry after NONBLOCK is settled.
  80's "capped at 30" observation was made on a healthy base and stands
  as rejected.
- Hardware-failure list now only holds: offscreen render targets,
  RGBA5551 (unvalidated), APT quota 80.

### Reinterpretation of the budget: the "sync" is VBlank pacing

With SYNCDRAW, GPU work and the display flip complete at the next
VBlank; a `C3D_FrameBegin(SYNCDRAW)` wait of 12.6 ms is mostly **waiting
for the vblank flip**, not raw GPU execution. The 30 fps loop of 34 ms is
CPU(~20 ms) > 16.6 ms — the frame misses its vblank and lands on the
next one (2-vblank frames). This reframes the whole plan:

- 60 fps requires **CPU ≤ 16.6 ms** (GPU 13 ms is already hidden by the
  vblank).
- Known CPU items: game logic ~15.5 ms (no-decode+noaudio loop 18.5
  includes ~3 ms present) and **audio contention +4.5 ms/frame**.
- Priority order becomes: (1) audio contention, (2) VRAM textures for
  GPU headroom (only needed at 60 to keep GPU < 16.6 — already true),
  (3) game-logic profiling for the final ms.

### Audio contention experiments (next)

1. `APT_SetAppCpuTimeLimit`: try 60 (80 was rejected; 30 accepted). The
   mixer needs ~34%; a higher quota may cut FCRAM/FS contention effects.
2. NDSP `BUF_FRAMES` 1024 → 2048: halves wakeups and wavebuf svc calls;
   latency ~186 ms, acceptable for SOTN.
3. Then re-measure the no-decode+audio loop: target ≤ 16.6 ms.

### Quota and NDSP experiments: both FAILED on hardware (2026-11-18)

- `APT_SetAppCpuTimeLimit(60)`: hard freeze, same signature as the
  NONBLOCK freezes. (Reinterpreted: the earlier "80 caps at 30 fps" was
  likely also a freeze-in-progress.) **30 is the only accepted value.**
- NDSP `BUF_FRAMES` 2048: hard freeze as well. **1024 is the ceiling.**
- Audio-side contention experiments are exhausted. The 4.5 ms/frame audio
  cost with the safe configuration stands.
- Remaining path to 60: profile and reduce the game-logic/main-loop CPU
  (~15.5 ms) and/or the FCRAM bus pressure via VRAM textures (B).

## BREAKTHROUGH (2026-11-19 morning): NONBLOCK overlap works

`SOTN3DSGPUNonBlock4.3dsx` (commit `e2fa4c9`):

- **40–45 fps in normal rooms, ~50 in the CD room**, no visual
  regressions, stable incl. HOME close.
- Working configuration: `C3D_FrameBegin(C3D_FRAME_NONBLOCK)` with a
  SYNCDRAW fallback; two rotating vertex buffers each with a **static,
  init-time `C3D_BufInfo`** (the per-frame `BufInfo_Add` placement was
  the earlier freeze, not NONBLOCK).
- Promoted to `dist/SOTN3DSGPU.3dsx` as the new stable.

Notes:
- The earlier NonBlock3 build was silently still SYNCDRAW (a failed
  text-replacement); never trust a silent edit — assert or verify.
- CPU/GPU overlap confirmed on hardware. The remaining gap to 60 is the
  CPU side (game logic ~15.5 ms + audio ~4.5 ms at 30-quota).

## Next levers (updated order)

1. Re-test `APT_SetAppCpuTimeLimit(60)` and NDSP 2048 on this clean base
   (both were only ever tested on the poisoned base): each may reclaim
   part of the audio's ~4.5 ms.
2. VRAM textures (step B) for GPU headroom + FCRAM bus relief.
3. Game-logic profiling for the last ms.
4. Long-term: shader-CLUT architecture (step D).

### Quota retry result (2026-11-19): 60 makes it WORSE

On the clean NONBLOCK base, quota 60 is accepted but **caps everything at
40 fps** (CD room fell from 50). Likely the audio thread gets more core-1
time and its FCRAM bus traffic (SPU RAM reads, 44.1 kHz x 24 voices)
contends harder with the main thread on the L2-less MPCore. **30 stays
the optimum**; do not retry higher values. Conclusion: the audio cost is
bus contention, not CPU starvation → the fix direction is VRAM textures
(reduce GPU FCRAM fetches) and/or moving SPU RAM access patterns.

## Results (2026-11-19): VRAM dead-end, flush coalescing works

### VRAM textures: FAILED (validated standalone)

`SOTN3DSVRAMTest2.3dsx` used citro3d's own VRAM path
(`C3D_TexLoadImage` → `C3D_SyncTextureCopy(..., flags=8)`):

- **9 ms per 256 KB upload** (DMA should be sub-ms) — far too slow for
  per-frame page updates.
- Image rendered all red: raw-copy layout does not match the tiled data
  our decoder produces (VRAM texture layout differs from the linear
  texture layout; `C3D_TexUpload` is not equivalent to the raw VRAM copy).
- Verdict: VRAM streaming of dynamic pages is **not viable** in this
  architecture. Only worth revisiting for never-changing pages or if we
  adopt a custom tiled-to-VRAM DMA path.

### Flush coalescing: BIG WIN

Key fact from citro3d source (`texture.c`): `C3D_TexFlush` calls
`GSPGPU_FlushDataCache(tex->data, C3D_TexCalcTotalSize(...))` — it
flushes the **entire 256 KB texture** every time, and it is a no-op for
VRAM textures. Our decoder flushed once per decode batch (many per frame).

Fix: decoder sets `t->needs_flush`, present flushes **each used texture at
most once per frame** before drawing.

Result (`SOTN3DSGPUFlushOnce.3dsx`):

- **48–50 fps** (from 40–45), ~50 in CD room, visually correct.
- `sync=0.0` in the budget line — GPU no longer the constraint.
- Some occasional dips remain (bus/FS contention).

Remaining gap to 60: CPU-side ~1–3 ms (48–50 fps = ~20 ms loop) plus the
audio bus-contention component. Next ideas: flush only the dirty tile
range instead of the full texture; reduce palette-tile decodes further;
profile game logic; audio bus remains the hard floor.

### Flush range result and final state for this session

`SOTN3DSGPUFlushRange.3dsx`: dirty tile-range flush (GSPGPU_FlushDataCache
over first..last changed 256-byte tile) instead of full-texture flush.

- Visually correct, ~49–50 fps idle; similar to full per-texture flush,
  but less cache traffic. Kept (no regression).
- Moving around still dips occasionally and recovers (~49–50). Likely the
  remaining audio/FCRAM bus contention and game-logic spikes; not a
  steady-state framerate problem.
- New stable: `dist/SOTN3DSGPU.3dsx` (FlushRange).

## FINAL RESULT (2026-11-19): replay recorder was the hidden cost

The phase profiler showed only ~3 ms in named game phases but `vs≈20 ms`
inside `VSync(0)` callbacks. `Replay_Init` defaulted to always-record;
`RecordFrame()` did `fwrite`+`fflush` to SD **every frame**. Disabling it
on 3DS produced **120 fps uncapped**; a `gspWaitForVBlank` cap yields
**stable 60**. The renderer work remains valuable: it provides ~2x
headroom at 60 and is the prerequisite for stereoscopic 3D / bottom map.
