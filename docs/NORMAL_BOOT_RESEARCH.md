# Research: normal boot vs the direct-boot shortcut (2026-11-19)

Research-only first pass. Goal: decide whether restoring the normal boot
path fixes HUD/map/transitions, before spending time on targeted visual
fixes.

## The shortcut (exact)

`src/dra/game_handlers.c`, `HandleNowLoading()` `case Play_Init`:

```c
#if defined(SOTN3DS)
        if (g_StageId == STAGE_NZ0) {
            printf("boot: loading NZ0 stage files\n");
            g_GameStep = Play_PrepareNextStage;
            break;
        }
#endif
```

This skips the **stage-select step** of the loading/NowLoading state and
jumps straight to `Play_PrepareNextStage` for NZ0. It was added as a
fast dev boot to Alchemy Lab without navigating the debug stage select.

## What the normal path does (source trace)

- `HandleNowLoading` `Play_Reset` → `Play_Init` (stage select) →
  `Play_PrepareNextStage` → loads stage chr/prg/vh/vb (CD/sim) →
  `Play_WaitStagePrg` sets `g_GameStep = Play_Init` and
  `SetGameState(Game_Play)` at `Play_16`.
- `HandlePlay`'s `case Play_Init` then runs:
  ```c
  LoadGfxAsync(ANIMSET_DRA(1));
  LoadGfxAsync(ANIMSET_OVL(0));
  func_800EA5E4(ANIMSET_OVL(0));
  ```
  `ANIMSET_DRA(1)` is the graphic bank that fills the HUD region
  (`D_800A384C`: 128x128 at (256,800), text_item/UI), and
  `ANIMSET_OVL(0)` is the overlay's player/UI set.

## Why the earlier HUD test failed (hypotheses)

1. Adding the two `LoadGfxAsync` calls in the wrong place: they only
   queue transfers into `g_GfxLoad`; `LoadPendingGfx()` must run over
   several frames **after** `Game_Play` starts, and the banks must not be
   reset by `ResetPendingGfxLoad()`/stage transitions.
2. `func_800EA5E4(ANIMSET_OVL(0))` (which connects the overlay gfx banks)
   may be required for the overlay part of the HUD; the earlier test may
   have omitted/preceded it incorrectly.
3. Direct boot may reach `Game_Play` with a different `g_GameStep`
   history; the HUD's prim/palette engine may depend on state set during
   the normal `Play_Init`/`Play_PrepareDemo` chain, not just the loads.
4. `ANIMSET_DRA(1)` may be loaded but later overwritten by room/stage
   graphics if it is queued before `Play_PrepareNextStage` rather than
   after the stage program is loaded.

## Feasibility spike (planned / built separately)

Build `SOTN3DSGPUFullBoot.3dsx`: remove the NZ0 shortcut so the game runs
the **real** loading path. Expectation:

- the debug stage select appears (normal for direct no-save boot);
  navigate to NZ0 and press START.
- if the HUD/map/transition problems disappear, the root cause is the
  shortcut and the right fix is either:
  - keep normal loading in a separate "full boot" build, or
  - replicate the missing normal steps in a corrected short-boot.
- if the same bugs remain, normal boot does not fix them and we return to
  targeted visual fixes (transition clear color, MP blend, map data).

## Risks

- Full boot may require the title/stage-select input path and additional
  files; if it gets stuck, it is only a separate test build (stable 60
  `dist/SOTN3DSGPU.3dsx` untouched).
- Performance should be identical after load; verify 60 fps.
- HUD 0x1F palette skip (temporary) should be removed only after the HUD
  actually renders. **RESOLVED 2026-12-22**: HUD gfx loads are in place and the
  skip was removed with the red-door glow fix (`docs/RED_DOOR_GLOW_RESEARCH.md`).

## Recommendation

Run the full-boot spike and observe HUD/map/transitions. If it confirms
the hypothesis, implement a **corrected short boot** that performs the
normal Play_Init loads after stage load (so dev convenience remains), and
carry the 60 fps stable unchanged.

## Full-boot spike results (2026-11-19): title/menu renderer gaps

`SOTN3DSGPUFullBoot.3dsx` (shortcut disabled) reached the title/menu path
but exposed two independent C3D limitations:

1. **Logo / framebuffer screens are black.**
   `HandleTitle` case 100 loads a **640x256 image** directly into VRAM
   (`LoadImage` at 0,0 and 0,0x100), sets a 640x256 draw/display env and
   toggles `SetDispMask`. For 110 frames there are **no OT primitives** —
   the logo is raw VRAM. The C3D presenter only clears/draws OT prims, so
   it shows black. The software backend presents raw VRAM and works.
2. **Main menu is scaled/cropped and blinks.**
   `SetDefDrawEnv(..., 0x280, 0x100)` makes the draw/display width **640**
   (`g_3ds_disp_w` correctly becomes 640 in `Draw_SetDisplayMode`), but
   `c3d_rasterizer.c` hardcodes the PS1 256-wide → 320-centered mapping in
   `add_vertex` and in the present scissor. A 640-wide image therefore
   gets stretched/right-cropped. Blinking is the mix of raw-VRAM logo
   frames (black) and OT menu frames, plus the double-buffered 640x256
   display envs.

## Implications

- A proper normal boot needs **two renderer features**:
  a. present the raw VRAM display area (texture upload + quad) for
     framebuffer-only screens (logo/video), or a dedicated 2D path;
  b. honor `g_3ds_disp_w` / draw-area width (320/512/640) in vertex and
     scissor mapping instead of the 256→320 constant.
- Main-menu scaling (b) is a contained fix; logo (a) is a new renderer
  feature and will cost CPU/GPU per frame (need to measure; menus are
  static, so a one-shot VRAM upload per displayed frame is acceptable).
- These are **separate from the direct-boot HUD/map issue**: full boot
  does exercise the normal `Play_Init` loads, so we can still check
  HUD/map after fixing title presentation.

## Recommendation

Do not block the 60 fps gameplay work on full normal boot. Either:
1. postpone normal boot and do targeted gameplay visuals now
   (transitions, MP blend, map), or
2. take a focused pass: first fix display-width mapping (b) to validate
   menus, then implement raw-VRAM presentation (a) for logo/video.
