# Research: one-frame texture skew — the Alucard shake root cause

Written 2026-11-17 (research mode, no code changed). This supersedes the
"open questions" in `C3D_DYNAMIC_PAGE_RESEARCH.md` §5 (the V-flip off-by-one
and draw-offset hypotheses — both now considered secondary or wrong).

## The finding (HIGH CONFIDENCE)

**The C3D renderer samples the player's texture page one frame too late.**
Frame N's primitives are drawn using frame N+1's page content. Software never
does this, because it rasterizes at a different point in the pipeline.

This explains, with one mechanism:

- Alucard "shaking / struggling to find its center" during animations
  (persisted across every full-decode, partial-decode, flush, and window
  variant we tried — because all of them decode at present time)
- weapon sprites showing "parts stuck in him"
  (`w_053.c` etc. set `animCurFrame = PLAYER.animCurFrame + ANIM_FRAME_LOAD`,
  i.e. weapon prims deliberately reuse the page content the player entity
  just loaded — highly sensitive to content timing)
- the MP bar refill animation looking wrong/black while full-MP looks right
- why **only** the player page is affected: enemies/candles use static
  preloaded sheets (`spriteSheetIdx < 0x8000` path) whose content never
  changes per frame, so a one-frame skew is invisible for them

## Evidence: exact frame ordering in `src/dra/42398.c` MainGame

One loop iteration (frame N+1) executes, in order:

```c
RenderTilemap();
RenderEntities();      // <- LoadImage(&plDraw->rect0, new sprite) happens HERE
RenderPrimitives();
UpdateCd();
DrawSync(0);
VSync(...);            // <- PsyZ: Sotn3dsPresent -> Sotn3dsGpuPresent:
                       //    decode dirty textures + draw the queued vertex
                       //    buffer (which holds FRAME N's primitives)
LoadPendingGfx();      // <- more LoadTPage writes
ReadPads();
...
DrawOTag(g_CurrentOT); // <- queues frame N+1's primitives (C3D_PushPrim:
                       //    vertices only, no drawing, no decode)
```

So at `Sotn3dsGpuPresent` (frame N+1's VSync), the C3D backend:

1. decodes the player page **with frame N+1's sprite already in VRAM**, and
2. draws the vertex buffer queued during **frame N's** `DrawOTag`.

Frame N's quad → frame N+1's texels. During animation the pose changes every
frame, so the sprite content wobbles inside a geometrically-correct quad —
exactly the observed "shake".

## Why software is immune

`DrawOTag` → `MyDrawOTag` → `GPU_Enqueue` → (32-bit fast path)
`DispatchPackets` immediately → `Software_PushPrim` → `RasterSprite`/
`RasterTriangle` **write into VRAM at that instant**. Software rasterizes
during frame N's `DrawOTag`, after frame N's `LoadImage`s, before frame N+1
even begins. Content and geometry are always from the same frame.

(The software *display* is also a frame late — `Sotn3dsPresent` shows VRAM
rasterized by the previous `DrawOTag` — but that is a consistent whole-frame
delay, not a content/geometry mismatch.)

## The fix: decode-on-use (DuckStation-style)

Decode a page at the moment a primitive first references it after a write —
i.e., inside `get_texture()`, at `C3D_PushPrim` time. Then:

- content at queue time == content sampled by software at raster time (exact
  temporal equivalence)
- CLUT writes / texture-window changes mark entries `pending_full`; they
  redecode only when next used, with the twin masks current at that moment
- the present-time decode sweep is removed entirely

### Implementation sketch (`port/3ds/source/c3d_rasterizer.c`)

1. Add to `TexCache`: `int pending; int pending_full;` (+ reuse the merged
   rect fields for the pending rect).
2. `mark_textures_dirty()`: set `pending=1` and merge the (texel-scaled) rect;
   CLUT-sized hits and window changes set `pending_full=1` instead of
   `dirty=2`. Never decode here.
3. `get_texture()`: on hit, if `pending` → decode now
   (`pending_full || !initialized` → full; else the merged partial rect),
   clear the flags. On miss → create entry with `pending_full=1` and decode
   immediately (first-use full decode, one-time cost per entry).
4. `Sotn3dsGpuPresent()`: delete the decode loop. Entries that go unused keep
   their pending state and pay nothing until referenced again.
5. The `referenced` flag and its per-frame reset are no longer needed.

### Expected outcomes

- Shake gone (player page content finally frame-consistent)
- Weapon/afterimage sprites and the MP bar refill correct
- Performance: the measured present-time decode cost (~6–7 full page decodes
  per frame, `full=400/60frames`) disappears; steady-state work becomes the
  player page's small partial rect decoded once or twice per frame
  (~2–5k texels) — the no-decode diagnostic showed the ceiling is ~30 fps
- Periodic hitches reduced: full decodes only on genuinely new entries

## Residual/secondary notes

- The periodic hitch may also involve `C3D_TexInit` (256 KiB linear alloc) on
  cache misses during heavy scenes; watch after the decode-on-use change.
- 16-row palette-bank `StoreImage`s (`g_Vram.D_800ACDA8` = {0,0xF0,0x100,0x10})
  overlap background tpages 8–15 (rows 0xF0–0x100) and will now cost a
  partial 32-tile redecode per referenced page per palette update, instead of
  a full sweep — acceptable.
- The ×1.25 horizontal magnification makes player sprites look "rugged";
  the pixel-perfect 1:1 mode (documented in
  `C3D_VISUAL_PERF_RESEARCH.md`) avoids it. Cosmetic; decide later.

## Update (2026-12-17): bounds-limited decode-on-use

The Clock Tower palette-animation performance fix briefly moved texture decode
into `Sotn3dsGpuPresent` (present time) - which immediately brought the
one-frame player/weapon skew back on hardware ("player sprites shaking in
place"). Correct rule confirmed again: **decode must happen inside
`get_texture()` at primitive-recording time**.

The performance win is kept without breaking timing: `get_texture()` now
receives the primitive's UV bounds and `decode_texture_needed()` decodes only
the pending 8x8 tiles covered by that primitive's rectangle (plus a 1-tile
margin), instead of the whole page. Together with the CLUT-index LUT cache for
palette-only updates this keeps the Clock Tower big room at 60 fps while
restoring frame-consistent texture content.
