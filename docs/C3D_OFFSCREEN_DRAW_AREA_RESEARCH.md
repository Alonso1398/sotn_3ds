# Offscreen temporary draw areas mapped as viewport (2026-12-18)

Field reports in the same family:

- **Black square behind the HUD while walking as Alucard** — only while
  walking, gone when jumping; not seen as Richter or Maria.
- **Wolf transformation HUD duplicate** — wolf form only, same top-left area as
  the walking black square.
- **Giant warg in the Entrance background during warg death** — the dying
  warg's image briefly replaced/corrupted the background.

Hardware-confirmed fixed for walking Alucard and warg death in the promoted
stable `e438b6565321`.

## Root cause: PS1 offscreen scratch/hide draw environments

The PS1 draws into a 1024x512 VRAM, with a per-frame base `DRAWENV` set by
`PutDrawEnv` before `DrawOTag`. Temporary `DR_ENV` primitives can switch the
draw area/offset elsewhere inside the ordering table. Two game paths use this
for **offscreen** work:

1. **Alucard/wolf afterimage scratch** (`src/dra/692E8.c: func_801093C4`):
   a `PRIM_ENV` at priority `0x190` sets clip `D_800ACE60 =
   {0x200, 0x1C0, 0x3F, 0x3F}` = `(512,448) 64x64` with `ofs=(512,448)`, and
   enables `isbg` whenever `PLAYER_STATUS_UNK4000000` is set (Alucard walking /
   wolf form). The next `PRIM_ENV` at priority `0x1B0` restores the base
   `DRAWENV` via `DRAW_UNK_800`. On PS1 the background fill and any sprites in
   that range stay at VRAM `(512,448)`, completely offscreen.
2. **Warg death hide** (`src/st/no3/e_warg.c`):
   a `PRIM_ENV` at priority `0x3F` sets clip `{0, 0x100, 0x80, 0x80}` =
   `(0,256) 128x128` with `ofs=(0,256)`, `isbg=1`, and draws the dying warg
   `PRIM_GT4` at priority `0x40`; the reset env is at priority `0x41`. On PS1
   the warg body is rendered into offscreen VRAM `y=256..383` (i.e. hidden)
   while the death effect plays onscreen.

The C3D backend is not a full VRAM rasterizer: it records primitives directly
to the 320x240 3DS screen and maps the **current draw area** to the screen
viewport (`content_w()/content_h()` and `add_vertex()` subtract `area_x0/y0`).
So when a temporary `DR_ENV` made an offscreen area current, that area became
the screen viewport:

- afterimage `(512,448) 63x63` was remapped to a ~315x236 black square in the
  top-left (its `isbg` fill), and the same path explains the wolf duplicate;
- warg `(0,256) 128x128` was remapped to a full-screen giant warg.

## Fix (`port/3ds/source/c3d_rasterizer.c`, renderer-only)

- Capture the frame's base draw-area Y range from the first `E3`/`E4` pair
  after `C3D_FrameReset()` (the frame-start `PutDrawEnv`, before the OT walk)
  into `base_area_y0` / `base_area_y1`.
- In `bounds_intersects_area()`, reject primitives while the current draw
  area's vertical range is disjoint from the base frame area. Offscreen
  scratch/hide areas use `y=256..510` while the gameplay base is `y=20..226`;
  legitimate temporary clips (doors, bells, etc. at `y=20..227`) are
  unaffected and keep the existing viewport mapping.
- No changes to normal draw-area mapping, texture decode timing, or the patch
  series (renderer-only; 65 SOTN patches / 19 psyz patches unchanged).

## Validation

- **Azahar functional repro**: direct boot `stage=0x41` (Entrance NO3),
  `player=0`, stable `8746345661c8`; screenshot at 12 s (`/tmp/crop_12.png`)
  showed the black square covering the top-left scene/HUD. Same boot with the
  fix showed a clean scene/HUD at the matching frame.
- **Hardware-confirmed (2026-12-18)**: Alucard walking black square gone; warg
  death no longer leaves a giant warg in the background. Promoted to stable
  `dist/SOTN3DSGPU.3dsx` = `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5
  `e438b6565321655780ea2782a3045901`. Test build
  `SOTN3DSGPU-v15-OffscreenClip.3dsx` removed after promotion.

## Also cleared by the same change

- **Wolf HUD duplicate** shares the exact afterimage `isbg` path — user
  confirmed on hardware that wolf transformation is fixed as well
  (2026-12-18).
- **Olrox's Quarters NO2 big room full-black render** was user-tested on the
  promoted stable `e438b6565321` and is fixed too: the previously all-black
  room with a small stereo-3D strip now renders. Almost certainly the same
  class (an offscreen temporary draw area / background fill was mapped as the
  screen viewport); the exact primitive was not separately traced.

## Separate pre-existing issues logged, not covered

- Wolf transformation / Wolf Rush player sprite vanishes mid-animation (first
  frames show Alucard, then gone until the wolf appears; Wolf Rush invisible).
  Root cause found later: the offscreen `(0x200,0x1C0)` scratch target is
  intentionally rendered to VRAM for the wolf effect, but C3D only dropped
  offscreen primitives instead of rendering them to VRAM. Fixed in test build
  `ff819984a3e8` by software-rasterizing offscreen areas into `vram[]` with
  performance fast paths; see `docs/WOLF_TRANSFORM_RESEARCH.md`.
- Richter's arms disappear while standing on any stair.
