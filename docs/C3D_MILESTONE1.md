# C3D milestone 1 — validated

Last updated: 2026-11-16

## Status

Milestone 1 is validated:

- dynamic PS1-style textures match `tex3ds` static textures
- C2D static/dynamic comparison is pixel-correct
- C3D static/dynamic comparison matches after using the correct
  portrait target mapping
- checker phase must match the reference image; that was a test-data bug,
  not a renderer bug

Key test artifacts:

- `dist/SOTN3DSC2DCompare.3dsx`
- `dist/SOTN3DSC3DChecker.3dsx`
- `dist/SOTN3DSC3DCompare.3dsx`

## PICA texture layout

- Texture data is organized in **8×8 tiles in row-major order**.
- Inside each 8×8 tile, pixels are **forward Morton-swizzled**.
- `port/3ds/source/ps1_tile.h` implements this and matches the
  `tex3ds` `swizzle.cpp` table byte-for-byte.

Verified host-side:

```
tex3ds -f rgba8 -z none -r -o checker.raw checker.png
```

The raw tiled bytes (after the 4-byte `tex3ds` header) are identical to
our forward-swizzled output.

## Pixel/byte order

For `C3D_TexInit(..., GPU_RGBA8)` + `C3D_TexUpload`, the working dynamic
packing is:

```c
u32 value = (r << 24) | (g << 16) | (b << 8) | a;
```

On little-endian ARM this stores bytes:

```
A, B, G, R
```

This matches `tex3ds` `rgba8888` output and the static texture. An earlier
attempt to use `A<<24 | B<<16 | G<<8 | R` was wrong and broke the colors.

## Screen mapping

`C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT)` produces a **240×400 portrait**
target. C2D handles the landscape rotation internally; direct C3D drawing
must do it explicitly:

```c
if (target_width < target_height) {
    clip_x = 1.0f - screen_y / (target_width  * 0.5f);
    clip_y = 1.0f - screen_x / (target_height * 0.5f);
} else {
    clip_x = screen_x / (target_width  * 0.5f) - 1.0f;
    clip_y = 1.0f - screen_y / (target_height * 0.5f);
}
```

Without this, the whole C3D image is rotated 90°. With it, C3D matches
C2D orientation.

## Important test-data lesson

The static PNG and the dynamic C array must have the same checker phase.
A mismatch (`red at 0,0` vs `green at 0,0`) made the two textures look
inverted even though the tiler and sampler were correct.

## Next milestone

Implement the PICA fragment shader for:

- PS1 VRAM as a GPU texture
- 4-bit and 8-bit CLUT/index decode
- 16-bit direct textures
- texture window
- modulation and semi-transparency basics

The RGB texture path, tiling, byte order, and screen mapping are now
established and should not be changed while adding CLUT support.
