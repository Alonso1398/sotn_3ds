# C3D texture modulation gain (title/main menu darkness) (2026-12-20)

## Symptoms

- Title screen rendered uniformly darker than the software renderer.
- Main menu specific elements (background/options) looked darker; the
  mod-added Sound menu option looked normal.
- Long-standing GPU-only issue; software renderer looked right.

## Root cause

PS1 textured modulation is:

    out = min(255, texel * vertex_color / 128)

so vertex color `0x80` is neutral/full brightness. SOTN's title and main-menu
primitives use `SetPrimGrey(prim, 0x80)` / grey ramp values and `DRAW_COLORS`
(modulated texture, raw bit clear).

The C3D shader multiplies texture by `vertex_color / 255`, so those prims
rendered at ~50% brightness. This explained the uniform ~0.53x title brightness
and the menu's specific darker elements (unmodulated/raw Sound menu assets were
unaffected).

## Fix (`port/3ds/source/c3d_rasterizer.c`, renderer-only)

For textured, non-raw primitives, pre-scale vertex RGB by 2x with saturation
(`ps1_tex_color`: `c > 127 ? 255 : c * 2`) before passing it to the shader.
Untextured primitives, raw textures, and semi-transparency alpha are unchanged.

## Validation (Azahar, GPU vs current software build)

- Title mean brightness ratio GPU/software: 0.53 -> 1.06.
- Main menu mean brightness ratio GPU/software: 0.62 -> 1.06.
- Side-by-side captures now match closely.
- Hardware-confirmed on stable `76f9833cd41e` (user: "perfect, looking good
  now").
