# Research round 2: black-square afterimages (overflow ruled out)

Written 2026-11-17 (research mode, no code changed). Follows
`C3D_BLACK_SQUARE_RESEARCH.md`.

## Ruled out by the latest hardware run

- **Cache overflow**: `ovf=0` across sessions — Candidate 1 from round 1 is
  dead. LRU eviction never triggers; every prim gets a real (tpage, clut)
  entry.
- **Flush coherence** (both variants tested earlier).
- **Edge-sampling dilation** is in place and harmless (ring tiles beyond the
  quad's UV rect are never sampled).

## New prime suspect: `tex == -1` renders the white texture — dark squares

The only remaining path that renders a *solid dark rectangle* is a textured
prim whose `get_texture()` returned **-1**. That happens exactly when
`C3D_TexInit` fails (`printf("gpu: tex init failed tp=…")`, `t->used=0`,
`return -1`). At draw time `cmds[i].tex < 0` binds **`white_tex`**, which is
then modulated by the prim's vertex tint and drawn semi-transparent —
i.e. a **dark, semi-transparent square** wherever that prim is. With
afterimages that is precisely "a black square afterimage, some of them, every
few frames".

### Why `C3D_TexInit` can fail: linear memory exhaustion

- each cache entry allocates a **256 KiB linear (GPU-DMA-capable) texture**:
  `MAX_TEX 160 × 256 KiB = 40 MiB`
- the New 3DS **linear heap is on the order of 24–32 MiB** total, and it also
  hosts the 1.6 MiB vertex buffer, C3D targets, and audio buffers
- we were already near the ceiling at 96 entries (24 MiB) before MAX_TEX was
  raised to 160
- once the pool is exhausted, every newly encountered (tpage, clut) key
  fails → its prims draw as dark squares, and because the failed entry is
  marked `used = 0`, the same key keeps re-missing (one console line each,
  easy to miss among logs)

This also retroactively explains sporadic weirdness while moving (new pages
appear) and fits "not all of them" (only prims whose key is new).

## Discriminating evidence to collect (cheap)

1. **Check the console for `gpu: tex init failed tp=…` lines** when squares
   appear — one line per failure; likely present but overlooked.
2. **Photograph a frame while the black square is actually visible.** From
   the photo: is the square exactly sprite-shaped (quad-sized) or larger?
   Sprite-shaped confirms a prim drawn with `white_tex`.
3. Instrumentation build (recommended regardless):
   - add `texfail=` to the `gpu_fps` line
   - add `tex=` (current entry count) and `lin=` (`linearSpaceFree()>>20`
     MiB) to the same line
   - optionally tint `tex<0` prims bright green instead of white so the
     failure is unmistakable

## Fixes (if confirmed), in order of preference

1. **Bound memory before it fails**: before `C3D_TexInit`, check
   `linearSpaceFree() > RESERVE`; if low, evict LRU entries (already
   implemented) instead of allocating. Cap effective entries to whatever fits
   (~80–90) — correctness preserved, failures impossible.
2. **Halve entry size**: RGBA5551 (128 KiB/entry) — blocked on the earlier
   failed experiment; requires the static/dynamic comparison test against
   `tex3ds -f rgba5551` first (documented in
   `C3D_VISUAL_PERF_RESEARCH.md`).
3. **Shrink entries to their used region**: most (tpage, clut) usage is a
   small sprite rect, not 256×256 — allocate 128×128 or 64×128 textures
   keyed to a per-entry used bbox. Larger change; keep as fallback.

## If NOT confirmed (no texfail, square not sprite-shaped)

Remaining candidates are visual/blend semantics rather than memory:
- unimplemented PS1 blend equations (tpage bits 5–6) drawing STP texels
  darker than software — already the documented MP-outline hypothesis
- stale ring tiles at flipped-sprite UV borders — dilated already; would
  show as 1-texel edges, not squares

Then the next step is a decode-heatmap build (tint tiles decoded this frame)
to see exactly which tiles the square region comes from.
