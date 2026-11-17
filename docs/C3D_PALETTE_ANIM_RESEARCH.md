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
also append to `sdmc:/3ds/sotn/stats.log` once per second
(`fps, full, part, misses, texels_decoded`), so results can be read exactly
from the SD card after a session.

## References

- DuckStation texture cache: palette-hash gating + usage bounding boxes — the
  same "don't redecode what didn't change / isn't used" principle.
- PICA200 has no paletted-texture support in citro3d, so the mask approach is
  the practical equivalent on this GPU.
