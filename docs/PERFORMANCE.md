# Performance findings

Last updated: 2026-11-19

## Current (GPU/C3D stable)

- **~49–50 fps idle** in normal rooms, with occasional recoverable dips
  while moving; CD/no-music rooms similar or slightly better.
- Software fallback: ~19 fps.
- Frame budget line (`gpu_fps frame sync loop dec fulls tiles ld`) is in
  the stable build; `sync≈0` after the overlap + flush work.

## Milestones this session (30 → 50)

1. **Texture flush coalescing** — `C3D_TexFlush` flushes the whole 256 KB
   texture; decoder now marks dirty and present flushes each used texture
   at most once per frame. 45 → 48–50.
2. **Dirty tile-range flush** — flush only first..last changed 8×8 tile
   via `GSPGPU_FlushDataCache`; kept (no regression).
3. **NONBLOCK overlap** — CPU and GPU run in parallel with rotating
   vertex buffers / static BufInfos (the earlier freeze was a
   per-frame `BufInfo_Add` bug, not NONBLOCK). 30 → 40–45.
4. **Audio fixes** (previous pass): 64-sector XA/CDDA batching, SPU
   lock/voice release, mode-2 loop guard, VSync clock, 372 ms ring,
   APT 30 only.

## Historical / technique notes

- Earlier software-renderer profiling and C3D decode measurements are in
  `PERFORMANCE_60FPS_MEASUREMENTS.md`, `C3D_60FPS_RESEARCH.md`, and
  `C3D_60FPS_ARCHITECTURE_RESEARCH.md`.
- Failed approaches: VRAM streaming (9 ms/upload, wrong layout), APT
  quota 60/80, NDSP 2048, offscreen render targets, RGBA5551.
