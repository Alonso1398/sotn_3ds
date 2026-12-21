# Wolf transformation / Wolf Rush visual glitch — research (2026-12-21)

Status: **open, root cause identified, implementation not started**. Logged after
promoting Summon Spirit to stable `7f794943469a`.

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

## Implementation plan

1. Detect a temporary offscreen draw area in `c3d_rasterizer.c` (base draw area
   already captured for the frame; offscreen area is disjoint in Y and small,
   e.g. `D_800ACE60` at `(0x200,0x1C0,63x63)`).
2. Instead of returning early for those primitives, rasterize them into the
   CPU PS1 `vram[]` at their final GPU coordinates (after `draw_offset`) clipped
   to `[area_x0..area_x1] x [area_y0..area_y1]`:
   - handle the scratch clear (`isbg` emits a GP0 monochrome rectangle `0x60`
     / fill command) by filling the clipped rect with black/mask bit;
   - handle textured `GT4` wolf sprite copies (CLUT, texture modulation/raw,
     PS1 semi-transparency/additive blend, masks) using the software
     rasterizer's PS1 pixel rules or a small dedicated CPU path;
   - mark the destination VRAM rect dirty (`mark_textures_dirty` on the
     offscreen area) so the page-0x118 texture cache decodes the updated
     scratch pixels for the wolf effect quads.
3. Avoid `C3D_RenderTargetCreateFromTex` / GPU offscreen targets — previous
   experiments froze (`docs/C3D_RENDERER_RESEARCH.md`). The scratch is only
   63x63 and gets a few sprites per frame, so a CPU VRAM raster path is small
   and deterministic.
4. Validate on hardware/Azahar every frame order case:
   - fresh load wolf transform visible (no Summon Spirit required),
   - Wolf Rush trail/ghost visible,
   - no square after Summon Spirit,
   - no regression to HUD duplicates / warg death / giant warg.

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
