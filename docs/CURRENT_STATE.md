# Current state — 2026-11-19 (night)

## Stable builds

- `dist/SOTN3DSGPU.3dsx` — **60 fps stable GPU build**.
  - Disabled the PC replay recorder on 3DS (it `fwrite`+`fflush`ed SD
    every frame: ~17 ms and continuous bus contention)
  - 60 Hz VBlank cap at present
  - NONBLOCK CPU/GPU overlap + double-buffered vertices (static BufInfo)
  - coalesced per-texture flush + dirty tile-range flush
  - partial palette tile redecode; per-frame budget instrumentation
  - all audio fixes (batching, SPU lock/voice release, XA loop -256,
    VSync clock, mode-2 guard, ring headroom)
  - HOME-close shutdown fix
- `dist/SOTN3DS.3dsx` — software renderer fallback (~19 fps), correct
  graphics. NOTE: the replay fix also helps it, but its CPU rasterizer
  remains the bottleneck; it is not expected to reach 60.

## Performance story (read `C3D_60FPS_ARCHITECTURE_RESEARCH.md`)

The 30 fps ceiling had two layers:

1. **Replay recorder**: `Replay_Init` defaulted to always-record; every
   frame wrote pad+drift to SD and `fflush`ed. That was ~17 ms/frame and
   kept the SD bus busy (explains moving dips + audio micro-stutters).
   Disabled on 3DS (explicit replay/demo still works).
2. **Serialized renderer**: fixed by NONBLOCK overlap + flush coalescing
   + dirty-range flush. With replay removed the build ran **120 fps
   uncapped**, proving the renderer work bought large headroom: the frame
   now comfortably fits 16.6 ms.

Optimizations were worth keeping: they turn a borderline 60 into a stable
60 with 2x headroom, and are prerequisites for stereoscopic 3D and the
bottom-screen map.

## Known issues

- **Rare micro-stutters remain** (likely SD/FS or FCRAM bus occasional
  contention; now that replay writes are gone, much rarer). Documented,
  not blocking.
- XA music loop: start point calibrated (-256); after 2–3 loops it can
  restart early at the correct loop start (clock/threshold; see
  `C3D_XA_LOOP_KNOWN_ISSUE.md`).
- HUD invisible direct boot (postponed); HUD 0x1F palette skip temporary.
- MP-recovery outline unimplemented; fractional 1.25 scale seams.
- `.cia` path broken; `.3dsx` is the dev path.

## Now unlocked / future

- **Stereoscopic 3D** is realistic: we have ~2x headroom at 60 fps
  (120 fps uncapped) and a single-pass C3D pipeline; need a second
  eye/projection pass or shifted geometry and a scene-depth strategy.
- Bottom-screen map: same C3D texture/VRAM path.
- Software renderer: replay fix improves it but CPU rasterizer still caps
  it below 60; not a route to 3D.
