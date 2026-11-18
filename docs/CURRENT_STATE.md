# Current state — 2026-11-16

## Builds

- `dist/SOTN3DS.3dsx` — software renderer, correct graphics, ~19 fps.
  Stable fallback.
- `dist/SOTN3DSGPU.3dsx` — experimental C3D renderer with cached
  page/CLUT textures.
  - ~21–23 fps Alchemy Lab/first room
  - ~30 fps CD/load room
  - visually incomplete: background tiles are individually correct but
    assembled as a patchwork; sprites/HUD are incomplete
- `dist/SOTN3DSGPUPerf.3dsx` — placeholder-texture performance reference
  (~30 fps, psychedelic but playable reference)
- `dist/SOTN3DSGPUNoDirty.3dsx` — diagnostic, decode once/no invalidation
- `dist/SOTN3DSTrace.3dsx` / `dist/SOTN3DSGPUTrace.3dsx` — debug-only
  primitive trace builds; see `docs/PRIM_TRACE.md`
- GPU tests: `SOTN3DSC3DChecker/Compare/VRAM`, `SOTN3DS2DCompare`,
  `SOTN3DSC3DStress`.

## GPU milestones

Validated (`docs/C3D_MILESTONE1.md`):

- 8×8 row-major PICA tiles + forward Morton swizzle inside each tile
- C3D RGBA byte order: `R<<24 | G<<16 | B<<8 | A` (memory A,B,G,R)
- 240×400 portrait screen mapping for direct C3D
- static `tex3ds` and dynamic textures match
- PICA200 has **no programmable fragment shader**; CLUT/index decoding
  must be CPU-side.

Current GPU bottleneck/next issues:

1. Background patchwork: per-primitive `tpage`/`clut`/UV/position mapping.
2. Sprites/HUD incomplete.
3. Texture churn: `dec/up` ~900 per diagnostic window, `dirty` ~1700.
4. Audio chopping: ~76–81 ms/call audio thread contention.

## Next work

- **Trace builds are ready.** Run `SOTN3DSTrace.3dsx` and
  `SOTN3DSGPUTrace.3dsx` in the same room and diff `prim_soft.log` against
  `prim_c3d.log`. See `docs/PRIM_TRACE.md`.
- Use the diff to classify the bug as tile selection (`tpage`/`clut`/UV)
  or placement/order (positions/area/offset) before changing the renderer.
- Fix page/UV/primitive ordering, then sprites/HUD.
- Reduce remaining dirty/decode churn (partial tile updates are in place).
- Address audio thread starvation after visuals.
- Do not change validated tiling/byte-order/screen mapping.

## Key files

- `port/3ds/source/c3d_rasterizer.c` — experimental C3D backend
- `port/3ds/source/ps1_tile.h` — validated tiler
- `port/3ds/source/c3d_*test.c` — GPU tests
- `patches/psyz/0001-3ds-platform.patch` — consolidated PsyZ backend
- `docs/C3D_MILESTONE1.md`, `docs/PERFORMANCE.md`

## Primitive trace result (2026-11-16)

`prim_soft.log` and `prim_c3d.log` match for all 320 logged primitives;
the only difference is the `# backend=` header.

This proves the C3D parser is decoding the same:

- primitive order
- `tpage`
- `clut`
- UV coordinates
- vertex positions
- draw area, offset, grid and texture window

Therefore the visual patchwork is **not** a tile-selection or vertex-parsing
bug. It is a renderer-semantics problem: software composites into PS1 VRAM and
presents the selected display area, while C3D draws primitives directly to the
top screen.

The next implementation step is the documented architecture: render primitives
into a PS1-style off-screen framebuffer, clip to the draw area, then present the
selected display buffer. Do not change tpage/clut/UV parsing.

## Off-screen render-target experiment (paused)

`experiment/c3d-offscreen` contains the 512x256 PS1-style off-screen target
attempt. Results on hardware:

- target creation with a linear-RAM texture fails (`C3D_RenderTargetCreateFromTex`
  requires VRAM)
- after switching to `C3D_TexInitVRAM`, the app freezes before input/present
- removing `C3D_FrameSplit` does not change the freeze

`main` is back on the stable direct C3D renderer. A two-frame variant
(`dist/SOTN3DSGPUOffscreenTwoFrame.3dsx`) is the last isolated test for the
render-target-texture approach; if it also freezes, do not continue with this
API without a different render-target design.

### Final result: off-screen path abandoned

The two-frame variant also freezes on hardware. Both off-screen variants
therefore fail on the `C3D_RenderTargetCreateFromTex`/VRAM-texture path, while
the direct C3D build continues to run (with the known patchwork graphics).

`main` remains on the stable direct renderer. Do not continue with this
render-target-texture API without a different design (for example, rendering to
a C3D-owned color target and transferring it to a linear source texture).

### VRAM checksum trace note

The trace's `V 1` and `V 160` hashes match between software and C3D. The
`V 320` hash differs because the software rasterizer writes framebuffer pixels
into CPU VRAM while the direct C3D path does not. That is expected and is not a
page-data mismatch. The trace was also slowed by logging the 1 MB hash on every
primitive after index 320; that is fixed.

### Render-target-to-linear-transfer: also freezes

The alternative design (render into a `C3D_RenderTargetCreate` color target, end
the frame, copy it with `C3D_SyncDisplayTransfer` into a linear tiled texture,
then present) **also freezes on hardware**.

Conclusion: stop pursuing citro3d render-target textures for this renderer.
`main` stays on the stable direct C3D path. Do not build further VRAM
render-target experiments without a fundamentally different presentation
strategy.

The scissor build (`dist/SOTN3DSGPUScissor.3dsx`) correctly restricts the
image to the PS1 draw area, but the direct path still cannot reproduce PS1
framebuffer composition, so it remains visually garbled.

## Log cleanup (2026-11-17)

Removed the obsolete periodic profiling spam from the 3DS backend:

- `psx=…` primitive timing
- `raster=…` frame timing
- `audio=…` mixer timing
- the large per-frame `gpu v=…` cache diagnostic

Kept error messages and `gpu_fps=` for performance checks. The PsyZ-side
removals are captured in `patches/psyz/0003-quiet-3ds-logs.patch`.

## TODO: history-dependent performance

Observed: the same CD/load room feels slower after exploring Alchemy Lab than
when entered immediately after boot. Likely cache/state accumulation (texture
pages, palette-animation state, linear texture allocations). Deferred until the
30 fps target is reached; investigate with per-second `tex/cmds/full/part`
logging before adding cache eviction/predecode.

## Temporary HUD palette workaround

Page `0x1F` is the HUD page (`DrawHud`/HP/MP bars). In the direct-boot path
most HUD graphics are not loaded, yet palette animations still invalidated the
page and forced ~16–21 full decodes/second. Palette-only invalidation for page
`0x1F` is now skipped, which improves FPS with no visible regression because
the HUD is mostly absent.

**TODO when HUD loading is fixed:** remove this skip or replace it with
per-index/per-tile HUD updates; otherwise HUD palette animations (MP shimmer,
glow) will be stale.

## Afterimage black squares — resolved

The pending tile mask originally used 512 bits, but a 256×256 page has
**1024** 8×8 tiles. Tiles in the lower half of afterimage slots were never
decoded, and writes past bit 511 were out of bounds. The mask is now
`u64[16]` and decode iterates all 1024 tiles. Result on hardware: afterimages
correct **and** stable ~30 fps while moving. The one-tile mask dilation and
LRU eviction remain as safety measures.
