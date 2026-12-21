# Research: tile seams and GPU renderer performance (round 2)

Written 2026-11-16, research mode only — no code changed. Companion to
`C3D_DYNAMIC_PAGE_RESEARCH.md` (dirty-rect depth scaling, Alucard corruption).

## Part A — the lines between background tiles

Observed: thin lines between tilemap tiles while the camera moves, "as if the
tiles were not moving uniformly". Some lines were red (pre-clear-fix), now
black. Static frames look correct.

### How the tilemap is drawn

`RenderTilemap` (`src/dra/4CE2C.c`) emits `SPRT_16` 16×16 sprites:

- every tile is an independent 4-vertex primitive; adjacent tiles **share
  edge coordinates exactly** (tile A right edge == tile B left edge)
- positions are integers in PS1 space; our vertex path scales 256→320
  horizontally (`px = 40 + sx * 320/256`, i.e. ×1.25) and 1:1 vertically
- UVs are page-relative `u = gfx[tile] << 4`, 16 texels wide per tile

### Ranked hypotheses

**H1 — texture bleed past the tile's UV rect (HIGH).**
`ps1_to_rgba8` maps texel `0x0000` to alpha 0, but non-zero neighboring texels
in the same page are opaque. With `GPU_CLAMP_TO_EDGE` and UVs that touch the
tile edge exactly, rasterization at pixel centers can sample the **first
texel of the adjacent tile** in the page — a 1-px line of foreign color that
changes as tiles scroll. This explains "not all lines are black": the line
color is whatever lives next to the tile in the page.
Discriminating test: inset UVs by half a texel
(`u0 + 0.5/256 … u1 - 0.5/256`) for `SPRT_16` only. If lines vanish → H1.
(The earlier `SOTN3DSGPUTileExpand` test expanded geometry *without* UV
adjustment, which samples *past* the tile rect — it made H1 worse, so its
failure is consistent with this hypothesis.)

**H2 — fractional ×1.25 horizontal scale jitter (MEDIUM-HIGH).**
`sx * 1.25` is fractional for `sx % 4 != 0`. Each tile quad is rasterized
independently; rounding at pixel centers can leave a sub-pixel gap on shared
edges for one frame, and adjacent tiles can appear to move at slightly
different speeds — matching "not moving uniformly".
Discriminating test: temporarily render 1:1 (256-wide centered, no ×1.25)
and scroll. If lines vanish → H2 contributes. Fix would be integer-snapped
positions or an exact-256 present path.

**H3 — PS1 inclusive vs GPU top-left fill rule (MEDIUM, partially ruled out).**
PS1 fills sprite edges inclusively; GPUs use a top-left exclusive rule. At
shared edges this alone should not gap (both quads compute the same edge), and
the geometry-expand test did not remove the lines — so this is likely not the
primary cause, but it combines with H2.

**H4 — semi-transparent tiles blending against cleared background (LOW).**
`RenderTilemap` sets `LAYER_SEMI_TRANS` layers semi-transparent. We clear the
top target every frame, so a 50 % blend hits black; software blends into
accumulated VRAM. Only matters for layers that are actually semi-transparent.

### Recommended order

Test H1 first (UV inset, `SPRT_16` only, one line of change), then H2
(1:1 mapping probe). Both are cheap discriminating experiments.

## Part B — GPU renderer performance research

Measured baseline: ~20–23 fps (Alchemy Lab) before the dynamic-page work;
~10 fps whenever full page decodes dominate (`full≈6–7/frame`).

### B1. Fix the dirty-rect depth scaling (prerequisite — see other doc)

Partial updates of only the touched 8×8 tiles are 10–15× cheaper than full
page decodes. Expected to restore ~20 fps **and** fix Alucard.

### B2. Optimize the decode inner loop (HIGH VALUE)

`sample_ps1()` recomputes page base, CLUT base, and depth per texel with
masking and division. For a dirty-tile decode we can hoist everything:

- `page_row = &vram[((tpage>>4&1)*256 + v) * 1024 + (tpage&0xf)*64]`
- `clut = &vram[clut_y*1024 + clut_x]`
- 4bpp inner loop becomes: load halfword, shift/mask nibble, CLUT lookup,
  pack — roughly 3 memory ops per texel instead of ~10 arithmetic ops plus
  the same loads. Expected 2–4× decode speedup.

Also, the full-decode path uses two 256 KiB static staging buffers and a
separate swizzle pass; it can write tiles directly (like the partial path),
halving memory traffic.

### B3. Use GPU_RGBA5551 instead of RGBA8 (BIG WIN, needs validation)

PICA200 supports `GPU_RGBA5551` (5-5-5-1) — **exactly the PS1 pixel format**
(5-5-5 + STP). Switching decoded pages from RGBA8 to RGBA5551:

- halves texture memory (256 KiB → 128 KiB per page) — more cache entries
  fit, less VRAM/linear pressure
- halves upload and sampling bandwidth
- decode becomes a near-raw CLUT lookup + single `u16` store (no
  `<<3` expansion, no 4-byte pack)
- the 1-bit alpha matches PS1 transparency semantics (texel 0 → alpha 0,
  STP bit → 1)

**Validation required first:** milestone-1 tiling tests were done for RGBA8.
The 8×8-block row-major + Morton ordering is pixel-based and should be
identical, but byte block sizes differ — run a `tex3ds -f rgba5551`
comparison (extend `c3d_compare_test.c`) before switching.

### B4. Decode only pages referenced by the current frame

`Sotn3dsGpuPresent` decodes **all** dirty pages, even ones no `cmds[]` entry
references this frame. Mark referenced texture ids while building commands
(and remember one frame of lookahead), then decode only those. Frees any
stale-but-unused dirty pages (background pages invalidated by a moving
camera rectangle that is off-screen, etc.).

### B5. Second-core decode thread

`APT_SetAppCpuTimeLimit` allows one extra application thread on the second
ARM11 core (the audio thread already lives there). Pipelining option:

- main thread: parse primitives, build `cmds`, record dirty pages
- worker thread: decode dirty tiles into textures (with `DSP_FlushDataCache`)
- requires care: the GPU may be sampling a texture while the worker rewrites
  it (same model as today's direct writes, just asynchronous) and a
  producer/consumer ring for dirty rects

This can hide nearly all decode cost once B1–B3 land. Sizeable change; do
after the correctness work.

### B6. Present-path options

- `C3D_FrameBegin(C3D_FRAME_SYNCDRAW)` stalls for the previous frame's GPU
  work every frame. `C3D_FRAME_NONBLOCK` + double-buffered vertex data would
  overlap CPU and GPU (small win, low risk).
- Vertex struct is 40 bytes (10 floats); could pack to fixed-point u16 — only
  if `v`/`c` counts show vertex copies matter (they currently do not).

### B7. Static-page predecoding at stage load

Stage background pages are written once during the CD load steps
(`Play_LoadStageChr`…). Decode them during those loading frames (where the
game is idle waiting on `g_IsUsingCd`) instead of on first draw. Removes the
first-frame hitch and some steady-state decodes.

### B8. External reference points

- ankushKun/sh23ds (Sega Saturn 2D fighter 3DS port, MIT) documents the same
  lessons we independently found: batch by texture, skip identical palette
  uploads, keep per-frame texture uploads minimal. Reference only.
- DuckStation's cache gates work on "page referenced by primitive this
  frame" + region hashes — matches B4 and the existing identical-write skip.

### Recommended implementation order

1. B1 depth-scaled partial updates (correctness + speed)
2. B2 hoisted decode loop
3. B3 RGBA5551 (after the format comparison test)
4. B4 referenced-only decode
5. Re-measure; only then consider B5 (threading) and B6/B7 polish

## Test-build index (this round)

- `SOTN3DSGPUTileExpand.3dsx` — geometry expand, UVs unchanged: lines
  persisted (consistent with H1, since expand increases past-rect sampling)

## RGBA5551 experiment result (failed)

`dist/SOTN3DSGPU5551.3dsx` produced an overall purple/wrong-color image.
The source was reverted and the stable RGBA8 build rebuilt.

Likely causes, in order:

1. the 16-bit PICA tiling/swizzle order is not the same pixel-index permutation
   used for RGBA8 (the u16 tiler must be validated against `tex3ds -f rgba5551`)
2. C3D's `GPU_RGBA5551` channel/alpha bit ordering differs from the raw PS1
   5-5-5 + STP packing
3. 1-bit alpha representation changes blending semantics

Do not retry 5551 without a static/dynamic comparison test analogous to
`SOTN3DSC2DCompare`/`SOTN3DSC3DCompare`, built for `tex3ds` rgba5551 output.
The current RGBA8 path remains the validated default.

## Tile seam result: fractional 256→320 scaling is the cause

Test `SOTN3DSGPU1to1.3dsx` (native 256-wide centered, no ×1.25) made the
moving vertical seams disappear. UV inset and geometry expansion did not.

So the seams are **not** texture bleed or raster fill rules; they come from
rasterizing independently-positioned tile quads at fractional horizontal
positions under the ×1.25 scale.

Options:

1. **Pixel-perfect 1:1** — 256-wide centered in the 320-wide area, black bars.
   Candidate: `SOTN3DSGPU1to1Center.3dsx` (with matching scissor). No seams.
2. Keep the 320-wide stretched image and accept occasional seams.
3. Future: integer-scaled modes (1×, maybe 2× with cropping) selectable in the
   config, with the current 1.25× as a compatibility option.

The user prefers the pixel-perfect look but wants the aspect/mode decision
deferred; do not make it the default until confirmed.

## Stereo 3D evidence for the seam cause (hardware observation, 2026-11-23)

The user noticed something that confirms the analysis above and is worth
recording: with stereoscopic 3D enabled, **the seams appear in one eye but not
the other**, and which ones show changes with the position of the 3D slider.

Why that matters: the stereo pass shifts the right eye's vertices by a
**fractional** amount per depth plane (`u_stereo`/CPU copies move each prim by
`depth * px`, rarely an integer number of screen pixels). A 1-pixel gap between
two tiles can only exist when the shared edge lands on a fractional position
and is rounded *apart*; moving the geometry by a non-integer amount changes
that rounding between the eyes. So:

- the seams are a **sub-pixel rounding** artefact of the ×1.25 horizontal
  scale, exactly as `SOTN3DSGPU1to1.3dsx` showed - not texture bleed, not a UV
  problem;
- each eye can land on a different rounding phase, which is why one eye is
  clean and the other shows the lines at the same instant, and why the slider
  (which scales the sub-pixel offset) changes which ones appear;
- in practice the two eyes *fuse* these away, so 3D mode can look cleaner than
  2D on the same content - a free, if accidental, benefit.

The corollary for a real fix is the same as before: remove the fractional
geometry phase. Options, cheapest first:

1. **Snap vertex positions** to the sub-pixel grid (`round(px * 2) / 2`, i.e.
   half-pixel) so neighbouring quads share an exact edge;
2. **expand each quad by half a pixel** on the right/bottom edge so the seam is
   covered by the neighbour's texel (a 1 px overlap; harmless for a 2D game);
3. keep the integer-scaled / 1:1 option described above.

Option 1 or 2 would fix seams *and* keep the current 320-wide look, so they are
the ones worth trying first when the aspect decision is revisited.

## Resolution (2026-12-20, stable 15e5c9d8e8d7)

Vertex snapping (half-pixel grid) made vertical seams persist and introduced
horizontal ones; a 0.5-texel UV inset removed seams but also dropped real tile
detail columns. The working fix is a **tiny 0.01-texel horizontal UV inset on
`SPRT_16` tilemap sprites only** (`u0 + 0.01 .. u1 - 0.01`, V untouched):
vertical lines between tiles are gone in both eyes at every 3D slider level and
player sub-tile position, with tile detail columns intact. The bottom-right
`1:1/FIT` debug toggle is now in stable. The same tiny UV inset was later
extended to textured `POLY_GT4` entity quads (stable `ee372dac7641`), fixing
the flickering vertical line beside Marble Gallery's glass candles. Hell
Garden (mod stage) still shows some per-tile 3D movement differences, logged
separately.
