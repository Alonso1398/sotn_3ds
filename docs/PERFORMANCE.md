# Performance findings

Last updated: 2026-11-19

## Current (stable GPU)

- **60 fps stable**, 60 Hz VBlank cap; **~120 fps uncapped** (2x headroom).
- Software fallback ~19 fps (CPU rasterizer; replay fix helps but does not
  reach 60).

## The decisive discovery

The PC replay feature was enabled by default on 3DS: `RecordFrame()`
`fwrite`s a pad+drift record and **`fflush`es the SD card every frame**.
That synchronous write cost ~17 ms/frame and kept the SD/FS bus busy
(moving dips, audio micro-stutters). Disabled by default on 3DS; explicit
replay/demo remains supported. Patch
`patches/sotn-ultimate/0030-disable-3ds-replay-recording.patch`.

## Renderer work that remains valuable

Even with replay fixed, the renderer optimization is what turns a
borderline 60 into stable 60 with headroom:

1. NONBLOCK CPU/GPU overlap + double-buffered vertices (static BufInfo)
   — earlier freezes were a per-frame `BufInfo_Add` bug.
2. Per-texture flush coalescing (C3D_TexFlush pushes whole 256 KB).
3. Dirty tile-range flush via GSPGPU_FlushDataCache.
4. Partial palette tile redecode; XA/CDDA batching; SPU lock/voice fixes.

## Historical

Measurements/diagnostics: `PERFORMANCE_60FPS_MEASUREMENTS.md`,
`C3D_60FPS_ARCHITECTURE_RESEARCH.md`, `C3D_GAMELOGIC_RESEARCH.md`,
`C3D_60FPS_RESEARCH.md`.
