# Maria after Shaft: dark screen at 60 fps (ending sim-loader files 14-17)

## Symptom & context

Playing as Maria (and any non-Alucard character), beating Shaft in the Reverse
Castle Center ends the run directly: `src/st/rcen/unk_1F0D8.c` sets
`D_800978B4 = 4`, `g_GameState = Game_Ending`, `g_GameStep = 0`.
(Alucard instead continues to Dracula.) The game showed a black/dark screen at
a steady 60 fps with no crash.

## Root cause

`HandleEnding()` step 1 (`src/dra/game_handlers.c`) loads the ending
images/palettes with:

```c
LoadFileSim(14, SimFileType_System); // edf.bin  (SIM_21) ending foreground
LoadFileSim(15, SimFileType_System); // edb.bin  (SIM_15) ending background
LoadFileSim(16, SimFileType_System); // c_edf.bin(SIM_16) foreground palette
LoadFileSim(17, SimFileType_System); // c_edb.bin(SIM_17) background palette
LoadFileSim(4,  SimFileType_System); // ARC_F.BIN player sprites
```

The PC/3DS sim loader (`src/pc/sim_pc.c`, `LoadFileSim`) implemented System
IDs 0..13 but had no cases for **14..17**; those fell through to
`not implemented for ID 14: sim:c:\bin\edf.bin` and returned `-1`. Step 1
retried every frame and never advanced, leaving a dark screen at 60 fps.
The PS1 disc stores those four files back-to-back in **BIN/F_END.BIN**
(90112 bytes = 0x16000):

| offset | size | file | destination |
|---|---|---|---|
| 0x00000 | 0x2000 | edf.bin | `LoadImage` -> `g_Vram.D_800ACDE0` (SIM_21) |
| 0x02000 | 0x10000 | edb.bin | `LoadImage` -> `g_Vram.D_800ACDD8` (SIM_15) |
| 0x12000 | 0x2000 | c_edf.bin | `LoadImage` -> `g_Vram.D_800ACDB8`, then `StoreImage` -> `g_Clut[2]` (SIM_16) |
| 0x14000 | 0x2000 | c_edb.bin | `LoadImage` -> `g_Vram.D_800ACDA8`, then `StoreImage` -> `g_Clut[0]` (SIM_17) |

This matches the `g_UseDisk` path in `HandleEnding` step 1
(`STAGE_PRG_PTR + 0x800 / 0x4800 / 0x5000`).

## Fix

New patch `patches/sotn-ultimate/0076-ending-files-sim-loader.patch` (patch
series 69 -> 70): implement `LoadFileSim` System cases 14..17 by reading the
corresponding slices of `disks/us/BIN/F_END.BIN` (ISO reader on 3DS) and
performing the same LoadImage/StoreImage steps as the disc path.

This fixes every ending on 3DS (all go through HandleEnding step 1), including
Maria's post-Shaft ending type 4 and Alucard's good/bad endings.

## Validation

Azahar functional test (temporary `ending=4` boot hook, removed before the
test artifact): the game now leaves the dark screen and displays the ending
cliff scene from F_END.BIN at 60 fps. The Konami FMV player remains the accepted
`func_801B9C80` stub (ending movie skipped), but ending images/palettes and
the subsequent scene/credits flow load. Hardware test pending.

Test artifact: `dist/SOTN3DSGPU-v15-EndingFix.3dsx`, md5
`01bbeca6eebc2e76d739b14e21173251` (70 SOTN / 20 psyz patches). Stable remains
`dist/SOTN3DSGPU.3dsx` md5 `40e2bfc644f64db7dec5acf184970480`.

## Follow-up hardware crash (crash_dump_00000009): SEL cutscene primitive count

After patch `0076` got past the dark screen, hardware hit a new data abort
(write, FAR `0x11`, PC `0x618db8`) inside SEL's `SetCutsceneScript`
(`src/st/sel/cutscene.c`). The USA function sets up five hidden prims
(`prim[0..4]`), then a `PRIM_GT4`, a `PRIM_G4`, and a `PRIM_TILE` = **8
primitives**, but called `AllocPrimitives(PRIM_SPRT, 7)`. The final
`prim->next` was NULL, so writing the `PRIM_TILE` fields aborted. (The PSP
variant has only four hidden prims, which is why its `7` was correct.)

Fixed in patch `0077-sel-cutscene-prim-count.patch`: request **8** primitives.
The temporary `ending=4` Azahar test now runs the ending scene without
crashing; full hardware ending/credits flow still needs confirmation.

Updated test artifact: `dist/SOTN3DSGPU-v15-EndingFix2.3dsx`, md5
`c4898cdf18f608ecb440bf1062e8b0a8` (71 SOTN / 20 psyz patches).


## Follow-up hardware crash 2 (crash_dump_00000010) + full ending/credits flow

After patch `0077`, hardware hit `crash_dump_00000010`: data abort write at
`FAR 0x4` in `SEL_EntityCutscene` (PC `0x619a94`, `str r12,[r0,#4]` with
`r0=0`). Source: `EntityCutscene` declared `RECT* rect` but never assigned it,
then wrote `rect->x/y/w/h` for every dialogue character. LTO materialised the
undefined pointer as NULL. Fixed in patch `0078` (local `RECT rect`, pass
`&rect` to `MoveImage`, matching PSP).

Azahar then progressed to the ending scene but showed no dialogue text and
all credits glyphs as `?`:
- **Patch `0079`**: SEL `cutscene.c` still used raw PS1 pointer arithmetic
  (`ptr + 0x100000`) in `CSOP_SCRIPT_SWITCH` / `SCRIPT_UNKNOWN_15` /
  `LOAD_PORTRAIT` instead of `CS_PTR()`, and `stage_sel.c` never registered
  SEL ending data with `CutscenePcAlloc`. Now uses `CS_PTR` and maps
  `cutscene_endings` (0x8018B304, 0x946 bytes), `D_8018BC4A`, `D_8018BC50`,
  `cutscene_credits` (0x8018BC54, 0x7B0 bytes), and portraits
  `gfx_portrait_alucard/maria/richter` (0x8018F9A8 / 0x80190728 / 0x801914A8,
  0xD80 each).
- **Patch `0080`**: `F9A8.c` excluded SEL ending portrait arrays under
  `HARD_LINK`; include them so mapping resolves and `LOAD_PORTRAIT` loads the
  real portraits.
- **Patch `0081`**: `func_801B78BC(char)` on `VERSION_PC` forced `jCh='A'` for
  every character, so `text12` rendered every credits glyph as `?`. Map raw
  ASCII to private `0x8700|ch` form (space still NULL for layout).

Azahar ending=4 test after 0078-0081: ending scene transitions into the
credits roll and displays real text (`CASTLEVANIA / SYMPHONY OF THE NIGHT`)
at 60 fps without crashing.

Promoted from `dist/SOTN3DSGPU-v15-EndingFix3.3dsx`, md5
`dfbd51f8d4a50706edcd10494bb0b564` (75 SOTN / 20 psyz patches), after user
hardware confirmation: Maria's post-Shaft ending plays from the cliff scene
through the credits rolling with real (not `?`) credit text. Test artifact
removed; stable supersedes `40e2bfc644f64db7dec5acf184970480`.
