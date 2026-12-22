# Red door glow animation missing: temporary tpage 0x1F palette-skip (2026-12-22)

## Symptom & reproduction

Red doors opened/transitioned correctly, but the red glow border around a
closed red door did not animate (it stayed on one static color frame).

Reproduced in Azahar by direct-booting the Marble Gallery (`stage=0x00`) with
the existing `spawn=marble-soul` point; the red door is visible on the right
side of the room (`EntityRedDoor`, params `0x100`, position ~(248, 97)).
A temporary near-door spawn + slowed opening verified that the opening GT4
door panels were already rendering; the missing part was the animated glow
palette on the closed door.

## Root cause

A closed red door's visible art is the entity's `animSet=7` frame 1
(`D_800D3428_1`, 3 parts):
- parts 1/2 use `PAL_CC_RED_EFFECT_B` (palette `0x16D`), 16x40 strips
- part 3 uses `PAL_UNK_198` (static center)

`PAL_CC_RED_EFFECT_B` is one of the color-cycling palettes `0x160..0x16F`
animated by `func_800EA5E4(5)` (`PAL_UNK_OP3` rotation across the five
`D_800D6AD4..D_800D72D4` tables, updated every 4 frames by
`func_800EA7CC` -> `LoadClut`).

The C3D renderer still carried an old temporary workaround in
`mark_textures_dirty()` (`port/3ds/source/c3d_rasterizer.c`):

```c
if (t->tpage == 0x1F) continue;
```

Page `0x1F` is the HUD page, but the red-door glow also samples
`tpage=0x1F`. Skipping all CLUT-dirty invalidation for that page left the
decoded texture cache stuck on the palette's first frame forever. Original
research (`docs/C3D_HUD_BOOT_RESEARCH.md`) said to remove this workaround once
`Play_Init` loads the HUD gfx banks; that loading fix is already in the tree
(`Play_Init` now calls `LoadGfxAsync(ANIMSET_DRA(1))`).

## Fix (renderer-only, no patch-series change)

Removed the `if (t->tpage == 0x1F) continue;` palette-skip workaround. The
existing partial palette update path (used-index mask + tile-group pending
masks) only re-decodes the tiles whose palette indices actually changed.

## Validation

Azahar Marble Gallery (`spawn=marble-soul`):
- Closed red-door border now cycles colors across frames (red-dominant pixel
  count changes 174/176/180/181 across captures), matching the palette
  rotation; no visual regressions.
- Performance unchanged: 60 fps, `dec=1.6-2.2 ms`, `ldc=525`, same command/
  vertex counts as before.

Software reference (Marble Gallery `spawn=marble-soul`):
`dist/SOTN3DS-v15-RedDoorGlow-sw.3dsx`, md5
`26ee130f5c267655a1c790c8bba1e900` (software renderer, GPU OFF). Current SW
target needed `port/3ds/source/sw_perf_stubs.c` (zeroed C3D timing counters
referenced by shared MainGame code) to link after the profiling globals moved
into `c3d_rasterizer.c`. User confirmed the software render visually correct /
looks the same as the fixed GPU build.

Promoted from `dist/SOTN3DSGPU-v15-RedDoorGlow.3dsx`, md5
`3c673e1fd8b102314139700082b5ff9a` (69 SOTN / 20 psyz patches,
renderer-only); hardware-confirmed working fine on 2026-12-22 and promoted to
stable. Supersedes `1bdbe5d2d4862cc0b9154aaaaade3453`. Test artifacts removed.
See `docs/WORKAROUND_AUDIT_2026-12-22.md` for related old-workaround findings.
