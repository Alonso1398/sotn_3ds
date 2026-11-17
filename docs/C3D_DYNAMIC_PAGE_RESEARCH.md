# Research: dynamic texture pages, Alucard corruption, and decode performance

Written 2026-11-16 after studying the SOTN source (`build/upstream/src/dra`) and
external references on PS1 texture pipelines and texture caches. No renderer
code was changed for this document.

External references studied (understanding only, no code copied):

- jbreckmckye, "The PS1 GPU texture pipeline and how to emulate it" —
  texture pages, colour depths, CLUT layout in VRAM
- DuckStation texture-replacement/cache design (stenzek) — per-page dirty
  tracking, decode-on-use, bounding boxes
- citro3d source: `C3D_TexUpload` is a `memcpy` into linear texture memory;
  VRAM textures upload via `GX_TextureCopy`

## 1. How SOTN uses dynamic pages (from source)

`src/dra/4B758.c` `RenderEntities()` — the player path:

- there are **16 `PlayerDraw` slots** (`g_PlayerDraw[0x10]`), each with its own
  `rect0` in VRAM (table `D_800A21B8`) and its own `tpage`
  (`(rect0.x >> 6) + 0x10`)
- when a player/weapon/effect entity has `ANIM_FRAME_LOAD`, the game does,
  **every frame**:
  1. `LoadImage(&rect0, spriteData)` — writes the new animation frame's rows
     into that slot's page region (`rect0.w = w/4`, VRAM halfword units)
  2. `ClearImage(&rect1, ...)` — clears a 1-halfword-wide column to the right
     (`w=1`, `h = h+4`)
  3. `ClearImage(&rect2, ...)` — clears a 4-halfword-tall row below
     (`w = w+2`, `h=4`)
- `LoadPendingGfx()` (`src/dra/4AEA4.c`) can also stream decompressed sprite
  banks into pages during gameplay (up to 4 × 128×128 transfers per call)
- CLUTs live in fixed VRAM regions, e.g. `g_Vram.D_800ACD98 = {0x380, 0x180,
  0x10, 0x1}` (16×1 4bpp palette at row 0x180) and are rewritten by
  `src/dra/cd.c` (`StoreImage`/`LoadImage` on `D_800ACDB8`) when stages swap
  palettes

So per frame, several distinct VRAM regions legitimately change: the active
player-draw page(s), their border clears, and occasionally CLUTs. This is the
normal PS1 "textures are just VRAM" model.

## 2. Root cause found: dirty-rect coordinate space mismatch (HIGH CONFIDENCE)

**This is almost certainly the Alucard stale-parts bug.**

`mark_textures_dirty()` receives rectangles in **VRAM halfword coordinates**
(`RECT.x/.w` count 16-bit halfwords — the PS1 GPU image-transfer unit works in
halfwords). It then does:

```c
int x0 = CLAMP(rect->x - t->page_x, 0, 256);
```

and `decode_texture_rect()` treats `dx0/dx1` as **texel** coordinates, dividing
into 8×8 tiles.

But the two spaces only coincide for 16bpp pages. For **4bpp** pages (which
SOTN's tilemap and player sprites use):

- 1 VRAM halfword = **4 texels**
- a 256×256-texel 4bpp page occupies only **64 halfwords × 256 rows** of VRAM
- `page_x = (tpage & 0xf) * 64` is in halfwords, and `rect->x - page_x` is a
  halfword offset, not a texel offset

So every partial update writes tiles at `x/1` when it should write at `x*4`
(4bpp) or `x*2` (8bpp). The decoded tiles land in the wrong texel columns,
leaving the real dirty texels stale — exactly the "parts stuck / cropped
behind him" symptom. Full-page decode sidesteps the arithmetic, which is why
`SOTN3DSGPUFullDecode.3dsx` looked better.

**Fix:** store the page's depth when creating the cache entry
(`depth = (tpage >> 7) & 3`), convert dirty rects to texel space at
invalidation time (`x_texel = (rect->x - page_x) * scale`, with
`scale = 4/2/1`), keep the rect in texel units from then on. The Y axis needs
no scaling (rows are rows in all depths).

Also note `rect1`/`rect2` border clears are **1- and 4-halfword-wide** writes;
with correct scaling they become the 4/16-texel strips they really are.

## 3. Why full-decode builds are slow (measured)

`full=400, part=0` over a 60-frame diagnostic window ≈ **6–7 full page
decodes per frame**. Each full decode is 65 536 `sample_ps1()` calls plus a
256 KiB `C3D_TexUpload` (memcpy). That is ~400 k texel decodes per second of
game — comparable to software-rasterizing the whole screen, hence ~10 fps.

Where the 6–7/frame come from:

- the active player-draw page(s) legitimately dirty every frame (correct to
  fully or partially decode)
- with `hit_clut` unrestricted, `cd.c`'s palette `StoreImage`s (16×1, 1-row
  rects) intersect the 256-wide CLUT box of **every** cached texture → every
  page goes `dirty=2` → full decode. The `h <= 2` restriction was the right
  idea; the `NoInvalidate` test (full=400 anyway) suggests the remaining
  decodes are genuine page writes (player pages + `LoadPendingGfx`), not
  window/CLUT spam
- `updates > 2` (cumulative) was wrong because it never decayed — pages
  touched during stage load stayed on the expensive path forever

**Fix direction:** keep *per-frame* dirty detection, but make the partial path
correct (section 2). A player frame write of ~64×64 halfwords =
(256×64 texels) = 512 tiles = 32 768 texel decodes vs 65 536+upload for full.
Border clears are 4/16 texels wide — nearly free. Expected cost drops from
~400 k to ~40–60 k texel decodes per second.

## 4. Additional performance levers (from citro3d/emu research)

1. **Decode only dirty 8×8 tiles** (already implemented) — with correct
   texel-space rects this is the main win. Do not touch the rest of the
   texture.
2. **Skip `C3D_TexUpload` for partials** — we already write tiled data
   directly into `tex->data` (linear memory) and `DSP_FlushDataCache` it;
   `C3D_TexUpload` would memcpy the whole 256 KiB again. Keep direct writes.
3. **Hash-gated re-upload (DuckStation-style)** — optionally compare a cheap
   checksum of the dirty region before decoding; skip identical writes.
   `C3D_LoadImage` already skips identical VRAM writes (`3fbb921`), so the
   remaining dirty rects are real changes; low priority.
4. **CLUT changes**: if a palette `StoreImage` hits a page's CLUT, only that
   page needs re-decode of *its used texels*, not everything. Keying cache
   entries on `(tpage, clut)` already does this; keep CLUT-hit full decode
   only for genuinely palette-sized writes (`h <= 2`).
5. **Texture window**: we already no-op identical windows (`7c457a9`). If
   different-but-equivalent windows appear, compare the derived
   `twin_and/twin_or` masks instead of raw parameters.
6. **VRAM textures + `GX_TextureCopy`** uploads are faster than linear +
   memcpy, but our render-target experiments with VRAM textures froze; do not
   revisit without a new design.
7. **Batching**: primitives are already batched per texture (`cmds[]`), and the
   stress test showed draw-call overhead is not the bottleneck.

## 5. Open questions (Alucard "shaking" with full decode) — RESOLVED

> **Resolution (2026-11-17):** the shake is a one-frame texture-content skew,
> not a UV or draw-offset bug. The C3D path decodes at present time and draws
> frame N's primitives with frame N+1's page content. See
> `C3D_TEMPORAL_SKEW_RESEARCH.md` for the evidence and the decode-on-use fix.
> The hypotheses below are retained for history only.

With full decode the stale parts disappeared but the sprite *shakes / struggles
to find its center* during animations. Candidates, in order of plausibility:

1. **UV off-by-one from flipping**: we flip V at the vertices
   (`v = 1 - v/256`). The game's flipped-sprite paths use `uvLeft - 1`,
   `uvBottom - 1` etc. — the ±1 adjustments were tuned for inclusive PS1
   rasterization; after a V flip at 1/256 granularity they can land one row
   off, producing a 1-texel wobble that reads as "shaking". Test: flip the
   texture rows during decode (invert `sample_ps1`'s v) instead of at the
   vertices, keeping raw UVs.
2. **Draw-offset asymmetry**: `add_vertex` subtracts a fixed buffer origin;
   software adds `draw_offset` first. If `ofs` changes mid-animation
   (`DR_ENV` `DRAW_UNK_1000` path in `RenderPrimitives`, `src/dra/4DA70.c`
   patches env offsets), a static per-frame origin is wrong. The `PRIM_ENV`
   path exists specifically to move the draw offset for effects — we currently
   ignore it.
3. **`ANIM_FRAME_LOAD` two-step**: the page is rewritten *and* border-cleared
   in the same frame; if a decode happens between the two writes (it does
   not — decode is deferred to present), that would flash. Not currently
   implicated; revisit only if 1–2 fail.

## 6. Recommended implementation order

1. Fix dirty-rect depth scaling (section 2) — restores partial updates,
   expected to fix Alucard AND recover ~20+ fps.
2. Keep `h <= 2` CLUT gating and per-frame (not cumulative) full-decode
   fallback only until partial is proven correct; then remove the fallback.
3. Address the V-flip off-by-one (section 5.1) if shaking persists.
4. Then evaluate `PRIM_ENV` draw-offset support (section 5.2).
5. Re-baseline FPS and update `docs/PERFORMANCE.md`.

## 7. Build index (current test artifacts)

- `SOTN3DSGPUFullDecode.3dsx` — full decode always: correct-ish Alucard, ~10 fps
- `SOTN3DSGPUStats.3dsx` / `SOTN3DSGPUClutFix.3dsx` / `SOTN3DSGPUNoInvalidate.3dsx`
  — decode-path counters
- `SOTN3DSGPUPartialFlush.3dsx` — partial + `C3D_TexFlush`: corruption returned
  (confirms the coordinate bug, not a cache-visibility problem)
