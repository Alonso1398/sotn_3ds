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
  actually renders.

## Recommendation

Run the full-boot spike and observe HUD/map/transitions. If it confirms
the hypothesis, implement a **corrected short boot** that performs the
normal Play_Init loads after stage load (so dev convenience remains), and
carry the 60 fps stable unchanged.
