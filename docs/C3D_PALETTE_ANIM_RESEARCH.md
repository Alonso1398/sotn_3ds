# Research: palette animations are the residual full-decode cost

Written 2026-11-17 (research mode; no code changed). Follows
`C3D_TEMPORAL_SKEW_RESEARCH.md` — decode-on-use fixed the shake; the remaining
~20 fps and occasional hitches are the decode *volume*.

## Measurement honesty note

I cannot read the exact `gpu_fps/full/part` numbers from the photos in this
model. The analysis below is from source, and the fix should be verified with
transcribed counters (or an SD log line — proposed at the end).

## What the game does every frame: palette animation

`src/dra/4A538.c` (the palette op engine, driven from `UpdateCd` every frame):

- `func_800EAD0C()` registers palette ops 4–8 and **op 0x17 for Alucard in
  every stage except the prologue** — a palette animation is *always running*
- the op loop (`PAL_COPY`, `PAL_UNK_OP3` rotation, `PAL_UNK_OP2`,
  `PAL_GLOW_ANIM`) mutates `g_Clut[0]` RAM copies and sets `palettes[]` flags
- at the end, for every flagged palette:

```c
LoadClut(desc, clutX, i);   // clutX = 0x200 stage tileset
LoadClut(desc, clutX, i);   // clutX = 0x000 shared entity
LoadClut(desc, clutX, i);  // clutX = 0x100 stage-specific
```

`LoadClut` = a **16×1 (h=1) VRAM write** at rows 0xF0–0xFF. So every frame a
glow/rotation/candle/MP-bar/Alucard-cloak animation is active, the game writes
one or more 16-color palettes into VRAM.

## Why that is expensive in our renderer

Two costs per palette tick:

1. **CLUT hit → full page redecode.** `mark_textures_dirty`'s `h <= 2` gate
   routes these writes to the CLUT path, which sets `dirty = 2`. On next use
   the page does a **full 65 536-texel decode** because 16 palette entries
   changed. A 16-entry change should cost ~16 CLUT lookups, not 65 k texel
   decodes. With op 0x17 always active, that is a standing ~1–2 full decodes
   per frame even when idle — matching the observed gap to the 30 fps
   no-decode ceiling.
2. **Page-region overlap.** The palettes live at rows 0xF0–0xFF, which are
   *inside* the top-half texture pages (y-base 0), and `clutX = 0x200` is
   exactly tpage 8's page_x — the background tilemap pages. A palette write
   therefore ALSO intersects the page-data box of the tilemap entries,
   producing a 16-row partial redecode (≈128 tiles) per affected entry.

## Fix design: used-index tracking (cheap and precise)

During any decode we already extract the CLUT index per texel
(`decode_tile_fast`). Record, per cache entry:

- **Phase 1 — entry-level mask**: `u16 used_idx` (4bpp) / `u32 used_idx8[8]`
  (8bpp), OR-ed while decoding. In `C3D_LoadImage`, when a write overlaps an
  entry's CLUT, compute the *changed indices* (old vs new — the diff loop
  already exists). Then:
  - changed ∩ used == ∅ → **no invalidation at all** (most ticks for most
    pages; e.g. background pages don't use the MP-bar indices)
  - overlap → `dirty = 2` as today (correct, now rare)
- **Phase 2 — per-tile masks**: `u16 tile_idx[512]` per 4bpp entry (1 KiB),
  filled during decode. On CLUT change with overlap, mark only the tiles that
  use a changed index as dirty (tile-cluster granularity). A glow animation
  then costs a handful of tiles instead of 1024.

Phase 1 is small and should recover most of the gap; phase 2 refines it.

## Second finding: off-screen primitives trigger decodes

`C3D_PushPrim` calls `get_texture()` **before** the draw-area rejection in
`add_triangle`/`add_sprite`. Off-screen entities/tiles still decode their
pages on first reference. During camera scroll this creates avoidable decode
bursts (the "hitches while moving"). Fix: compute the primitive's bounds and
reject against the draw area *first*, then call `get_texture`.

## Recommended implementation order

1. Reorder `C3D_PushPrim` (area rejection before `get_texture`) — small,
   safe, removes scroll-time waste.
2. Phase 1 used-index masks with changed-index tracking in `C3D_LoadImage`.
3. Measure (see below). If full decodes remain > a few per second at idle,
   add Phase 2 tile masks.
4. Keep the 30 fps no-decode build as the ceiling reference.

## Measurement upgrade

Relying on photos for counters is error-prone. Proposal: make the stats line
also append to `sdmc:/3ds/SOTN3DS/stats.log` once per second
(`fps, full, part, misses, texels_decoded`), so results can be read exactly
from the SD card after a session.

## References

- DuckStation texture cache: palette-hash gating + usage bounding boxes — the
  same "don't redecode what didn't change / isn't used" principle.
- PICA200 has no paletted-texture support in citro3d, so the mask approach is
  the practical equivalent on this GPU.

---

## Update 2026-11-17 (evening): mechanism CONFIRMED with instrumented data

Measured (`dumps/stats3_2026-11-17_15-36-49.txt`, Stats3 build):

```
gpu_fps=25 full=16..21 part=132..138 dec_ms=124..142
f0..f3 = tpage 0x1f with cluts 0x3d8d / 0x3dc2 / 0x3d82 / 0x3d8d
```

- The full decodes are **one page: tpage 0x1F**, in 3–4 clut variants,
  ~16–21 times per second, idle or attacking alike.
- Decode time is ~5–6 ms per frame — the entire gap to the 30 fps no-decode
  ceiling.

### Identification

- tpage 0x1F = the **HUD page**: `src/dra/5F60C.c` `DrawHud()` sets
  `prim->tpage = 0x1F` for the HUD sprites; `src/dra/62DEC.c` uses it for the
  HP bar/numbers too. Page region: VRAM x 960–1023, y 256–511 (verified from
  tpage bits). `DrawHudSubweapon` even loads the subweapon icon there:
  `func_800EB4F8(..., 0x3C0, 0x120)` = exactly this region.
- The three clut keys decode to **the animated palette banks**:
  0x3d8d → (x 208, y 246), 0x3d82 → (x 32, y 246), 0x3dc2 → (x 32, y 247)
  — rows 0xF0–0xFF, the `g_ClutIds` palette-bank rows that `LoadClut`
  re-uploads every frame while palette ops run (Alucard's always-on op 0x17,
  the MP-bar blue shimmer the user can see, glow anims).
- So the chain is: **palette glow tick → `LoadClut` (16×1 write) →
  hit_clut → used-index mask says "indices used" (the MP bar texels DO use
  the animated entries — that's why they visibly shimmer) → dirty=2 → full
  65 536-texel redecode of page 0x1F, × 3–4 clut entries, every tick.**

The Phase-1 entry-level mask correctly refuses to *skip* here — the changed
entries really are used. The granularity is the problem: a 16-entry palette
change costs 4 × 1024 tiles instead of the handful of tiles that contain
MP-bar texels.

### User observation that corroborates

The user reports most HUD elements are **invisible even in the software
build** (only the full-MP blue shimmer shows; no partial MP, HP numbers, or
decoration). This means the HUD page is mostly **empty in VRAM** — the HUD
graphics bank is not being loaded by our direct-NZ0 debug boot. Two
consequences:

1. an empty page is all index-0 texels; only the loaded bits (MP bar region,
   subweapon icon) carry animated indices;
2. **HUD visibility is a separate correctness TODO** (which LoadGfxAsync /
   gfx bank supplies the HUD sprites, and why the debug boot skips it) —
   independent of performance.

### Phase 2 design: per-index tile maps (the fix to implement)

Replace "CLUT hit → full redecode" with tile-precise updates:

- `TexCache` gains, for 4bpp entries: `u64 idx_tiles[16][8]` — for each of
  the 16 palette indices, a 512-bit map of the page's 8×8 tiles that contain
  a texel of that index (1 KiB per entry; ~96 KiB total).
- `decode_tile_fast` already extracts the index per texel; while decoding it
  fills `idx_tiles[index][tile >> 6] |= 1ULL << (tile & 63)`. Full decodes
  rebuild the maps (clear first). 8bpp entries keep the Phase-1 behavior
  (full redecode on palette change) initially — 8bpp pages are rare in SOTN.
- `mark_textures_dirty` CLUT path: compute the changed indices for this entry
  (from `changed_cols` at `clut_x + index`); OR the `idx_tiles` of changed
  indices into a per-entry `u64 dirty_tiles[8]` and set a new dirty mode
  "tile-mask". If a page-data write arrives while tile-mask mode is pending,
  upgrade to full (rare, keeps correctness).
- `decode_texture_rect` gains a tile-mask mode: iterate the 512 bits and
  decode only set tiles (reuse `decode_tile_fast` + direct tiled writes,
  identical to the existing partial path).
- 16bpp entries never enter the CLUT path (guard on depth).

Expected effect: an MP-shimmer tick costs (tiles containing MP-bar texels)
× 64 texels per entry instead of 65 536 — roughly a 60–70× reduction of the
measured 5–6 ms/frame → FPS should approach the 28–30 ceiling. `full` should
collapse to ~0–2/s (new entries only).

### Also note for later

- `part=132–138/s` partial decodes are working as intended (cheap).
- The history-dependent slowdown (Alchemy Lab → CD room) stays a separate
  TODO; per-tile maps may shrink it too (fewer full sweeps).
