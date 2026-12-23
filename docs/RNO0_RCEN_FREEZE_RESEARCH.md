# Intermittent full-system freeze between Black Marble Gallery and Reverse Castle Center (2026-12-22/23)

## Report (hardware, stable `5893861dcf75`)

Playing as **Maria** in the inverted castle:
- Saved near the center of Black Marble Gallery (`RNO0`) after the clock
  room, just before the final battle area.
- After loading the save, going **directly** from Black Marble Gallery toward
  Reverse Castle Center (`RCEN`) froze the whole 3DS.
- If the player first went to the clock room and then back toward the center,
  `RCEN` loaded fine.
- Going back from `RCEN` to Black Marble Gallery also froze.
- The regular-castle counterpart (`NO0` <-> `CEN`) was tested and works.
- No crash dump was produced (not a data abort/exception); the system was
  hard-frozen.

Later attempts to reproduce the freeze were unsuccessful. A diagnostic trace
build (`dist/SOTN3DSGPU-v15-RNO0RCENTrace.3dsx`, md5
`47764500b8e494e7d7cc95258b2bf34a`) was provided but no freeze recurred, so no
trace log of the hang exists yet.

## Current assessment

No fix has been made. This is currently an **intermittent/unreproduced**
transition hang, not a deterministic RNO0/RCEN link bug:
- normal-castle transition works;
- a retry with the same area/save did not reproduce;
- no exception dump means it is not a memory fault caught by Luma.
Likely timing-sensitive paths include audio/VAB/SPU lockup, SD/FS contention,
or a transition-state race rather than a missing stage/overlay (both `RNO0`
and `RCEN` are statically linked and their normal entry paths work).

The transition itself uses the standard warp-room path:
`D_800A245C[5]` (`NO0 -> CEN`; inverted `RNO0 -> RCEN`) outbound and
`D_800A245C[7]` (`CEN -> NO0`; inverted `RCEN -> RNO0`) return.

## Diagnostic trace build

`dist/SOTN3DSGPU-v15-RNO0RCENTrace.3dsx` (md5
`47764500b8e494e7d7cc95258b2bf34a`) is stable plus event-only `Sotn3dsTrace`
logging to `sdmc:/3ds/sotn/trace.log` (no `perf.txt` needed; truncates on
boot):
- `PLAY gs=... step=... stage=... eng=... tele=...` on any HandlePlay state
  change;
- `WARP x=... y=... def=... tele=...` when entering a warp room;
- `OVERLAY <stage> -> 0/1` in `LoadStageOverlay`;
- `SIM_LOAD id=... type=... stage=...` in `LoadFileSim`;
- `VH_WAIT`/`VB_WAIT id=...` around VAB upload waits;
- `ENGINE_INIT stage=... tele=... room=...` at `RunMainEngine` init.

The instrumentation was built from temporary source edits and reverted
afterwards; source tree is clean (`verify_patches.sh` PARITY OK, 77 patches),
stable artifact untouched.

## Next steps if it recurs

1. Reproduce with the trace build and copy `sdmc:/3ds/sotn/trace.log` (last
   lines show the last transition/load step reached).
2. Note whether HOME responds (app hang vs system/GPU lock) and whether it is
   tied to Maria / a specific save / a specific room.
3. If the log stops at `VH_WAIT`/`VB_WAIT`, investigate SPU/VAB lock state
   (audio thread deadlock) and consider adding PS/SPU state tracing.
4. If it stops between play steps or at `ENGINE_INIT`, add fine-grained
   `Play_PrepareNextStage` substep tracing (LoadStageChr/Gfx/audio) and check
   SD access retry loops.
