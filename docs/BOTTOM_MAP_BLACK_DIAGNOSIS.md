# Bottom-screen map: black map diagnosis (research, 2026-11-20)

Research-only pass for the still-black map (builds `SOTN3DSGPUBottomMap5/6`
- marker and FPS render, map area black, even with the SELECT map open).
No code changed.

## What is already proven

- The bottom target displays: clear colours showed (yellow/red proved the
  ABGR constant), the white diagnostic square showed, the marker shows and
  tracks the player, FPS digits render. Pipeline (program, attrs, BufInfo,
  texenv, blend, viewport) is therefore functional.
- The SELECT map works on the top screen through the normal pipeline, and
  it uses exactly the constants my bottom pass samples: the map image is
  `fade.mapPrim` (src/dra/624DC.c): **tpage 0x1D / clut 0x1C0** (the page
  at VRAM 0x340,0x100 - `func_800F1B08` paints revealed rooms into it).
- The cache key matches: `get_texture(0x1D, 0x1C0, 0, 0)` is the same key
  the top pass resolves for the map prim.
- Scissor leak from the top pass: mostly exonerated. The top pass ends with
  `C3D_SetScissor(GPU_SCISSOR_NORMAL, ...)` (screen x 1..240, y ~42..360);
  on the 240x320 bottom target that clips only ~10 px of the map's right
  edge, and the marker (inside the same area) is visible. Still worth a
  defensive reset, but it cannot explain a fully black map.
- UVs: the map quad spans u 0..1, v 0.0625..1.0 (a full page, V-flipped
  like `add_vertex`'s convention). Not collapsed, not out of range.

## Candidate defects (ranked)

1. **Stale texture window at decode time (STRONG).**
   `sample_ps1()` applies the global `twin_and_x/y`, `twin_or_x/y` to every
   sampled texel, and those are set by whichever `SetDrawMode` the top pass
   processed last (`c3d_rasterizer.c:721-723`). The bottom pass decodes the
   map page *after* the whole top pass, i.e. with the window state of some
   unrelated sprite's DrawMode - the decode can read from wrong offsets
   and produce a blank/garbage texture. When the SELECT map is open the
   last prims may reset the window, which would explain "sometimes should
   have worked" flakiness. NOTE: the main pass is exposed to the same
   stale-window semantics per prim, but there the game emits a DR_MODE
   before each prim that needs a window; my pass never sets one.
2. **`get_texture` returning -1 / a broken entry (instrumentation blind
   spot).** `C3D_TexInit` failure prints to the removed console and returns
   -1, which my code silently skips (black map, marker still drawn - the
   exact symptom). With ~160 cached 256KB RGBA8 pages, allocation failure
   at the bottom pass's allocation point is plausible. Likewise the
   cache-overflow path returns texture 0 mid-frame (evicting a victim the
   already-recorded commands reference - a latent correctness bug of my
   per-frame `get_texture` call in general).
3. **Flush ordering (already addressed in v6, unverified).** The map decodes
   after the main flush pass; v6 added `flush_texture()` after the decode.
   Correct in principle; needs the trace to confirm `needs_flush` actually
   cleared.
4. **C2D interplay.** `C2D_TargetClear` + `C2D_SceneBegin` (which calls
   `C2D_Flush()`) mid-frame is unusual; the original plain
   `C3D_FrameDrawOn` + `C3D_RenderTargetClear` approach was only ever
   tested while the libctru console still owned the bottom framebuffer
   (v1/v2), so its failure may have been the console, not the calls.
   Retest plain C3D now that the console is gone.

## Staged diagnostic plan (one hardware round)

Build A (isolation + trace, no guessing):
1. **Reset the scissor** for the bottom pass (`C3D_SetScissor(GPU_SCISSOR_DISABLE, ...)` - needed regardless of the outcome).
2. **Quad 1**: the map rect (32,0,256,240) drawn with `white_tex`
   (marker-style UVs). A white rectangle = draw path + scissor fine; the
   failure is then the cache texture specifically.
3. **Quad 2**: the cache texture drawn as today (at a small offset so it
   cannot hide quad 1, e.g. x+4).
4. **SD trace, on first sight and whenever the state changes**:
   `map_tex id`, `used/initialized/dirty/needs_flush`,
   `texture_count`, `clut_x/clut_y`, and the `twin_and/twin_or` values at
   decode time.

Interpretation:
- Quad 1 white + quad 2 black + trace shows a non-default window ->
  **defect 1**: force the default texture window around the bottom-pass
  decode (save twin_*, set and=0xFF/or=0, restore).
- Quad 1 white + quad 2 black + `map_tex == -1` (or `used == 0`) ->
  **defect 2**: pre-resolve the map entry once at frame start (before the
  top pass records commands), never mid-frame; if allocation fails, log it
  and fall back to quad 1-style rendering with a "map unavailable" tint.
- Quad 1 not visible -> draw path: the scissor reset in this build already
  tests that; if still invisible, switch the pass to plain
  `C3D_FrameDrawOn`/`C3D_RenderTargetClear` (defect 4).
- Both quads visible but map content wrong (garbage vs faint outline):
  the map background is black and rooms are dark blues - a faint outline
  over a black clear may be hard to see at 1:1; add a 0.25 brightness
  overlay or ask for a photo.

Also confirm from the field report: **is the marker still visible in the
current build?** The report ("still black bottom screen") is ambiguous;
the marker proves `have_marker` and the draw path, and it determines which
branches remain live.

## Structural fixes to keep regardless of the outcome

- Reset the scissor for the bottom pass.
- Resolve/decode the map entry **before** the top pass (at frame start), so
  the bottom pass only *binds* it - no mid-frame decode, no mid-frame
  eviction, no stale-window decode. (This also removes defect 2's class.)
- Consider `MAP_TEX`-specific handling of `needs_flush` at frame start.

## Staged diagnostic round 1 (work mode, 2026-11-20)

Field confirmation first: **marker and FPS still render** in v6, so the draw
path and `have_marker` are good. Built `dist/SOTN3DSGPUBottomDiag4.3dsx`:

1. scissor reset for the bottom pass (`C3D_SetScissor(GPU_SCISSOR_DISABLE)`)
2. quad 1: the map rect drawn with `white_tex`, grey 50% - if it shows, the
   draw path is clean and the failure is the cache texture
3. quad 2: the cache texture at (48,0), 128x120 - drawn *before* the white
   quad so both stay visible side by side
4. the full map quad drawn as before (underneath)
5. SD trace on state change: `BM tex=<id>/<count> used=.. init=.. dirty=..
   nf=.. twand=.. twor=..`

Interpretation key:
- quad 1 grey + quad 2 black + `twand != ffff` -> stale texture window at
  decode; fix = force the default window around the bottom decode
- quad 1 grey + quad 2 black + `tex=-1` or `used=0` -> entry allocation
  failure; fix = pre-resolve at frame start
- quad 1 invisible -> draw path; the scissor reset in this build already
  tests that
- quad 2 showing faint blue outlines -> the map was there all along and
  just too dim against black (adjust presentation)

## Diagnostic round 2 (2026-11-20) - build SOTN3DSGPUBottomDiag5

Round 1's trace exonerated the texture window (`twand=ffff`, entry valid:
`tex=18 used=1 init=1`), and round 1's "no grey quad" was MY bug - the
diagnostic reset `bcount` between quads, so the cache quad overwrote the
grey quad's vertices. The cache-texture quad (which did draw) was black.

Round 2 fixes the diagnostic and adds two decisive probes:

1. **Bottom screen, one vertex stream, nested rects**: grey backdrop
   (white_tex) over the whole map area with the cache texture in a
   128x112 window inside it. Readable outcomes:
   - all black -> neither quad draws (draw path)
   - all grey -> the map QUAD does not draw at all
   - grey + black window -> the map quad draws but samples black
2. **Top-screen probe**: the same map texture drawn as a 96x96 block in
   the top pass (after the command loop). Map content on top + black
   bottom = bottom-pass-specific; black on top = decode/content.
3. **VRAM probe in the trace**: `vram=%04x,%04x,%04x` - raw texels at the
   player's painted map tile (`sample_ps1` with the map page/clut), which
   says whether the painted page itself holds colour data.

## ROOT CAUSE FOUND (2026-11-20): vertex buffer overwritten before the GPU reads it

Every diagnostic round was invalidated by one bug in the bottom pass itself:

    bcount = 0; bquad(map quad);  draw(first=0, count=6);
    bcount = 0; bquad(marker);    draw(first=0, count=N);

The GPU executes the command list asynchronously, AFTER the CPU finished
the frame - so it read `bverts` in its FINAL state. The "map draw" sampled
the marker's tiny geometry with the map texture bound (a 6x1 sliver -
invisible), while the marker/FPS draw used the final content and looked
correct. Each diagnostic reset made the earlier quads sample later quads'
vertices: the round-1 "grey backdrop" was overwritten by the cache-quad
before the GPU ever saw it, and - in hindsight - the first diagnostic's
report ("it kinda tried rendering the map... rotated, following my
movement") was THE MAP, drawn onto the white diagnostic square's geometry.
The map has been rendering from the very first build; only its geometry
was being stolen.

Fix: one vertex stream with disjoint segments, one DrawArrays per
(first, count) segment - exactly the discipline the main pass follows
(vcount only ever grows; cmds[] carry first/count). No resets anywhere.

(The SELECT map's brief white flash when opening is unrelated and benign:
the shared cache entry for the map page is a prime LRU victim during
gameplay, so the top pass binds white_tex for the frames until the entry
re-resolves; it self-heals.)

Build: `dist/SOTN3DSGPUBottomMap8.3dsx`.

## FINAL: own map renderer (build SOTN3DSGPUBottomMap9.3dsx)

The diagnostic matrix closed the case: the draw path, the texture pipeline
and the cache were ALL fine (E1 white, E4 game texture visible, E3 drew).
The missing piece was upstream: the map page in CPU VRAM is empty at the
player's tile (`vram=0000`) and clut 0x1C0 has **no loader anywhere in this
tree** (DRA palette ops load ids 0x000/0x100/0x1A1/0x1D0/0x1F0; the 4A538
re-upload loop targets VRAM rows 0xF0+; nothing ever writes row 7 where
0x1C0 points). The retail map pipeline's palette cannot be reproduced from
this source without archaeology into the disc-loaded palette bulk.

Per the user's own proposal (and scope: just rendering, no zoom), the
minimap now renders itself, from data that is proven good:

- `g_BmpCastleMap` - the blueprint bitmap, F_MAP.BIN, which WE load at
  init. Index histogram: 0 = background, 1 = room fill, 2 = second fill,
  4/5 = marks.
- `g_CastleMap` - the reveal flags (4 tiles/byte, 2 bits each, indexing
  per func_800F2014), pure RAM, maintained by the game's own reveal code.
- Our own palette (`g_Sotn3dsMapPal` in src/dra/5087C.c) - no dependency
  on the mystery clut; tunable colours.

Game side (src/dra/5087C.c): `Sotn3dsMapFlags()` (current castle's flag
half) and `Sotn3dsMapBuild(u32* dst)` (256x256 row-linear RGBA8; the
inverted castle mirrors). Rasterizer side: per frame in play, `memcmp` of
the 0x400-byte flag block; on change, build + swizzle + upload into the
dedicated `map_cache` texture + flush. Rebuilds only on room reveals.

Removed with this: the VRAM-page decode, the mark_textures_dirty hook,
the diagnostic matrix and the BMx trace.
