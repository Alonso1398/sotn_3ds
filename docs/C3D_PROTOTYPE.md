# C3D prototype — archived

Branch/tag: `experiment/c3d-prototype` / `c3d-prototype-2026-11-13`

This was the first C3D game-renderer experiment. It is kept for reference,
not as the recommended renderer.

## What works

- C3D/citro2d initialization and top-screen render target.
- PICA200 vertex shader for arbitrary textured quads.
- PS1 VRAM page decode to tiled ABGR8 C3D textures.
- PS1 4-bit CLUT pages.
- GP0 textured-quad packet parsing.
- Double-buffer x normalization.
- Portrait 240x400 target mapping.
- Stable frame (no red/black buffer blink) after display normalization.

## Why it is not viable as-is

- Every PS1 page/CLUT is decoded on the CPU and uploaded as a separate
  RGBA8 texture.
- Animated sprite pages cause many uploads per frame.
- Each page becomes a separate C3D draw call.
- The result is both visually incorrect and slower than the software
  renderer.

## What a real GPU backend needs

- One GPU texture for PS1 VRAM (1024x512, 16-bit).
- Upload only dirty VRAM regions.
- NOTE: PICA200/citro3d has no programmable fragment shader. CLUT/index
  decoding must be done on the CPU (cached page textures) or offline.
- Batched primitives instead of one page per draw.
- A 1024x512 PS1-style render target plus a display-area present pass.
