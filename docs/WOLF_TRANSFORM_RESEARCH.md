# Wolf transformation / Wolf Rush visual glitch — research (2026-12-21)

Status: **fixed and hardware-confirmed, promoted to stable `ff819984a3e8`**.
Logged after promoting Summon Spirit to stable `7f794943469a`; promoted from
`dist/SOTN3DSGPU-v15-OffscreenPerf2.3dsx` (md5
`ff819984a3e8e902c370fa8e0595aafb`; test artifact removed).

## Hardware observations

- Preexisting on `e438b6565321` (2026-12-18): during wolf transformation the
  first frames show Alucard normally, then the player sprite vanishes halfway
  through (when it should start looking like a wolf) and reappears as a visible
  wolf when the transformation finishes. Wolf Rush makes the player sprite
  disappear as well.
- Updated on `7f794943469a` (2026-12-21): after a fresh game load the wolf
  transformation animation is still invisible. After casting Summon Spirit, a
  square/effect appears in the transformation area instead. Death/game-over
  transition capture is now fixed by the Summon Spirit change; wolf
  transformation is not.

## Root cause: missing offscreen render-to-VRAM for scratch page 0x118

This is a render-target omission in C3D, not a missing game asset or palette.

### 1. Game renders wolf sprites into a VRAM scratch target each frame

`src/dra/692E8.c`:

- `D_800ACE60 = {0x0200, 0x01C0, 0x003F, 0x003F}` (a 63x63 scratch rect).
- `func_801093C4()` builds two `DR_ENV` primitives in the afterimage primitive
  list:
  - priority `0x190`: `drawEnv = g_CurrentBuffer->draw`, `ofs = (0x200,
    0x1C0)`, `clip = D_800ACE60`. When `g_Player.status &
    PLAYER_STATUS_UNK4000000` (set for `Player_MorphWolf`, line ~1359), it also
    sets `isbg = true` and clears RGB to 0 — clearing the scratch rect to black.
  - priority `0x1B0`: `DRAW_UNK_800`, which `RenderPrimitives` rewrites to the
    normal current DRAWENV, restoring screen rendering.
- `func_801093C4()` is called every frame from AluUpdate (line ~1434).

`src/dra/4B758.c` `RenderEntities`:

- When `r->animSet == 0xF` (wolf form: `PLAYER.animSet = 0xF` in
  `wolfForm.c:987`, copied to wolf entities too), it emits the normal sprite
  poly **and** an extra copy:
  - shifted to fixed scratch coordinates (`0x2C/0x14 - PLAYER.posX.i.hi`,
    `0x18 - PLAYER.posY.i.hi`),
  - `clut = g_ClutIds[0x104]`, semi-transparent, additive `tpage += 0x20`,
  - priority `(entity->zPriority + 0x1A0) - PLAYER.zPriority` (0x1A0 for the
    player relative to zEntityCenter), which falls between the two scratch
    DR_ENVs (0x190 .. 0x1B0).
- GPU offset `(0x200,0x1C0)` moves that fixed copy into VRAM
  `(0x200,0x1C0)..(0x23E,0x1FE)`, page `0x118` local V `0xC0..0xFF`.

### 2. Wolf transform/rush effects sample that scratch page

- `func_8012F178` (`src/dra/wolfForm.c:1221`, called from wolf effect entity
  around line 1717): quads with `TPAGE 0x118`, `V_OFFSET 0xC0`,
  `u=0..0x3F`, `v=0xC0..0xFF` sample the scratch copy.
- `EntityPlayerBlinkWhite` (`src/dra/7879C.c:2799`) and
  `func_80121F58` (`src/dra/7E4BC.c:1635`) also switch to `tpage = 0x118` when
  `PLAYER.animSet == 0xF`.
- Summon Spirit's `MoveImage(&D_80138424, 0x200, 0x1C0)` writes the **same**
  page/V region (see `docs/C3D_FRAMEBUFFER_MOVEIMAGE_RESEARCH.md`). That is why
  the wolf effect is invisible before Summon Spirit and shows a square
  afterwards: it samples whatever is left in page 0x118/V0xC0.

### 3. Why C3D loses it

The OffscreenClip fix (`docs/C3D_OFFSCREEN_DRAW_AREA_RESEARCH.md`) made
`bounds_intersects_area()` reject primitives whose draw area is wholly outside
the base stage Y range. That correctly stopped the scratch `isbg` fill/wolf copy
from being mapped onto the visible screen (fixing the HUD black square and
giant warg), but C3D does **not** rasterize those primitives into VRAM at
`(0x200,0x1C0)` either. Page 0x118/V0xC0 is therefore never populated.

This is separate from the already-fixed wolf HUD duplicate / warg-death
offscreen-area bug; the correct fix is to support the offscreen target.

## Implemented fix (test build `WolfFix`)

`port/3ds/source/c3d_rasterizer.c`:

- `offscreen_area_active()` uses the same temporary-area test as the old
  OffscreenClip guard (draw area Y wholly outside the captured base frame area).
- Offscreen primitives are no longer dropped: they are software-rasterized into
  the CPU PS1 `vram[]` at final GPU coordinates (after draw offset), clipped to
  the active `area_x0..area_x1 / area_y0..area_y1`:
  - `off_raster_sprite()` handles the 63x63 `isbg` monochrome-rectangle clear
    (GP0 `0x60`) as well as textured sprites;
  - `off_raster_poly()` / `off_raster_tri()` handle textured/gouraud polygons
    with PS1 CLUT sampling, raw/modulated texture shading, mask bits and
    semi-transparency modes (0/1/2/3), matching the software renderer's PS1
    pixel rules;
  - offscreen lines are routed through the same CPU path.
- `off_mark_dirty()` marks the destination VRAM rect dirty so the page-0x118
  texture cache decodes the updated scratch pixels for the wolf effect quads.
- Offscreen primitives are still never added to the visible GPU scene, so the
  old HUD black-square / giant-warg regression cannot return.

## Validation

Azahar (Marble Gallery, forced wolf morph on fresh load):

- before the fix the scratch primitives were dropped and the transformation
  trail sampled an empty page (effect invisible);
- after the fix the trace shows the per-frame 63x63 scratch clear and wolf
  `GT4` copy being rasterized into VRAM, and the fighter has a visible wolf
  transformation/morph trail instead of nothing;
- no crash; normal Alucard gameplay (no `animSet == 0xF`) does not enter the
  offscreen raster path.

### Performance follow-up (hardware report 2026-12-21 on `WolfFix`)

First `WolfFix` test build was visually correct but hardware reported:
- wolf transformation dropped 60 -> ~55 fps;
- killing enemies such as Cthulhu (death spawns many flame sprites) dropped
  60 -> ~30 fps.

Both use the new CPU offscreen VRAM path. Cthulhu death
(`src/st/e_ctulhu.h` around lines 368-570) sets up a **128x128 offscreen
target** at `(0,0x100/0x180)` with `isbg=1` and spawns many `E_CTULHU_DEATH`
flame sprites with `zPriority=0x10` between DR_ENVs at `0xF..0x12`; those
flames are now rasterized into VRAM every frame by the offscreen path.

Optimizations in `WolfPerf`:
- Added an axis-aligned quad fast path (`off_raster_axis_quad`): most flame
  and wolf scratch quads are screen-aligned and flat-coloured; it skips the
  per-pixel triangle edge math and uses precomputed per-column U values.
- Deferred `mark_textures_dirty()`: offscreen dirty bounds are accumulated and
  flushed **once when the draw area returns to the visible screen** (or at
  frame end), instead of scanning the whole texture-cache entry list after
  every primitive.
- Fast untextured rect/clear fill for the `isbg` scratch clear, and direct
  opaque row writes when masks are clear.
- Retained triangle fallback for rotated/gouraud-colour-varying quads.

### Second performance follow-up (`OffscreenPerf`)

Hardware report after `WolfPerf`: wolf transformation feels much better, but
Cthulhu death is still very slow, and the **RNO2 (Death Wing's Lair)** big room
— the inverted Olrox's Quarters equivalents — also lags a lot. `e_house_shader.c`
in `src/st/rno2/` explains that room: it sets an 80x192 offscreen target at
`(0,0x100)` with `isbg=1` (priorities `0x13F..0x141`) and draws three nested
15bpp quads (up to 80x80) at priority `0x140`, the same CPU offscreen path.

Further optimizations in `OffscreenPerf`:
- Flat-colour palette texture (4bpp/8bpp) axis quads now precompute the shaded
  CLUT once per quad (`u32 cl[16/256]` with a validity flag), so the inner loop
  is only index extraction + table lookup (no per-pixel modulation).
- 15bpp direct flat-colour axis quads precompute per-channel 32-entry
  modulation tables (helps the RNO2 house-shader quads).
- Inline `off_store_pixel()` for already-clipped axis loops (no per-pixel
  bounds/area checks); untextured clears use the fast row fill.

### Root cause of the remaining slowdown (found by Azahar repro)

Reproduced the RNO2 big room in Azahar with a temporary `spawn=rno2-big` point
(room 8, coords 8960/11776) plus temporary `OFFSTAT` timers in the renderer.

- Azahar ran the room at **20 fps**; `OFFSTAT` stats showed:
  - 120 offscreen primitives/s (5 polys + 1 clear per frame),
  - 613,700 offscreen pixels/s (~30.7k/frame),
  - ~553 ms/s inside offscreen rasterization (~27.6 ms/frame),
  - `axis=0/100` — **every quad missed the axis-quad fast path** and fell back
    to two software triangles (200 triangle calls/s), each using generic
    per-pixel texture/shade code.
- Cause: `off_raster_axis_quad()` inherited the legacy vertex-order test
  `v[0].x == v[3].x && v[1].x == v[2].x`. Actual PS1/GPU `GT4` packets here
  (RenderEntities and game primitives) use **Z order**: `v0/v2` are the left
  edge, `v1/v3` the right edge, with `v0/v1` top and `v2/v3` bottom. The test
  therefore rejected all standard axis-aligned quads.
- Fixed the test to accept the Z order (`v0.x == v2.x && v1.x == v3.x`) as
  well as the old border order, mapping UVs from the correct corners.

Azahar measurement after the fix:
- **60 fps** in the RNO2 big room;
- `axis=300/0`, `tris=0`;
- ~214 ms/s offscreen (~3.56 ms/frame), down from ~553 ms/s, and DrawOTag from
  ~35.5 ms/frame to ~11.4 ms/frame (including normal GPU recording).

The same Z-order fix applies to Cthulhu death's flame quads and wolf scratch
quads, so both should also see the large CPU-raster reduction. Hardware FPS
still needs re-checking.

### Third performance follow-up (`CthulhuPerf`)

Hardware report on `OffscreenPerf2`: RNO2 big room is 60 fps and Cthulhu death
improved greatly (30 -> ~50 fps), with the small Cthulhu residual left as an
optional perf item. Further targeted work on the remaining Cthulhu cost:

- **Constant black add/subtract fills** (`off_raster_sprite` untextured semi
  path): Cthulhu's per-frame 128x128 `PRIM_TILE` has color 0 with abr 1/2,
  which leaves destination color unchanged and only adjusts the mask bit.
  Now handled as a clipped SWAR u32 row fill (`out &= 0x7fff` or
  `out |= 0x8000`) instead of per-pixel generic blend math.
- **Shaded CLUT cache** across axis quads, keyed by depth/clut/colour/raw and
  invalidated on VRAM image writes, offscreen flush, or offscreen writes that
  touch the CLUT rows. Cthulhu's many flame quads now share one shaded palette
  build per frame instead of rebuilding 256 entries per flame.
- **Divide-free 1:1 UV stepping**: axis quads whose U/V deltas equal pixel size
  (`du == ±dx`, `dv == ±dy`, true for entity sprites/flames) use direct
  add/subtract steps instead of integer divisions per row/column.
- Hardware-confirmed on promoted stable `8f630b3466e2` (promoted from
  `SOTN3DSGPU-v15-CthulhuPerf.3dsx`, md5
  `8f630b3466e2ae78b86eaeab5bcd8c91`; test artifact removed): Cthulhu death
  improved from ~50 to ~55 fps with no visual regressions; RNO2 big room
  remains 60 fps and wolf/Summon Spirit/game-over captures remain correct.
### PERF8 hardware log analysis & fourth optimization (`CthulhuPerf2`)

Hardware `trace.log` from the PERF8 build during Cthulhu death (logging itself
adds overhead; baseline logged ~53-54 fps, death burst ~47 fps):

- Offscreen path at peak second: `quad=124.84 ms/s` (1974 quads/s, ~2.96M
  pixels/s), `spr=10.36 ms/s` (SWAR fill small), `dirty=9.36 ms/s`,
  `clut=0.16 ms/s`, `pal=1962 / dir=0 / gen=0`, `clut hit/miss=1915/47`.
- So all axes quads hit the palette path, CLUT cache works (47 builds/s vs
  1974 quads), fill/dirty/CLUT-build are cheap; **the dominant CPU raster cost
  is the per-pixel palette semi-blend inner loop**.
- Texture decode/flush adds ~1.0-1.3 ms/frame at peak (`dec_ms` 1.2-1.6 ->
  2.5, `flush_ms` ~0.5 -> 0.85, tiles ~180 -> 382/frame).
- GPU `sync=0.0`; `pushus` rises only with normal primitive count.

Fourth optimization (`CthulhuPerf2`, test artifact md5
`183532b1fbb94457f16ee4180fe38d53`):
- Added `off_pal_scan_row()` for palette axis quads: hoists semi/abr/mask mode
  selection out of the per-pixel loop and uses direct inline add/sub/avg/
  quarter blend functions for the semi modes plus a direct opaque mode, removing
  per-pixel `off_store_pixel` switch/clamps/branching.
- Same bounds/clipping semantics and CLUT cache; all flame pixels still go
  through the exact PS1 modulation/blend rules.

Pending hardware test (`CthulhuPerf2`): Cthulhu death FPS (target near 60 with
normal logging off), visual parity of flames/fade, RNO2 60 fps, wolf/Summon
Spirit/game-over captures. If ~1 ms decode/flush remains the bottleneck, next
low-risk target is tightening tile decode/flush spans on page `0x110`.

Hardware confirmation (2026-12-21, stable `ff819984a3e8`):
- fresh-load wolf transformation and Wolf Rush render correctly (no square
  after Summon Spirit) and feel much faster;
- RNO2 / Death Wing's Lair big room runs at **60 fps** (was 20 fps in Azahar
  repro; fixed by making Z-order axis quads hit the fast path);
- Cthulhu death flame swarm improved from ~30 to **~50 fps** — major
  improvement, small residual cost logged as low-priority perf note;
- no regression reported to HUD duplicates / warg death / giant warg.
- CD-room / area transition visual check remains a watch item on stable.

## Related: CD-room / area transition image corruption

Likely the **same framebuffer `MoveImage` family** as Summon Spirit/death:

- `Play_LoadStageChr` (`src/dra/game_handlers.c:664`) calls
  `MoveImage(&g_Vram.D_800ACD80, 0, 0x100)` where `D_800ACD80 =
  {0,0,256,256}` (`asm/us/dra/data/d_CD80.data.s`). This copies the previous
  full 256x256 framebuffer region into VRAM `(0,0x100)` (page `0x110`).
- Immediately after, it allocates 16 `PRIM_GT4` (`D_8013640C`) with
  `tpage = 0x110` and UVs from `D_800A01C0` (16 wedges around a 256x256
  square): the stage/CD-room transition effect samples that captured screen.
- The generic framebuffer-source capture added in `7f794943469a` now handles
  `rect={0,0,256,256}` too (source 256-wide, y0..255, PICA 8x8 Morton-tiled
  target read, destination dirty marking). It should therefore fix/improve
  CD-room transitions as well; verify on hardware on stable `7f794943469a`.
- If any transition corruption remains after that, trace page 0x110 separately:
  whether the destination VRAM rect is marked dirty, whether the 16 transition
  primitives decode the updated 15bpp page before render, and the source y
  mapping (stage draw area is y=20..226 inside the 256x256 copy).
- Game-over/death capture (`game_handlers.c:870`, `MoveImage` from
  `g_CurrentBuffer->next->disp.disp` to `(0x300,0)`) is already
  hardware-confirmed fixed by the same capture path.
