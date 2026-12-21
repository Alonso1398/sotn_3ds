# White effect primitives: line rasterization + constant-axis UV bias (2026-12-20)

Field reports (old GPU-only bugs):

- Alucard's **Hellfire** white glow around him was missing.
- **Crash Cross** showed the huge crosses but not the white flash.
- **Rebound/ricochet stone** left no white line trail.
- Alucard's pause-menu inventory equip cursor (white outline around the item
  name) was also missing; resolved by the same UV sampling fix.

## Rebound stone / line primitives

`EntitySubwpnReboundStone` (`src/dra/84B88.c`) creates the trail with
`PRIM_LINE_G2` primitives (white vertex colours, `DRAW_TPAGE2` additive
semi-transparency). C3D's `C3D_PushPrimImpl` parsed line commands but did not
draw them (`at = required; // lines are not drawn yet`). Implemented the same
1-pixel-thick screen-space parallelogram as the software `DrawLine()`:
untextured triangles with per-vertex colours, draw-area clipping, and PS1
semi-transparency modes. This also restores Agunea lightning and other line
effects.

## Hellfire glow / Crash Cross flash

Both effects use the same unusual path:

- `LoadImage` writes a 1-pixel-high **15bpp direct** gradient strip into VRAM
  at `(0x301, 0x1F8)` and `(0x301, 0x1FC)` (`D_800B06C8` / `D_800B0728`).
- A `PRIM_GT4` draws it with `tpage=0x11C` + `DRAW_TPAGE2` (effective
  `0x13C`: 15bpp direct, additive mode 1), `v=0xF8`/`0xFC`, `u=1..0x30`.

A forced-Hellfire diagnostic in Azahar showed the primitive was recorded
correctly, the texture was decoded into the cache (`tex=28`, nonzero tile
pixels), yet nothing appeared. Cause: all four vertices had the same V
coordinate, so the GPU sampled at an exact texel boundary; PICA NEAREST picked
the adjacent (empty) row. For normal varying-V quads, pixel-centre
interpolation supplies the +0.5 texel offset naturally.

Fix: in `add_vertex()`, apply a half-texel bias only when the primitive's U or
V is constant (`uv_bias_u/v = 0.5` when `umin==umax` / `vmin==vmax`), leaving
normal textures and sprite geometry unchanged. This also fixed the inventory
equip-cursor outline (a 1-row/column strip sampled on the wrong boundary).

## Validation

Hardware-confirmed on stable `7a3a3d787dd8`: Hellfire glow, Cross flash,
rebound-stone trail, and the equip cursor all render; no 1px texture shifts.
Renderer-only change, patch series unchanged (67 SOTN patches / 19 psyz).
