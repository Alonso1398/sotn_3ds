# Research: intermittent black-square afterimages (with pending tiles)

Written 2026-11-17 (research mode, no code changed). Follows
`C3D_AFTERIMAGE_TILEMASK_RESEARCH.md` — the pending-tile masks fixed the
afterimage lag (stable ~29–30 fps) but introduced an intermittent artifact:
"afterimages show the correct frame but some appear inside black squares,
every few frames".

## Ruled out (tested or verified in source)

- **Cache flushing**: per-tile `DSP_FlushDataCache` and single
  `C3D_TexFlush` both show the artifact → not a coherence issue.
- **Temporal ordering**: all slot `LoadImage`s happen during
  `RenderEntities`, before `DrawOTag` dispatches prims — decode-on-use sees
  the union of writes. Same guarantee as the shake fix.
- **Tile marking math**: page-local clamps verified; writes outside the page
  skip correctly; creation always full-decodes (`dirty=2` at creation).
- **Border clears**: `ClearImage` writes 0x0000, which decodes to
  alpha-0 (invisible), not black.

## Candidate 1 (STRONG): texture cache overflow returns entry 0

`get_texture()`:

```c
if (texture_count >= MAX_TEX) {
    return 0;   // <-- renders the prim with whatever entry 0 is
}
```

`MAX_TEX` is 160. When the cache is full and a NEW `(tpage, clut)` appears
(happens in bursts while moving/scrolling), the prim is rendered with
**entry 0's texture — a completely unrelated page**. Symptom: occasional
quads showing wrong content (dark/black garbage) — matching "every few frames
a black square", and matching the history-dependent cache growth the user
observed earlier. This bug predates the tile masks; the masks made it more
visible (or the user more watchful at 30 fps).

**Fix:** replace the `return 0` with proper handling:
- evict the least-recently-used entry (reuse its `C3D_Tex` object, reset
  `initialized/dirty=2`, set new tpage/clut, full decode on use), or
- at minimum, clamp to a dedicated "empty" fully-transparent texture and log
  an overflow counter so we can confirm the correlation.

**Discriminating test:** stats line gains `ovf=` (overflows/second). If
squares appear exactly when `ovf > 0`, this is confirmed.

## Candidate 2 (MEDIUM): ±1 edge sampling outside marked tiles

PS1 texture sampling is inclusive; the game's flipped-sprite paths use
`uvLeft - 1` / `uvBottom - 1` and quads sample up to one texel beyond the
`LoadImage` rect. With the old rect merge, neighboring tiles were
over-decoded; with exact tile marks they are not. Sampling a tile outside
the marked set shows stale/ghost content at sprite edges.

**Fix (cheap, always safe): dilate the pending mask by one tile** in each
direction at decode time — covers ±1 texel sampling. Cost: ≤ 3× the marked
tiles, still negligible vs the old full-page rect.

## Candidate 3 (WEAK, keep in mind): unimplemented PS1 blend equations

`BLEND_*` tpage bits 5–6 select average/add/subtract/quarter equations; we
use one fixed src-alpha blend. Dark STP texels can render darker than
software. This is the documented MP-outline bug hypothesis; it would make
afterimage SPRITES darker, not produce intermittent squares. Track
separately.

## Recommended implementation order

1. Overflow logging + LRU eviction (Candidate 1) — correctness fix worth
   having regardless; likely eliminates the squares.
2. Pending-mask dilation (Candidate 2) — one loop, removes edge ghosts.
3. Verify: squares gone, FPS still ~30, afterimage poses correct.
4. Only if squares persist: A/B toggle build (SELECT+key) switching tile-mask
   vs rect path to isolate.

## Note

The half-rate afterimage experiment result was never reported; it is
superseded by the tile-mask path and stays a config fallback only.
