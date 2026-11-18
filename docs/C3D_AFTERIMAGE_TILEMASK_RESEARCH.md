# Research: afterimage cost — the dirty-rect merge balloon, and the tile-mask fix

Written 2026-11-17 (research mode, no code changed). Follows
`C3D_AFTERIMAGE_RESEARCH.md`.

## Established facts (hardware-tested)

- Afterimages ON: ~20–24 fps while moving. Afterimages OFF (draw call skipped,
  `NoAfterimage`): ~30 fps. Afterimage page loads skipped but drawing kept
  (`NoAfterLoad`): ~30 fps with stale visuals.
- So the cost is **the per-frame page `LoadImage`/decode work**, not the six
  blended quads.
- **Pose caching did not help** (`AfterPoseCache`): the recorded poses change
  continuously while moving, so every frame still writes all three slots.
- Color passthrough (committed) fixed the black-ish afterimages; some
  previously invisible enemies became visible too — that change stays.

## The real multiplier: dirty-rect merging balloons to the whole page

All four `PlayerDraw` slots in play (player + 3 afterimage slots 1–3) share
**tpage 0x18** (`page_x = 0x200` halfwords, `page_y = 256`):

| slot | rect0 (VRAM) | page-local (halfwords) |
|---|---|---|
| player (0) | (0x201, 0x101) | x 1, y 1 |
| afterimage 1 | (0x221, 0x101) | x 33, y 1 |
| afterimage 2 | (0x231, 0x101) | x 49, y 1 |
| afterimage 3 | (0x201, 0x181) | x 1, y 129 |

Each slot write is small (a ~32×48-texel sprite ≈ 24 tiles). But our
`mark_textures_dirty` **merges all writes of the frame into one rectangle**:

- x range 1–0x41 halfwords → texels 4–256
- y range 1–~0x180 rows

The merged rect spans **almost the entire 256×256 page ≈ 1024 tiles**, and it
is decoded **per cache entry** (player + afterimage + palette variants of
tpage 0x18 — several entries share the page). Net effect: a handful of small
sprite writes becomes several *de-facto full page decodes every frame*.
That is the afterimage lag.

This also explains why the earlier palette/`NonEmptyTiles` tile experiments
disappointed: they were applied to the palette path (large tile sets) with
per-tile cache flushes. The regime here is different: **page-data writes touch
tiny, exactly-known tile sets**.

## The fix: pending tile masks for page-data writes (DuckStation-equivalent)

Replace rectangle merging with a **512-bit per-entry tile mask**:

1. `TexCache` gains `u64 pending_tiles[8]` (512 bits = 32×32 tiles) and a
   `tile_pending` flag. `dirty` keeps meaning: 0 clean / 1 pending tiles /
   2 full page.
2. `C3D_LoadImage` / `C3D_ClearImage` (page hits): convert the write rect to
   the tile range (already texel-scaled) and **OR those bits** into
   `pending_tiles` for every intersecting entry. No rect math, no merging.
3. `C3D_MoveImage` and texture-window changes: `dirty = 2` (full), clear the
   mask (rare, keeps correctness).
4. `decode_texture_rect`: when `tile_pending`, iterate the 512 bits, decode
   only set tiles with `decode_tile_fast`, write them tiled, then **one
   `C3D_TexFlush` per texture** (the per-tile `DSP_FlushDataCache` variant
   measurably regressed; do not repeat it).
5. Decode still happens **on use** (`get_texture`), preserving the temporal
   fix that removed the shake: all slot writes precede the frame's `DrawOTag`,
   so one decode per entry per frame with the union mask.

### Expected cost while moving

- per slot: sprite ≈ 24 tiles + 2 border clears ≈ 4 tiles → ~28 tiles
- 4 slots → ~110 tiles in the union mask
- × ~3–4 entries sharing tpage 0x18 → **~330 tile decodes ≈ 21k texels/frame**

versus today's ~4 × 1024 tiles ≈ 260k texels/frame. **~12× reduction**, which
matches the afterimage-OFF/ON gap. Expected FPS: at or near the 30 fps
baseline with afterimages fully correct.

## If tile masks alone are not enough (fallback ladder)

1. **Share index extraction across same-tpage entries**: entries differing
   only by CLUT re-extract the same indices per tile. Refactor
   `decode_tile_fast` into "extract indices once → map through each entry's
   CLUT". Halves the remaining per-entry cost.
2. **Second-core decode** (`APT_SetAppCpuTimeLimit`, documented in
   `C3D_VISUAL_PERF_RESEARCH.md`): producer/consumer of pending masks.
   Only if 1 is insufficient.
3. Half-rate afterimage updates (`LowAfterimage` build already exists) —
   visual compromise, last resort, configurable.

## Separate bug noted by the user (TODO, not this fix)

"MP full recovery shows a black silhouette with blue outline instead of a
blue outline": the game uses `entity->blendMode = BLEND_QUARTER` and
`poly->tpage += blendMode & BLEND_QUARTER` — **tpage bits 5–6 select the PS1
semi-transparency equation** (average / add / subtract / quarter-bright).
Our backend ignores those bits and uses one fixed src-alpha blend. The
outline effect likely needs the quarter/average blend equations implemented
per-tpage-bits, as software's `WritePixel` does with `abr`. Track as its own
correctness item after the perf work.

## Test plan

1. Implement pending tile masks (steps 1–5).
2. Stats build alongside: `part` should stay high but `dec_ms` should drop
   from ~5–7 ms to ~0.5–1 ms while moving with afterimages on.
3. Verify: afterimage poses correct (no staleness), colors correct, no
   background regressions, moving FPS ≈ afterimage-OFF baseline.
