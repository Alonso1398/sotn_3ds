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
