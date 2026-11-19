# Current state — 2026-11-19 (evening)

## Stable builds

- `dist/SOTN3DSGPU.3dsx` — **current stable GPU build**.
  - NONBLOCK CPU/GPU overlap + double-buffered vertices (static BufInfo)
  - coalesced per-texture flushes + dirty tile-range flush
  - partial palette tile redecode; per-frame budget instrumentation
  - all audio fixes (batching, SPU lock/voice release, XA loop -256,
    VSync clock, mode-2 guard, ring headroom)
  - HOME-close shutdown fix
  - **~49–50 fps idle; occasional recoverable dips while moving**
- `dist/SOTN3DS.3dsx` — software renderer fallback (~19 fps), correct
  graphics.

## Performance (see `PERFORMANCE_60FPS_MEASUREMENTS.md`,
`C3D_60FPS_ARCHITECTURE_RESEARCH.md`)

30 → ~50 fps this session:

1. NONBLOCK overlap: 30 → 40–45 (the earlier freeze was a misplaced
   per-frame `BufInfo_Add`, not NONBLOCK).
2. Flush coalescing (once per texture/frame): 45 → 48–50.
3. Dirty tile-range flush: no regression, less cache traffic.

Current budget: `sync≈0`; GPU no longer the constraint. Remaining:
audio/FCRAM bus contention (~4.5 ms/frame; quota 60 makes it worse) and
game-logic spikes while moving.

**Hardware-rejected (do not retry):**
- offscreen render targets (freeze)
- RGBA5551 textures (purple; unvalidated)
- APT quota 60/80 (crash / worse)
- NDSP 2048-frame buffers (freeze)
- VRAM per-frame texture streaming (9 ms/upload, wrong layout;
  `SOTN3DSVRAMTest2`)

## Audio

- Music, SFX, voices all functional.
- XA loops at the configured loop point, calibrated **-256 sectors**
  (override file `sdmc:/3ds/sotn/loopshift`).
- **Known issue:** after 2–3 loops the music sometimes restarts early
  (at the correct loop start) before the previous pass ends — see
  `C3D_XA_LOOP_KNOWN_ISSUE.md`. Likely the 8-sector end-of-region
  threshold / audio-vs-game-clock drift; diagnose with a rewind trace
  (count + timestamps) before changing.
- Rare micro-stutters (bus/FS contention), non-blocking.

## Other known issues (deferred)

- HUD invisible in direct boot (`C3D_HUD_BOOT_RESEARCH.md`); HUD 0x1F
  palette skip is temporary.
- MP-recovery outline: PS1 blend equations not implemented.
- Fractional ×1.25 horizontal scale causes tile seams; 1:1 option exists.
- `.cia` build not working; `.3dsx` is the dev path.
- Game logic spikes while moving cause the recoverable dips.

## Next work

1. Diagnose/verify the early music restart (trace rewind count/time;
   consider threshold or wall-clock VSync).
2. Reduce audio/FCRAM bus contention or profile game-logic spikes.
3. Long-term: shader-CLUT single-VRAM-texture renderer (step D) if 60 is
   still required after 1–2.
