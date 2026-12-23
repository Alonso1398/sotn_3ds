# Prologue Dracula second form: corrupted background shatter tiles (2026-12-23)

Status: **fixed, hardware-confirmed, and promoted to stable
`04b6a0f75e3b`**. Renderer-only; no SOTN/psyz patch changes. Test artifact
removed; stable `dist/SOTN3DSGPU.3dsx` = `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`.

## Symptom

In the prologue fight Richter vs Dracula (`ST0`), when Dracula transitions to
his second form the background is supposed to shatter into flying 15x15 tiles
and then reveal the next background. Just before the tiles fly away they show
corrupted/garbage imagery instead of a snapshot of the current scene.

## Root cause (same family as wolf/offscreen and transition MoveImage)

`EntityDematerializeStageBg` (`src/st/st0/3D8F0.c`) implements the shatter:

1. **Step 3**: sets a temporary `DRAWENV` with:
   - clip `(0x300, 0, 0x100, 0x100)` and offset `(0x300, 0)` (VRAM page
     `0x10C`),
   - `isbg=1` black clear of that 256x256 scratch area,
   - a fullscreen raw `PRIM_GT4` sampling `tpage 0x100` or `0x104` — the PS1
     display framebuffer at `(0,0)` / `(256,0)`, 256x240 — into `(0x300,0)`.
2. **Next frame**: overwrites those primitives with 15x15 tiles sampling
   `tpage 0x10C` (VRAM `(0x300,0)`) and animates them flying away.

C3D had two gaps:

- `offscreen_area_active()` / `bounds_intersects_area()` only tested whether
  the temporary draw area's **Y** range was disjoint from the base frame. The
  dematerialize target `(0x300..0x3FF, 0..0xFF)` overlaps the base stage Y
  range (`0x14..0xE2`), so it was not recognized as offscreen at all: the
  capture/clear could be mapped to the visible viewport instead of written to
  `vram[]`, and `(0x300,0)` never received the scene snapshot.
- Even with X-disjoint offscreen detection, the CPU offscreen rasterizer reads
  textures from `vram[]`. `tpage 0x100/0x104` are PS1 display framebuffer
  pages, which the direct C3D renderer does not maintain in `vram[]`; sampling
  them returned stale bytes. The 15x15 shatter tiles then decoded that stale
  page `0x10C` — the corrupted tiles seen right before they disappear.

This is the same pattern as:
- wolf scratch target `(0x200,0x1C0)` / page `0x118`,
- Summon Spirit / transition framebuffer `MoveImage` capture,
- offscreen temporary draw areas previously mapped to the viewport.

## Fix (renderer-only, `port/3ds/source/c3d_rasterizer.c`)

- Capture both base-frame X and Y ranges (`base_area_x0/x1` in addition to
  `y0/y1`) from the frame-start `E3/E4` pair.
- Treat a temporary draw area as offscreen when it is disjoint from the base
  frame in **either** X or Y (same check in `bounds_intersects_area`). This
  newly classifies `(0x300,0)` while preserving the Y-only behavior for the
  existing scratch/hide areas. Only `3D8F0.c` uses a nonzero clip X with an
  overlapping Y range.
- When an offscreen textured quad samples the display framebuffer page
  (`tpage 0x100`/`0x104`, 15bpp at page x=0/256, y=0) and is an axis-aligned
  1:1 corner-mapped rectangle, queue it through the existing
  `C3D_ProcessFbCaptures` previous-presented-frame capture queue instead of
  rasterizing stale `vram[]` bytes. The capture supports raw copies and
  flat-colour modulated copies; clipped to the active draw area and VRAM.
- The framebuffer snapshot read/write still uses the existing PICA Morton
  tile decoding and viewport snapshot mapping, and marks the destination rect
  dirty for texture-cache invalidation. The normal offscreen `isbg` clear path
  fills the 256x256 scratch page black.
- Increased `MAX_FB_CAPTURES` 8 -> 16 to leave room for `MoveImage` captures
  in the same frame.

No SOTN/psyz patch-series changes; `tools/verify_patches.sh` remains PARITY OK
(77 patches).

## Validation

Promoted from `dist/SOTN3DSGPU-v15-DematerializeBgFix.3dsx`
(md5 `04b6a0f75e3b0f59a448e6f20e662bf2`) to stable `04b6a0f75e3b`
(`04b6a0f75e3b0f59a448e6f20e662bf2`); test artifact removed.

User hardware-confirmed 2026-12-23: the prologue Richter vs Dracula
second-form transition and background shatter now look fully correct.
Same-family effects were sanity-checked in the existing regression set
(wolf transformation / Wolf Rush, Summon Spirit, death/game-over
transition, CD-room/stage transitions, RNO2 big room).

## Related same-family effects not specifically validated yet

Other code paths also sample framebuffer pages (`0x100/0x104`) while drawing
into offscreen VRAM, e.g. cutscene photograph (`st0/3AB08.c`), RNO2 house
shader (`rno2/e_house_shader.c` / `no2_unk_34DA4.h`), NO1 effect
(`no1/unk_40E98.c`), and Olrox drool (`bo0/e_olrox_drool.c`). This test fix
covers axis-aligned 1:1 capture quads (raw or flat-shaded); scaled, warped,
gouraud, or semi-transparent framebuffer-sampling offscreen quads still fall
back to the old CPU path and may need a follow-up if they show visible
corruption.
