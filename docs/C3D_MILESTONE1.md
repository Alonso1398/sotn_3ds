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

## Critical limitation discovered

The PICA200 on the 3DS **does not expose a programmable fragment shader**
through citro3d. `shaderProgram_s` only has `vertexShader` and
`geometryShader`; the fragment stage is fixed-function/TEV.

Therefore the originally planned **VRAM + CLUT fragment shader** is not
possible on this hardware. Palette/index decoding cannot be done in a
fragment shader.

## Viable alternatives

1. **CPU decode + page cache**
   - decode PS1 pages/CLUTs to RGBA8 only when a page/CLUT is first used
   - invalidate by dirty VRAM ranges, not every frame
   - batch primitives by texture
   - still avoids per-pixel software rasterization

2. **Offline/predecoded textures**
   - preconvert static pages at build/install time
   - animated sprite pages still need runtime decode

3. **Stay with the software rasterizer**
   - correct output and already at ~19 fps with the current fast paths

The RGB texture path, tiling, byte order, and screen mapping are
validated and should not be changed while adding palette support.

## Cached page/CLUT result

`dist/SOTN3DSGPU.3dsx` now caches decoded page/CLUT textures and
invalidates by dirty VRAM rectangles.

Hardware result (Alchemy Lab):

- background tiles individually look correct
- arrangement/page selection is wrong: a patchwork of correct tiles
- sprites and HUD are not rendered correctly
- ~9–10 fps, worse than the software renderer (~19 fps)

This means the cache removed repeated CPU decode, but the remaining GPU
game path still has a **primitive/page/UV selection problem**, not a
throughput problem. The patched cache path is not yet usable.

The software build remains the recommended playable version. Further GPU
work must first dump per-primitive `tpage`/`clut`/UVs and compare them
against the software parser before changing more rendering code.

## Cached + texture-window fix (current GPU state)

After making `C3D_SetTextureWindow()` a no-op when the window is unchanged,
the GPU build improved substantially:

- Alchemy Lab/first room: **~21–23 fps**
- CD/load room: **~30 fps**
- software renderer for comparison: **~19 fps**

This is the first GPU build that is performance-competitive with software.

Remaining measured costs:

- `dec/up` still ~900 per diagnostic window (~15 page updates/frame)
- `dirty` ~1700
- audio thread ~76–81 ms/call (starved/contended)

The next major issue is visual correctness: background tiles are individually
correct but assembled as a patchwork, and sprites/HUD are incomplete. The next
step is per-primitive `tpage`/`clut`/UV instrumentation compared against the
software parser.

## Texture V orientation fix

The background patchwork was caused by texture V orientation, not by primitive
selection or buffer swapping. C3D samples page textures with V=0 at the bottom,
while the PS1 page decoder stores row 0 at the top. Flipping V when building the
GPU vertices makes the background correct.

This is now part of the stable direct C3D build. Remaining issues are sprite
artifacts and the red backdrop; those are separate.
