# Summon Spirit black square: framebuffer-source MoveImage (2026-12-21)

## Symptom & repro

Alucard's Summon Spirit should warp a 64x64 patch of the background around a
black hole as the spirit emerges. On the C3D renderer it showed only a black
square with the spirit inside.

Reproduced in Azahar using the Marble Gallery entry (`stage=0x00`,
`spawn=marble-soul`) with a temporary forced-cast hook in
`CheckSpecialMoveInputs`; the exact same fix was then verified repeatedly in
the same room.

## Root cause

`EntitySummonSpirit` (`src/dra/84B88.c`) does:

1. `MoveImage(&rect, 0x200, 0x1C0)` copies the displayed 63x63 framebuffer
   region (x=96 or 352, y=screen y) into VRAM at `(0x200,0x1C0)`, then
2. draws 8 textured quads (`tpage=0x118`, 15bpp direct) that sample that copy
   and radial-warp it around a black `PRIM_G4` hole.

The direct C3D path has no PS1 software framebuffer: `C3D_MoveImage` treated
every call as VRAM-to-VRAM, so the scratch copy read stale texture bytes from
`vram[]` instead of the current screen. The 8 quads then sampled garbage/black
and the spell appeared as a black square. (This was already listed as missing
in `docs/C3D_RENDERER_RESEARCH.md`.)

## Fix (renderer-only, `port/3ds/source/c3d_rasterizer.c`)

- Detect PS1 framebuffer-source copies: stage framebuffers are 256-wide at VRAM
  x=0/256, y=0..239. Dialogue/font/shop glyph copies live at x>=0x380/y>=0xF0
  and keep the VRAM-to-VRAM path.
- Queue the copy during game update (`C3D_MoveImage`) instead of reading the
  GPU target while the previous frame may still be in flight.
- At the next `Sotn3dsGpuPresent`, after `C3D_FrameBegin` guarantees the GPU
  finished the previous frame and before `draw_top_scene` clears the target,
  `C3D_ProcessFbCaptures()` reads the previous top target (RGBA8 240x400
  portrait buffer, `0xRRGGBBAA` u32), maps each sampled pixel through the
  previous frame's saved viewport transform (`area_y0`, content width/height,
  grid shrink, `1:1/FIT` aspect), converts to PS1 RGB555 with the mask bit set,
  writes it to the destination VRAM rect, and marks the destination texture
  dirty.
- **C3D render targets are 8x8 tiled with Morton/Z-order pixels**, not linear.
  The first test build read `fb[y*width+x]`, which copied scrambled bytes from
  the target (background-coloured garbage). The second read 8x8 tiles with
  row-major pixels, which still produced alternating fine/wrong pixel lines.
  The top target is a portrait 240x400 RGBA8 buffer laid out as a 30x50 grid
  of 8x8 tiles in row-major tile order, and inside each 8x8 tile pixels are in
  PICA200 Morton (Z) order:
  - `mx = width - 1 - screen_y`, `my = screen_x`
  - tile `(mx>>3, my>>3)`, local `(px,py) = (mx&7, my&7)`
  - Morton offset `off = ((px&1)<<0)|((py&1)<<1)|((px&2)<<1)|((py&2)<<2)|((px&4)<<2)|((py&4)<<3)`
  - index `((my>>3) * (width>>3) + (mx>>3)) * 64 + off`
  The bounds check must also use `screen_x < height` and `screen_y < width`.
- `C3D_MoveImage` now marks the **destination** rect dirty for the normal
  VRAM-to-VRAM path too (previously it passed the source rect).

The capture uses the left-eye top target (the stereo right eye is rendered from
the same primitive list afterward). Capture is a one-off cost on spell cast.

## Validation

Azahar (Marble Gallery, forced casts): before the fix the spell drew the black
square; after the fix the 8 quads sample the captured background and render the
radial background warp with the black hole in the centre, repeated casts work,
and no crash occurred.

With the Morton tile read corrected, Azahar shows a clean upright 63x63
background crop (pillar/bricks) and a smooth background warp around the hole,
with no alternating-line garble; repeated casts work.

Hardware-confirmed on promoted stable `7f794943469a`: Summon Spirit animation
and death/game-over transition animation work correctly in `FIT` and `1:1`,
with and without 3D. The same capture path covers other framebuffer-source
`MoveImage` snapshots.

Wolf transformation is still open and has a separate shared-page lead (its
quads sample page 0x118/V0xC0, which Summon Spirit's MoveImage also writes);
see `docs/WOLF_TRANSFORM_RESEARCH.md`.

Stable: `dist/SOTN3DSGPU.3dsx` = `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5
`7f794943469aca30b3f9fa6827e8b8d5` (69 patches; renderer-only change, patch
series unchanged). Supersedes `57a4fb97415e73ed8db85dd7ef75f134`.
