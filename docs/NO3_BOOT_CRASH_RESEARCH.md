# Research: full-boot load-screen crash (all characters) — 2026-11-19

Crash dump `crash_dump_00000000.dmp` decoded:

- PC `0x00132268` → `UpdateGame` (LTO blob) →
  `mods/sotn-ultimate/src/menu/game_handlers_mod_balance.h` — the mod's
  per-frame patchers `ModApplyBalance` + `ModApplyDubText`.
- **data abort, Permission (page), WRITE to 0x26fd48** — inside the
  unnamed `.rodata` string-literal region (last symbol before:
  `spu_gauss_tbl` @0x26d4c4; next: `depthFmtSizes` @0x275510).
- `r0 = 0x52414E35` = ASCII bytes — text data mid-copy.

## Root cause

`ModApplyDubText` ("the chosen dub's menu text is written over the string
every frame of play", by design on PC where the whole ELF is writable):

```c
d = t->e[i].dst;        // pointer INTO a string literal
s = t->e[i].src[psp];
while (n--) *d++ = *s++; // writes .rodata!
```

`dst` targets are resolved at character-select time (`2C048_mod_player_select.h`:
`t->e[i].dst = *ModTextSlot(...)`) — either name fields in the defs tables
(writable `.data`, fine) or **`g_MenuStr[]` string literals, which on the
3DS are in read-only `.rodata`** → permission fault on the first gameplay
frame.

Why it never crashed in the old direct-boot builds:
`g_ModDub.text.magic` is only initialized by the mod's character-select
screen. Direct boot never ran it, so `ModApplyDubText` returned early
(`magic != MOD_DUB_TEXT_MAGIC`). The full boot goes through character
select → magic set → the patcher activates → crash on the first frame of
Game_Play (right after the NowLoading screen). Character-independent:
Alucard, Richter and Maria all crash for the same reason.

Also cleared by the dump:
- `ModApplyBalance` targets (`g_EquipDefs` 0x2870e4, `g_EnemyDefs`
  0x289f34, `D_800B0188` 0x2aad54) are all writable `.data` — fine.
- NO3 module, rooms (byte offset 0x90 = room 18 of 34), forest spawn
  teleport `{16,132,0x90,NO3,NO3}` — all valid; the NO3 linking work is
  correct and stays.

## Fix options (work mode)

A. **Quick and safe**: `#if defined(SOTN3DS)` early-return in
   `ModApplyDubText`. Gameplay unaffected; the menu text simply stays at
   its initialized variant instead of live-swapping per dub choice.

B. **Proper**: writable string-mirror init on 3DS at boot — copy each
   `g_MenuStr` (and any defs-name) string the dub text patches into a
   static writable pool once, repoint the pointers, then let
   `ModApplyDubText` run normally. Keeps full mod behavior.

C. Restructuring `g_MenuStr` from pointer-array to char arrays — heavy
   decomp surgery, not worth it.

Recommended: A now to unlock the entrance for testing, B as the follow-up
for full mod fidelity.

## Work-mode status

- **Option A applied**: `ModApplyDubText` early-returns on SOTN3DS
  (`patches/sotn-ultimate/0032-skip-dubtext-write-on-3ds.patch`).
  Test build `dist/SOTN3DSGPUFullGame.3dsx`.

### Polish plan (Option B — writable string mirror)

Goal: full dub-text behavior on 3DS without rodata writes.

1. At 3DS boot (before Game_Play is reachable, e.g. in
   `game_main.c` after `InitGame` or a `SOTN3DS` hook in
   `InitPlatform`), build the mirror:
   - For every `g_MenuStr[0..110]` entry: copy the string into a static
     writable pool (`char g_MenuStrMirror[110][MAX]`) and repoint
     `g_MenuStr[i]` to the mirror slot. Same for any defs-name fields
     the dub table patches (walk `mod_dub_text.h` entries: tables
     0..3 = equipDefs/accessoryDefs/enemyDefs/relicDefs name fields —
     copy each target string once and repoint the field).
2. Guard with `#if defined(SOTN3DS)`; call once. After that,
   `ModApplyDubText` writes land in the mirror (writable) and the chosen
   dub's menu text updates live exactly as on PC.
3. Memory: ~110 strings x <=32 bytes + defs names, a few KB static —
   negligible.
4. Validation: choose each dub at character select, check the pause
   menu's text rows update per choice; check no crash over minutes.

Steps to keep in mind: the mirror must exist before the first
Game_Play frame; the repoint must not break other readers (same content,
same pointers' semantics).

## Crash #2 (after the dub-text fix): g_ModGfxBanks PS1 pointers

Dump `crash_dump_00000001.dmp`:

- PC `0x00126ad4` = `LoadGfxAsync` (`4AEA4.c:70`, `gfxBank->kind`), from
  `HandlePlay` `Play_Init` (`LoadGfxAsync(ANIMSET_OVL(0))`).
- FAR `0x801805A4`, read fault.
- Disassembly: `gfxId=0x8000` → `r1 = g_api.o.gfxBanks[0]` = **0x801805A4**
  → deref fault. r3 resolves to `g_ModGfxBanks`
  (`src/st/no3/mod_sconce.h:153`).

### Why

`MOD_SATURN`/`MOD_SATURN_CASTLE` are **always on** for US builds
(include/game.h, unless NO_MOD_ULTIMATE), so NO3's `g_Overlay.gfxBanks` =
the mod's `g_ModGfxBanks`. That table intentionally holds **raw PS1
addresses of the retail overlay's gfx banks** (0x801805xx region): the mod
was designed for targets that map the loaded overlay at 0x80180000 (real
PS1 / emulator builds). A native port (3DS) has no such mapping → first
deref faults. Note: our local PC build is **vanilla**
(tools/pc_baseline.py builds with NO_MOD_ULTIMATE), so this table was
never exercised natively before — the 3DS full boot is its first native
user.

Same pattern in three stages: `src/st/{np3,no3,rno3}/mod_sconce.h`
(gfxBanks, spriteBanks, cluts all with retail PS1 pointers + the mod's
own native splices: sconce bank at gfxBanks[8], sconce sprites at
spriteBanks[13], the moved save-room picture at [14], sconce cluts).

### The native equivalents exist 1:1

Retail NO3 gen tables (`src/st/no3/gen/graphics_banks.h`):
`gfxBanks[] = {no3_gfxbank_0, no3_gfxbank_2, no3_gfxbank_3, no3_gfxbank_4,
no3_gfxbank_5, no3_gfxbank_1, no3_gfxbank_6, bank_0(x13)}`.
The mod's PS1 addresses map in the same order:
0x801805A4=bank_0, 0x801805D8=pos1(bank_2), 0x8018061C=bank_3,
0x8018066C=bank_4, 0x8018068C=bank_5, **0x801805B8=pos5(bank_1, the JP
title bank — matches native gfxBanks[5]=no3_gfxbank_1)**,
0x801806D0=bank_6. So a native mod table = retail native order with the
mod's own splices.

### Fix plan (work mode)

For each of no3 / np3 / rno3 (their own retail gen tables):

1. In the sconce header (SOTN3DS-guarded, or better: a new
   `*_mod_tables_native.h`), define:
   - `g_ModGfxBanksNative[]`: retail native bank order with
     `g_ModSconceBank` at index 8.
   - `g_ModSpriteBanksNative[]`: retail native sprite banks (gen
     sprite_banks.h arrays) with the mod's native splices at 13/14.
   - `g_ModClutsNative[]`: retail native cluts with the sconce palettes.
2. `header.c`/`header_mod_shaft.h`: under SOTN3DS point
   `MOD_GFX_BANKS/MOD_SPRITE_BANKS/MOD_CLUTS` at the native tables.
3. Validate: boot → NO3 forest: sconce sprites in the shaft, save-room
   picture, JP title bank (bank index 5) reachable via the ANIMSET_OVL
   loads; no further PS1-address faults (grep the ELF for 0x8018 refs in
   the mod headers afterwards to confirm nothing else derefs them).
4. Note for other mod tables: `g_ModRooms/g_ModRoomsLayers` are
   generated native C structs (no PS1 pointers) — fine. Any other
   mod-castle stage with PS1-pointer tables should get the same
   treatment when its stage is linked (rg '0x8018' in mods/ found only
   the three sconce tables + mod_tables.ts disc-builder inputs).

## Crash #2 fix applied (2026-11-19)

`patches/sotn-ultimate/0033-no3-native-mod-gfxbanks.patch` +
`header.c`/`stage_no3.c` changes:

- `g_ModGfxBanksNative[20]` (global, in no3/header.c TU): filled at
  module start from the retail native `gfxBanks[]` with slot 8 =
  `g_ModSconceBank` (the only difference vs the PS1-pointer mod table).
- `header_mod_shaft.h` points `MOD_GFX_BANKS` at the native table on
  SOTN3DS.
- Sprite/clut mod tables were verified already-native for NO3 — no
  change needed.
- Remaining: np3/rno3 need the same treatment **when those stages get
  linked** (same sconce table pattern, different retail banks).

Test build: `dist/SOTN3DSGPUFullGame2.3dsx`.

## Crash #3 (Richter): RicInit writes the MOD_RO sprite table

Dump `crash_dump_00000003.dmp`: PC `RicInit` (`src/ric/pl_main.c:137`),
WRITE fault into `g_ModSpriteBanks` (`.rodata`). RicInit installs
Richter's sprite banks at `g_api.o.spriteBanks[0x10..0x13]` — the mod
table is MOD_RO (read-only) while the retail table is writable data.

Fix: `g_ModSpriteBanksNative[24]` + `g_ModClutsNative[1]` (writable),
filled in ModGfxBanksNativeInit; overlay points at them on SOTN3DS.
`dist/SOTN3DSGPUFullGame3.3dsx`.

Maria still needs her player module linked (USE_PLAYER_MARIA,
pl_maria.c + src/maria/*) — separate task. Alucard's new game goes
through the ST0 prologue (Richter) first; a saved Alucard game in the
Alchemy Lab is the cleanest test path.

## Crash #4 (save load, OLD build): subWeapon out of range

Dump `crash_dump_00000004.dmp` (made BEFORE the RicInit/writable-tables
fix, so possibly superseded): PC `func_800EB4F8.constprop` (LoadTPage
wrapper, `4AEA4.c:313`) from `DrawHudSubweapon` (`5F60C.c:1369`), read
fault at `0x06dc0005` with `r0=r4=0x06dc0004`.

`DrawHudSubweapon` calls
`func_800EB4F8(D_800C52F8[g_Status.subWeapon], ...)` **before** any
`subWeapon != 0` check. `D_800C52F8` has 11 entries and is immediately
followed in memory by `g_GfxEquipIcon` (image bytes) — an out-of-range
`subWeapon` reads icon data as a pointer; `04 00 dc 06` bytes ==
`0x06dc0004` matches equip-icon pixel data. So the **loaded save produced
an out-of-range `g_Status.subWeapon`** (save made on an early test
build; mod save magic migration and 3DS save buffer handling are
suspects — SAVE_DATA_PTR is a literal PS1 address on US).

To re-verify on the current build:
1. load the old save on `SOTN3DSGPUFullGame3` — if it crashes, dump.
2. make a FRESH save (save room) on the current build and load that:
   distinguishes old-save format vs a live load-path bug.

## Room transitions + old-save crash follow-up (2026-11-19)

### Room transitions loading the same stage (fixed)

CD-room crossings call the walk-out state machine (`func_800E414C`):
cases 2/3 load the destination stage (`D_8003C710`) only under
`g_UseDisk != 0` — and **nothing on the 3DS set `g_UseDisk`** (bss 0).
The PC sets 2 (sim target). With 0 the walk-out cases skip the
destination load and the game re-enters the current stage's next room.

Fix: `game_main.c` sets `g_UseDisk = 2` at boot (matches the PC sim
target; the ISO-backed sim/CD layers already worked). This activates the
CD-based stage loading flows (CdFile_Sel/StageChr/... through the game's
own state machines) — the real console path.

### Old-save subWeapon crash (guarded + diagnosed)

`DrawHudSubweapon` indexes the 11-entry `D_800C52F8` with
`g_Status.subWeapon` before any check. Added an SOTN3DS clamp +
diagnostic print. If the print fires on loading the old Alucard save,
the save data from the early builds holds a bad subWeapon (fresh saves
on current builds load fine — verified with Richter). Next step then:
save-format audit (`save_mgr.h` magic/migration) or simply accept that
pre-fix saves are invalid.

Build: `dist/SOTN3DSGPUFullGame4.3dsx`.

## CD-room stage transitions (fix 2, replaces g_UseDisk=2)

`g_UseDisk = 2` (previous attempt) crashed at boot in the title's CD init
(null call via the partially-stubbed CD dispatch on 3DS) — reverted.

Real mechanism (source study):
- The teleport table's 4th field is `unk6` (current stage), the 5th is
  the DESTINATION. NO3's CD room (16,36) -> teleport 13 -> NZ0;
  NZ0 has NO teleport back to NO3: the return goes through the
  **walk-out state machine** `func_800E414C`, whose cases 2/3 act only
  under `g_UseDisk != 0`. With 0 the commit step was skipped and the
  boundary lookup fell into an adjacent same-stage room.
- The in-game stage-change path (`func_800F0CD8` i>1, boss teleports,
  the library-card specials) all do:
  `D_8006C374 = <teleport index>; g_GameStep = Play_PrepareNextStage;`
  and that flow works on the sim path (native module open + loads).

Fix (SOTN3DS): in `func_800E414C` cases 2/3, under `!g_UseDisk`:
- commit (walked past 0x78/0x88): `D_8006C374 = D_8003C708.zPriority;
  g_GameStep = Play_PrepareNextStage; unk2 = 0;`
- changed mind (walked back): just `unk2 = 2` (the sim path never
  unloaded the current stage).

`HandlePlay`'s PrepareNextStage resolves the destination via
`func_800F16D0()` (D_800A245C[zPriority].stageId) and the arrival via
`func_800F14CC` (same teleport's x,y,roomId) — the same proven flow as
the new-game and library-card transitions.

Build: `dist/SOTN3DSGPUFullGame5.3dsx` (also includes the subWeapon
clamp; g_UseDisk stays 0).

## Room-transition trace result + new symptoms (2026-11-19 night)

`SOTN3DSGPURoomTrace.3dsx`, Alchemy Lab -> Entrance crossing:

- `SNR` lines SPAM continuously (every frame) — SetNextRoomToLoad
  runs while the player stands at/near a boundary, retrying each frame.
  The spam itself says the boundary check keeps failing/retrying —
  consistent with "transition triggers from the middle of the room":
  the boundary condition is being evaluated in the WRONG room context.
- User report: transitions trigger from the middle of the CD room
  (last build), i.e. the boundary condition fires too early — the
  room the player is IN (def) doesn't match the room whose edges are
  being checked. Suggests `D_801375BC.def` / the room geometry is off
  by one room at commit time, OR the padSim walk-out state ran with
  stale flags.
- The spam makes photos unreadable; next trace must print only on
  CHANGE (dedupe identical consecutive lines), and the per-frame
  diagnostic counters should be quieted (user request: remove the
  fps/phase log spam for the diagnostic builds).

TODO next session (work mode):
1. Quiet the budget/phase prints behind a compile flag
   (`SOTN3DS_VERBOSE`), default off; keep one fps line if wanted.
2. Dedupe the room trace; also print `D_801375BC.def` room coords +
  `PLAYER.posX/Y` when the trace fires.
3. Re-run the lab->entrance crossing and capture the exact first
   SNR/CD8 sequence.

## Diagnostics cleanup + walk-out revert (2026-11-19 night, final)

Per user request, at session end:

- All diagnostic prints removed (NL/CD traces, phase timers, SNR/CD8
  room trace, module/VAB/LoadPc traces, budget line). Only `gpu_fps=`
  remains (plus the boot-time `MainGame:` lines, pre-existing).
- The func_800E414C case 2/3 SOTN3DS hooks **reverted to retail** —
  they caused the "transition from the middle of the CD room" bug (the
  commit threshold fires immediately when entering from the left, since
  player screen-x starts small). CD-room crossings return to the
  previous known-wrong behavior (wrong same-stage room); the real
  mechanism still to be diagnosed next session with the deduped trace.
- Kept: subWeapon clamp (silent), native gfx/sprite/clut tables, all
  crash fixes.

Build: `dist/SOTN3DSGPUFullGame7.3dsx` — the clean full-boot build.
Note: the earlier FullGame5/6 "crashes at boot" were the un-reverted
g_UseDisk=2 (missed the cp step); FullGame6/7 have it properly at 0.

## Hard data on the CD-room bug (2026-11-19, after user hints)

User reports (new):
- Alucard saves from the debug builds DO load now; the character cannot
  swing the sword (input/animation issue, not a load crash). Many visual
  glitches disappeared -> they were artifacts of the forced/partial loads.
- CD-room crossings: destination MUSIC and destination TILES load, but
  the ROOM is one of the current area. Only Entrance -> Alchemy Lab is
  correct; the reverse is not.

Data extracted from the repo tables (no hardware needed):

1. `D_800A245C` has 145 entries. Entry 13 is
   `{752,132,0x50, STAGE_NO3, STAGE_NZ0}` = Entrance -> Alchemy Lab
   (source, dest). **There is NO entry with source STAGE_NZ0 and
   destination STAGE_NO3.** The reverse trip exists only through the
   walk-out machine `func_800E414C`.

2. NZ0's three CD layers (`src/st/nz0/gen/layers.h` 69-71) are:
   - `{21,26,21,26,0x41} zPriority 0x16` -> teleport 22 -> NO0
   - `{4,28,4,28,0x40}  zPriority 0x17` -> teleport 23 -> DAI
   - `{17,36,17,36,0x41} zPriority 0x15` -> teleport 21 -> NP3
   NO3's CD layer: `{17,36,...}` -> zPriority = 13 -> NZ0 (matches
   entry 13). Confirms the zPriority==teleport-index rule.

3. **No room in nz0/no3 has `tilesetId == 0xFF`.** So the
   `func_800F0CD8` -> `SetNextRoomToLoad` -> "teleport room" branch
   never fires; entering a CD room is a NORMAL room load, and stage
   changes must come from `func_800E414C` (the walk-out machine).

4. `func_800E414C` with `g_UseDisk == 0`:
   - case 0 runs fully (sets D_8003C710=dest stage, D_8003C712=src
     stage, plays SET_UNK_80, stops music, sets the demo pad walk)
   - case 1 sets `g_LoadOvlIdx = D_8003C710` (destination!) and
     `unk2 = 2`, but skips the CD load
   - case 2 breaks immediately
   With `g_UseDisk != 0` case 2 does the CD stage load and then
   `unk2++` -> case 3 (the "changed my mind" reload of D_8003C712).

   NOTE: case 0 also runs `func_800EA538(1)` (graphics teardown) and
   stops the music, so with g_UseDisk==0 the machine leaves the game in
   a half-torn-down state -> plausibly explains "destination music/
   tiles, current room" (the destination stage id is committed in
   D_8003C710/g_LoadOvlIdx while the room in D_801375BC.def is still
   the CD room's own, of the current stage).

Trace build prepared: `dist/SOTN3DSGPUCdTrace.3dsx` (uncommitted
instrumentation, deduped prints):
- `CDT enter/case0/case1 a= b= c= useDisk unk2 flags zP ovlIdx s710 s712 stage step`
- `CDT cd8 ret= tileset= layout= stage=` (room-boundary commit)
- `CDT arrive stage= tp= off= rect= tileset= layout= rooms=` (arrival room)

Next: reproduce one Alchemy Lab -> Entrance crossing and read the
`CDT` lines. If `case 1` prints `useDisk=0 ovlIdx=<NO3 index>` and then
`cd8 ret=1 ... stage=<NZ0>` we have proof the machine commits the
destination stage id but the load never happens; the fix is then to
make the `!g_UseDisk` path do the sim equivalent of the CD load
AT THE WALK-OUT (not on entering the room, which was the mid-room bug):
i.e. only after the player has actually crossed the room boundary
(use the func_800F0CD8 boundary success signal, not the x threshold).

## Fix attempt: boundary-crossing commit (patch 0034)

Insight that made the fix possible: retail's CD room only *preloads*
(destination graphics via `g_LoadOvlIdx = D_8003C710`, and a CD seek with
the 0x8000 flag); the walk-out machine never changes rooms itself. The
stage swap in retail comes from the CD load finishing. A native target
has no CD, and there is no neighbouring room in the current stage's
table behind a CD room, so walking out used to just load the next room
of the same stage.

`patches/sotn-ultimate/0034-cdroom-walkout-native-commit.patch`:
in `func_800F0CD8`'s left/right boundary branches, when the walk-out is
in progress (`D_8003C708.unk2 != 0`) and the player crosses the CD
room's own exit boundary, return `D_8003C708.zPriority + 2`. The caller
already handles `i > 1` as a warp: `D_8006C374 = i - 2; g_GameStep =
Play_PrepareNextStage;` — the same platform-agnostic path used by the
new game, the library card and the boss teleports. The arrival room and
position come from the same `D_800A245C` entry via `func_800F14CC`.

Key difference from the earlier failed attempt: the trigger is the real
boundary crossing, not retail's CD preload threshold (posX < 0x78 /
> 0x88), which is mid-room and produced the "transition from the middle
of the room" bug.

Test build: `dist/SOTN3DSGPUCdFix.3dsx` (includes the deduped `CDT`
trace, ~4 lines per transition).

## Boundary hook reverted; SD-log trace instead (2026-11-19, later)

`0034`'s boundary commit BROKE the one direction that worked (Entrance ->
Alchemy Lab), so it was reverted in the build tree before handing out a
build (`0034` stays in patches/ but must not be applied until the real
mechanism is known - see below). Lesson: we still do not know how the
working direction performs its stage change, and guessing cost a round.

Why the working direction is a mystery: for NO3's CD room (17,36) the
room table has a neighbour at (18,36) (room 15) and beyond, so retail's
walk-out cannot be what swaps the stage on the sim path either - yet it
works today. The new trace answers this directly (it logs every
g_GameStep / g_StageId change, so the step chain used by the working
transition will be visible).

`port/3ds/source/cdtrace.c` (new, committed): `Sotn3dsTrace()` appends
deduplicated lines to `sdmc:/3ds/SOTN3DS/trace.log` (truncated once per
boot). Trace call sites in `src/dra/game_handlers.c` and
`src/dra/5087C.c` (build tree, uncommitted):
- `CD step=.. stage=.. chr=.. unk2=.. flags=..` on every game-step or
  stage change
- `CD enter/case0/case1 a=.. zP=.. ovlIdx=.. s710=.. s712=..` from
  `func_800E414C`
- `CD cd8 ret=.. tileset=.. layout=.. pos=(..) tile=(..) unk2=.. flags=..`
  on every room-boundary commit decision
- `CD arrive stage=.. tp=.. off=.. rect=(..) tileset=.. layout=..`

Test build: `dist/SOTN3DSGPUCdTrace3.3dsx` (no gameplay changes vs
FullGame7; hook reverted).

### Mod's new areas and CD rooms (relevant to the fix)

The Ultimate mod's two new areas use the same convention, so any fix must
generalise (it does if it keys off zPriority):
- `src/garden/gdn/gen/layers.h`: CD layers (3,44) zPriority 0x84 and
  (3,45) 0x85 -> teleports 132 (GDN->NP3) / 133 (GDN->NP3 entry)
- `src/prison/prs/gen/layers.h`: (27,36) 0x8A -> 138 (PRS->NO0), and
  (36,34) 0x88 -> 136 (PRS->NO4)
- `D_800A245C[132..144]` are the mod's teleports (entries written with
  explicit `index * 8` room offsets).
So the new areas' CD rooms are params 0x40/0x41 with zPriority = teleport
index, exactly like retail.

## ROOT CAUSE of the CD-room / stage-transition bug (2026-11-19, late)

### What was wrong in my earlier analysis

`RoomLoadDef` is `{tileLayoutId, tilesetId, objGfxId, objLayoutId}` -
**tileLayoutId comes FIRST**, not last. Every earlier decode of the room
tables used the wrong field, which is why "no room has tilesetId 0xFF"
and "the walk-out machine is the only path" looked true. It was not.

### The actual mechanism

A stage transition (except boss teleports and scripted warps) goes
through a **warp room**: a 1x1 stub next to a CD room whose
`tileLayoutId` is not a layer index but an index into `D_800A245C`;
`func_800F0CD8` sees it and does
`D_8006C374 = def->tileLayoutId; g_GameStep = Play_PrepareNextStage;`
(the same path as new game / library card). `func_800F14CC` then places
the player via the same teleport entry. The CD room next door
(`0x40`/`0x41` layer) is only the preload corridor.

### The marker mismatch

- Retail stage tables mark warp rooms as `tilesetId = 1`,
  `objGfxId = 0`, `objLayoutId = 0` - verified in EVERY stage table in
  the repo (st/are, cat, cen, chi, dai, lib, mad, no0..no4, np3, nz0,
  nz1, np3, rno0.., rnz0, rnz1, rtop, rwrp, top, wrp, bo1, bo4, mar,
  rbo0/3/4/5/7). No other room in any table has tilesetId 1.
- The decomp's check (and the Ultimate mod's generated room tables,
  `mods/sotn-ultimate/tools/gen_mod_rooms.py`: `[x, y, x, y, tp, 0xFF,
  0, 0]`) use `tilesetId = 0xFF`.

So stages whose tables the mod regenerates (NO3 = Entrance, NO0, NO4,
NP3, WRP and the inverted ones) used the warp path and worked, while
every stage still on a retail table walked into the stub, whose
`tileLayoutId` (a teleport index) resolved to a random layer of the
SAME stage: "destination music and tiles, room of the current area".

This also explains why the patch 0034 boundary hook "did nothing":
`D_8003C708.flags` was fine but the player never reached a boundary -
the warp stub is *inside* the map and the walk-out machine had already
handed over.

### Fix

`patches/sotn-ultimate/0035-retail-warp-room-marker.patch`: accept both
markers (`tilesetId == 0xFF`, or `tilesetId == 1 && objGfxId == 0 &&
objLayoutId == 0`) in `SetNextRoomToLoad` and in `func_800F0CD8`'s
commit. No other behaviour changes.

Test build: `dist/SOTN3DSGPUWarp.3dsx` (trace to
`sdmc:/3ds/SOTN3DS/trace.log`, nothing on screen).

## The log proved the mechanism; missing stage overlays are the rest (2026-11-19)

`trace.log` (build `SOTN3DSGPUWarp`) shows the transitions DO warp now:

```
CD cd8   ret=1 tileset=ff layout=0d stage=41 pos=(-1,132) tile=(17,36)  <- NO3 warp room
CD step=5 stage=0c ...                          <- NZ0 loads
CD arrive stage=0c tp=13 off=0050 rect=(14,36,16,36)   <- NZ0 room 10, correct
CD cd8   ret=1 tileset=ff layout=15 stage=0c pos=(257,132) tile=(17,36) <- NZ0 warp room
CD step=5 stage=07 ...                          <- NP3 (Entrance)
CD arrive stage=07 tp=21 off=0078 rect=(12,35,12,36)   <- WRONG: this is NZ0 room 15
```

The last line is the smoking gun: `g_StageId` became 0x07 (NP3) but the room
was resolved in **NZ0's** table, because only `sel`, `nz0` and `no3` stage
modules were linked into the executable. `Psyz_ModuleOpen("np3")` fails,
`g_api.o` keeps the previous stage's overlay, and the player gets a valid
room of the *previous* area at the destination's coordinates - the
"destination music and tiles, room of the current area" report. NO3 -> NZ0
always worked because both are linked.

So after 0035 (warp marker), the remaining work is **linking the stage
modules**, exactly like NO3 earlier.

### NP3 linked (commit e7d9b0d)

- `port/3ds/game_sources.cmake`: `GAME_SOURCE_FILES_STAGE_NP3` (all
  `src/st/np3/*.c` except `st_init_psp.c`, plus `gen/rooms.c`,
  `gen/sprites.c` and the US layout tables `gen/us/e_laydef.c`,
  `gen/us/e_layout.c` - NP3 keeps those in a `us/` subdir).
- `src/st/np3/stage_data.c`: `#include <gen/...>` -> `"gen/..."` (same
  fix NO3 needed).
- `src/pc/stages/stage_np3.c`: `PatchSlograPalettePc()` writes into
  .rodata; skipped on SOTN3DS (the native loader reads exact sizes).
- `stage_dup_syms.cmake`: +93 symbols found by the linker (NP3 vs
  NO3/NZ0), plus the mod tables (`g_ModRooms`, `g_ModRoomsLayers`,
  `g_ModLayers`, `g_ModLayerEmpty`, `g_ModSpriteBanks`, `g_ModCluts`,
  `g_ModGfxBanks`, `g_ModSconceBank`, `g_ModShaftFg`, `g_ModShaftBg`) so
  each statically-linked stage keeps its own copy.
- `3ds_module.c`: `{"np3", NP3_ModuleStart, NP3_ModuleStop}`.

Build: `dist/SOTN3DSGPUNP3.3dsx`.

### Still to link (same recipe, in reach order)

NO0 (Marble Gallery), NO4 (Caverns), WRP, DAI (Royal Chapel), LIB, TOP,
NO1, NO2, NZ1, ARE, CEN, CAT, CHI, MAD, DRE + the mod areas PRS/GDN
(`mods/sotn-ultimate/src/prison|garden/*`) and the boss overlays
(BO*/RBO*/MAR). The dup-sym loop is scripted: build, collect
"multiple definition of `X'", append to STAGE_DUP_SYMS, rebuild.

## NP3 crash on arrival: PS1-pointer gfx banks (patch 0033 pattern again)

`crash_dump_00000007.dmp` after Alchemy Lab -> Entrance: data abort,
FAR = 0x80180558, pc = LoadGfxAsync (src/dra/4AEA4.c:70), lr = UpdateGame.

Same class as the NO3 sconce crash: NP3's `g_Overlay.gfxBanks` points at the
mod's `g_ModGfxBanks` (src/st/np3/mod_sconce.h), a table of raw PS1 overlay
addresses (0x80180558 is its first entry), so the first `LoadGfxAsync` on
the new stage dereferences an unmapped address.

Fix (same shape as patch 0033 / commit 5714e47):
- `src/st/np3/header.c`: native writable `g_ModGfxBanksNative[20]` filled from
  the retail `gen/graphics_banks.h` `gfxBanks[]` with slot 8 = the mod's
  shaft sconce bank, plus writable copies of the mod's sprite-bank (24) and
  clut (1) tables; `MOD_GFX_BANKS`/`MOD_SPRITE_BANKS`/`MOD_CLUTS` macros pick
  them on SOTN3DS.
- `src/pc/stages/stage_np3.c`: call `ModGfxBanksNativeInit()` in
  `Psyz_ModuleStart` before the overlay memcpy.
- `stage_dup_syms.cmake`: `g_ModGfxBanksNative`, `g_ModSpriteBanksNative`,
  `g_ModClutsNative`, `ModGfxBanksNativeInit` (per-stage copies).

Build: `dist/SOTN3DSGPUNP3b.3dsx`.

## All-stage link pass (2026-11-19, late) - build SOTN3DSGPUAllStages.3dsx

Goal: every transition must find its destination overlay, so the
executable now statically links as many stages as this tree can build.

### Infrastructure (port/3ds)

- `CMakeLists.txt`: `SOTN3DS_LINKED_STAGES` drives both
  `target_sources()` and the per-stage symbol renaming; the four
  hand-written stage blocks are gone.
- Per-source `INCLUDE_DIRECTORIES` = the stage's own directory, so
  `#include <gen/...>` / `"gen/..."` resolve inside the stage and cannot
  cross-wire between stages (the old global `src/st/nz0`, `no3`, `sel`
  include dirs were removed for this reason).
- `game_sources.cmake`: one `GAME_SOURCE_FILES_STAGE_<NAME>` per stage,
  generated as: all `src/st/<st>/*.c` except `*_psp.c`, `st_init*.c`
  and (for stages whose PC wrapper already defines it)
  `cutscene_data.c`; plus `gen/*.c` and `gen/us/*.c`.
- `src/pc/stages/stage_<st>.c`: wrappers created for the stages that had
  none (no1, top, nz1, rno1, rlib, rcat, rno2, rdai, rare, rtop, rnz0,
  rnz1); rno0/rno3/rno4's old stub wrappers regenerated, because their
  real sources are compiled now (the entity stubs collided).
- `stage_dup_syms.cmake`: +~120 symbols found by iterating the linker,
  minus the double-prefixed entries that iteration produced (a symbol
  already carrying a stage prefix must not be renamed again). The mod's
  `g_Mod*` tables and the `g_Mod*Native` copies are per stage.
- `3ds_module.c` registry: one entry per linked stage (weak externs).

### Build-tree source fixes needed to compile the batch

- `src/st/{no1/unk_36490.c,rno1/e_weather.c}`: `PrimLine(prim) =
  PrimLine(prim)->next;` (assignment to a cast, clang error) ->
  `prim = (Primitive*)PrimLine(prim)->next;`.
- `src/st/nz1/bossfight.c`: `UNUSED` after the declarator.
- `src/st/{dre,rtop}/e_init.c`: local `static EInit __unused__` renamed
  (`__unused__` is a reserved name that clang rejects here).
- `src/st/np3/stage_data.c`: `#include <gen/...>` -> `"gen/..."`
  (same fix NO3 needed), and NP3's layout tables live in `gen/us/`.
- `src/pc/stages/stage_np3.c`: `PatchSlograPalettePc()` skipped on 3DS
  (writes .rodata) + native gfx/sprite/clut tables (see the crash below).
- `src/st/np3/header.c`: `g_ModGfxBanksNative[20]` /
  `g_ModSpriteBanksNative[24]` / `g_ModClutsNative[1]` +
  `ModGfxBanksNativeInit()`, exactly like NO3 (patch 0033 pattern) -
  this fixed the Alchemy Lab -> Entrance crash (FAR 0x80180558 in
  `LoadGfxAsync`).
- `src/st/rno4/unk_55D5C.c`: a 3-argument `AnimateEntity(...)` call that
  does not match the 2-argument prototype.
- `src/st/rno2/e_medusa_head.c`: self-redefining `#define
  g_EInitMedusaHeadBlue g_EInitMedusaHeadBlue` cancelled the per-stage
  rename; removed (the symbols are in STAGE_DUP_SYMS).
- `src/st/no4/d_water_data.c` (new): `#include "../no3/d_water_data.c"`.
  NO4's water effects (shared `src/dra/4DA70.c`) need
  `g_WaterXTbl`/`g_WaterSounds`, which the decomp only extracted for NO3.
- `src/pc/stages/stage_no4.c`: water-effect stubs removed (they collided
  with NO4's real implementations once the stage was compiled).

### Linked now (22 stages)

SEL NZ0 NO3 NP3 NO0 LIB CAT NO2 CHI NO4 ARE WRP DRE MAD ST0 RNO0 RNO2
RCHI RCEN RTOP RNZ0 RWRP  ->  `dist/SOTN3DSGPUAllStages.3dsx` (7.1 MB)

### Not linkable yet (decomp incomplete in this tree)
*(Historical snapshot from the first stage-link pass. Superseded: DAI, CEN,
NO1, NZ1, TOP, RNO1, RCAT, RNZ1 are linked now (32 stages total); palette
defs for NO1/NZ1/RNO1/RNZ1/TOP/RCAT were generated on 2026-12-17 by
`tools/gen_stage_palettes.py`.)*

DAI CEN NO1 NZ1 TOP RNO1 RLIB RCAT RDAI RARE RNZ1 RNO3 RNO4

Reasons: missing gen data (e.g. TOP has no `gen/layers.h`,
`gen/top_tilemap_*.h`; NZ1 no `gen/palette_def.h`; NO1's header has its
gen includes commented out), missing entity implementations (RNO4's
e_init references EntityBreakable/EntityExplosionVariants that its
sources do not define), or missing data tables (RARE, RDAI). RNO3 needs
the `gen/us/` sprite/palette tables wired (type mismatch: `s16**` vs
`SpriteParts*`) before it can get the NO3-style native gfx banks.

Next: fix the decomp gaps for the important ones (DAI Royal Chapel, CEN
Castle Center, NO1, NZ1, TOP) and then the inverted set.

## Second stage-link pass: DAI + CEN (build SOTN3DSGPUAllStages2.3dsx)

Re-trying the stages the first pass dropped showed that DAI (Royal Chapel)
and CEN (Castle Center) link fine now - their earlier failures were the
double-prefixed duplicate symbols, not decomp gaps. Both are in.

Linked (24): SEL NZ0 NO3 NP3 NO0 LIB CAT NO2 CHI NO4 ARE WRP DRE MAD
ST0 RNO0 RNO2 RCHI RCEN RTOP RNZ0 DAI RWRP CEN

Still not linkable (real decomp gaps): NO1 NZ1 TOP RNO1 RLIB RCAT RDAI
RARE RNZ1 RNO4 (missing gen data / entity implementations).

### Field report that stays open: Marble Gallery arrival is black

Entrance -> Marble Gallery: correct music, but the player lands in a black
room with no floor. NO0 is linked, and teleport 11 is
`{16, 644, 0x0000, STAGE_NO3, STAGE_NO0}` -> NO0 room 0
(rect (21,34)-(26,36), tileLayout 0 -> `no0_tilemap_0` with the normal
`no0_tiledef_no0`, tilesetId 0). A normal (non-load) room, so the arrival
*should* show tiles. TilesetId 0 means "no per-room tileset load": the
tiles come from the stage CHR loaded in Play_LoadStageSfx (sim path). Next
step: read `CD arrive` in trace.log for this crossing to confirm the
stage/room, then check whether the NO0 stage CHR load ran (the log's
`CD step=` sequence shows LoadStageSfx/WaitStageSfx) and whether the
renderer is dropping NO0's layers.

Alchemy Lab -> Royal Chapel was the old symptom because DAI was not linked;
that build did not contain it. It should load DAI now.

## Marble Gallery black room / endless fall: PS1 byte-offset layer table

Diagnosis (data, no hardware needed): the mod rewrites the room tables of
NO0/NO4/RNO0/RNO4 to add the Cursed Prison link
(`mods/sotn-ultimate/tools/gen_prs_links.py`). Those generated tables
reference the stage's layers as **PS1 byte offsets relative to
`rooms_layers`**:

```c
const RoomDef g_ModRoomsLayers[] = {
    { (LayerDef*)((u8*)rooms_layers - 848), (LayerDef*)((u8*)rooms_layers - 832) },
```

which only means `layers[0]`/`layers[1]` if `layers[]` sits immediately
before `rooms_layers` in the final image (the generator asserts that with
`objdump` on the PS1/PC object). With LTO and `--gc-sections` on the 3DS
that layout is not preserved, so every entry becomes a garbage pointer:
no tiles (black), no tile definition (no collision, endless fall), no
entities. Music still changes because the stage id/overlay are correct.
NO3/NP3 are unaffected - their mod tables list explicit entries.

Fix: rebuild the table natively in each stage's `header.c` (the
translation unit that owns `layers[]`/`layer_empty`):
`g_ModRoomsLayersNative[]` with real `&layers[i]` / `&layer_empty` /
a local copy of the mod's loading layer (`s_ModLoadLayer`, the
`{27,36,27,36,0x41}` zPriority 0x89 = NO0 -> Cursed Prison entry).
Offset N decodes to index `(16*LEN(layers) - N)/16`, and
`16*LEN(layers)+16` is `layer_empty`. The overlay's `.tileLayers` points
at the native table; the symbol is per-stage (STAGE_DUP_SYMS).

- NO0: 53 layers, 34 roomdefs (33 retail + the mod's loading room)
- NO4: 64 layers, 39 roomdefs
- RNO0/RNO4: same, and their `header.c` guards the extra
  `#include <gen/layers.h>` (it defines a second `rooms_layers[]`, which
  the stage owns in another translation unit).

Build: `dist/SOTN3DSGPULayersFix.3dsx` (24 stages + the layer fix).

## Regression: Richter has no HP / cannot hold hearts (2026-11-20)

Field report: playing Richter, the life bar is always empty (dies in one
hit) and hearts cannot be held. In the previous build hearts capped at 10
and deaths were "way too easy", so a `g_Status` corruption started earlier
and got worse.

Relevant code: `InitStatsAndGear` (src/dra/5F60C.c) sets, for Richter,
`hp = hpMax = 50` (100 with the Saturn balance), `hearts = 30`,
`heartsMax = 99`, `mp = mpMax = 20`, `statsBase[] = 10`. `make_all()`
(UpdateEquipStatBonuses + make_att + CalcDefense) recomputes defence and
attack from `statsBase` + equipment - a zeroed `statsBase` gives zero
defence, i.e. one-hit deaths, and a low/zero `hpMax` an empty bar.

Instrumented build `dist/SOTN3DSGPUStatus.3dsx` (trace to
`sdmc:/3ds/SOTN3DS/trace.log`, deduplicated):
- `ST init-richter hp=.../... hearts=.../... mp=.../... stat=...`
  right before InitStatsAndGear's Richter return
- `ST play hp=.../... hearts=.../... stat=... step=...` whenever any of
  those values changes

Expected if init is correct: `ST init-richter hp=100/100 hearts=30/99
stat=10,10,10,10`. If that shows 0s, InitStatsAndGear itself is being
passed the wrong branch/values; if it shows 100 and `ST play` then drops
to 0/x, something writes over `g_Status` during play (prime suspects: the
newly linked stage modules' `bss.c` tables or a PS1-pointer table being
written).

Candidates to check next if it is corruption:
- RicInit writes `spriteBanks[0x10..0x13]`: only NO3/NP3 have native
  writable copies; other stages' `g_ModSpriteBanks` are MOD_RO .rodata
  (a write would fault or corrupt neighbours).
- stage `bss.c` globals that duplicate a game symbol not in
  STAGE_DUP_SYMS.

## Richter 0 HP / no hearts: InitStatsAndGear was never called

`trace.log` (build SOTN3DSGPUStatus): the first play line is
`ST play hp=0/0 hearts=0/0 stat=0,0,0,0 step=0`, the values never change,
and `ST init-richter` never appears. So `InitStatsAndGear()` (the only
place that gives Richter `hp=hpMax=50/100`, `hearts=30`, `heartsMax=99`,
`mp=20` and `statsBase[]=10`) was never executed.

Why: it is called from `Play_WaitStagePrg` (the stage-change chain
`Play_PrepareNextStage -> LoadStageChr/Sfx/Prg -> Play_WaitStagePrg`).
The character select starts the game at `Play_Reset` instead, and that
path (`Play_Reset -> Play_Init -> Play_PrepareDemo -> Play_Default`)
never runs the chain: `g_GameStep` goes 0,1,2,3 as the trace shows. The
first stage is loaded straight from `Play_Reset`/`LoadFileSim`, so the
stats initialisation was skipped. Zeroed `statsBase` also means zero
defence from `make_all()`, hence the one-hit deaths, and `heartsMax = 0`
is why hearts could not be held (the earlier "capped at 10" was the same
bug with a partially set value).

Fix (game_handlers.c, Play_Reset, in the `D_8003C730 == 0` new-game
branch): `if (g_Status.hpMax == 0) InitStatsAndGear(false);` before the
step advances. It stays a no-op for stage changes (hpMax already set) and
for save loads (`D_8003C730 != 0` takes the other branch, the save has
its own stats).

Build: `dist/SOTN3DSGPUStats2.3dsx` (same trace instrumentation).

## Correction: the 0-HP report came from a SAVE LOAD, so the save is poisoned

The user was loading a Richter save, not starting a new game. That changes
the diagnosis:

- `ApplySaveData` (src/save_mgr.h) only rejects the file on a size
  mismatch; otherwise it does `g_Status = savePtr->status`. Since the load
  succeeds (the player gets into the stage), the stored status really is
  all zeros - the save was written by a build in which
  `InitStatsAndGear()` never ran (see the previous section), so it stored
  `hp=hpMax=0, hearts=heartsMax=0, statsBase=0`.
- `InitStatsAndGear()` cannot repair it: for save loads it returns early
  when `D_8003C730 != 0`, and forcing it would reset the castle map,
  flags and inventory.

Fix (game_handlers.c, Play_Reset, both paths): when `g_Status.hpMax == 0`
- new game (`D_8003C730 == 0`): `InitStatsAndGear(false)`;
- save load: if heartsMax and all four `statsBase` are zero as well (a
  poisoned file), restore sane values (Richter/Maria: 50 HP, 30 hearts;
  Alucard: 70 HP; heartsMax 99, mp 20, base stats 10) and `make_all()`.
  Saving again stores the repaired status.

Build: `dist/SOTN3DSGPUStats3.3dsx`. A brand-new Richter game is the
cleanest way to confirm the fix; an old save should also be playable now.

### Decision: no silent save repair (2026-11-20)

Per the user (happy to start a new game), the poisoned-save repair was
removed again. `Play_Reset` now:

- new game (`D_8003C730 == 0`, `hpMax == 0`): `InitStatsAndGear(false)` -
  the actual fix, so new saves are written correctly from now on;
- save load with a zeroed status (`hpMax == 0` and `statsBase[CON] == 0`):
  only a `ST BAD-SAVE hp=.../... hearts=.../... stat=... stage=.. chr=..`
  line in `sdmc:/3ds/SOTN3DS/trace.log`. No repair - a future regression must
  be visible, not masked.

Saves written by the broken builds stay broken (and stay obviously broken:
empty life bar, no hearts). Delete them from `sdmc:/3ds/SOTN3DS/saves`, or
just start a new game.

Build: `dist/SOTN3DSGPUStats4.3dsx`.

## Save load gives shifted values: hp=20/10, hearts=10/10, stat=0,0,0,10

After the init fix a new Richter game behaves correctly (hearts can be
picked up), but loading a save made in that session comes back with
`hp=20/10`, `hearts=10/10`, `statsBase={0,0,0,10}` - i.e. NOT the old
all-zero status but *round numbers in the wrong fields*. That points at
the save format/conversion, not at the status init:
`src/save_mgr.h` has four layouts (retail and SAT1..SAT4) and picks the
converter from a magic marker stored in `status.modPadding`
(`MOD_SAVE_MAGIC` = "SAT4", ...). A load without the expected marker runs
`ModConvertRetailStatus`, which maps a retail-layout status into the mod
layout - shifting fields if the file was in another layout.

Instrumented build `dist/SOTN3DSGPUSaveTrace.3dsx`, two trace lines in
`ApplySaveData`:
- `SV load size=.. expect=.. stage=.. chr=.. hp=../.. hearts=../.. stat=..`
  (the raw file contents, before conversion)
- `SV copy hp=../.. hearts=../.. stat=.. pad=xxxxxxxx`
  (after `g_Status = *srcStatus`, before the SATx conversion; `pad` is the
  magic marker bytes)

That distinguishes: (a) the file itself holds the wrong values (store side
writes a different layout than the loader expects), or (b) the file is
correct and the SATx conversion mangles it (magic missing/wrong).

Also asked for the save file itself (`sdmc:/3ds/SOTN3DS/saves/*`) to inspect
the bytes if needed.

## Save read through the wrong layout (analysis of trace.log)

`SV load ... pad=53415434` ("SAT4"): the file carries the current marker, so
the loader picks the SAT4 branch. But the raw numbers my first trace
printed were read through the **mod** `PlayerStatus`, while the file is
written in the **retail** layout (`MOD_OFFSETOF(PlayerStatus, hp) == 0x250`
vs `PlayerStatusRetail, hp == 0x23C`), so they were offset-confused: e.g.
mod `hp` (0x250) is retail `mpMax`, mod `hpMax` (0x254) is retail
`statsBase[0]`. That is why they looked like `20/10`.

Second trace build (`dist/SOTN3DSGPUSaveTrace2.3dsx`) prints both views:
- `SV file`  - the raw file read as `PlayerStatusRetail` (the layout on disk)
- `SV copied` - the magic bytes after `g_Status = *srcStatus`
- `SV done`  - `g_Status` after the SAT4 conversion (`ModConvertRetailStatus`
  + extras), which is what the game plays with

If `SV file` shows the right values (hearts 81, heartsMax 99) and `SV done`
shows 10s, the conversion is at fault. If `SV file` already shows 10s, the
store path (`ModStoreRetailStatus`) wrote them.

Note on the heart caps (user): only Alucard's cap changes with Heart Max
Ups; Richter/Maria should cap at 99 and Saturn Maria at 999 - which is
exactly what `InitStatsAndGear` sets (`heartsMax = 99`). A save showing 10
is therefore a save/load problem, not a cap rule.

## FIXED: save loads with shifted stats / garbled save-slot names

Trace (`SOTN3DSGPUSaveTrace2`):

```
SV file  hp=110/110 hearts=83/99 stat=10,10,10,10 level=1   <- file CORRECT
SV done  hp=20/10  hearts=10/10 stat=0,0,0,10 level=0       <- after load: wrong
```

So the file is fine and the *load* skipped the retail -> mod layout
conversion. Cause: `src/save_mgr.h` compiles the conversion
(`ModHasMagic`, `ModConvertRetailStatus`, ... and the SAT4 branch of
`ApplySaveData`) only under `#if !defined(MOD_SAVE_DRA)` - by design,
"the conversions on load: SEL only; DRA loads back only its own demo
snapshot, stored as it is". But `src/st/sel/save_mgr.c` is not part of the
SEL source list in this port, so SEL's memcard code resolves
`ApplySaveData` to **DRA's copy** (src/dra/save_mgr.c defines
MOD_SAVE_DRA), which has no conversion. DRA's store path, meanwhile, writes
the **retail** layout (`ModStoreRetailStatus`), so every field was read at
the mod layout's offsets: `hp` at 0x250 instead of 0x23C - which is why
`hp` showed retail `mpMax`, `hpMax` showed retail `statsBase[0]`, and the
save-slot names were garbled (saveName at 0x240 vs 0x22C).

Fix: enable the conversion helpers and the SAT4/SAT1/SAT2/retail branches
for `SOTN3DS` even in the MOD_SAVE_DRA translation unit (guards widened to
`!defined(MOD_SAVE_DRA) || defined(SOTN3DS)`). DRA's demo snapshot is
written by the same store path, so converting it back is symmetric.

Build: `dist/SOTN3DSGPUSaveFix.3dsx` (keeps the SV/ST traces).

### Freeze when saving: the guard widening recursed

Widening every `MOD_SAVE_DRA` guard to `... || defined(SOTN3DS)` also
enabled the *delegating* `StoreSaveData` in DRA's translation unit:

```c
void StoreSaveData(SaveData* save, s32 block, s32 cardIcon) {
    ((void (*)(SaveData*, s32, s32))g_ModDub.storeSave)(save, block, cardIcon);
}
```

`game_handlers.c` sets `g_ModDub.storeSave = StoreSaveData` (same TU), so
saving recursed forever - the game froze with no exception dump. The load
fix does not need that function: only `ApplySaveData` and its helpers
(`ModHasMagic`, `ModConvertRetailStatus`, ...) must exist in DRA's unit.

Rule for this file: `StoreSaveData` stays `!defined(MOD_SAVE_DRA)`;
`ApplySaveData` and the conversion helpers are enabled for SOTN3DS.

Build: `dist/SOTN3DSGPUSaveFix2.3dsx`.

### Open: text rendering is garbled everywhere (separate from saves)

After the save/load fix the save-slot text is still garbled, but so is text
in general (menus, HUD, save info). The save *data* is correct (trace shows
`SV file` == `SV done`, stats/hearts load right), so this is the text
rendering path, not the save layer.

Known related rendering gaps (all in the same area of the port):
- font/menu text garbled (this item)
- Konami logo / raw-VRAM screens are black (no OT primitives; needs a
  VRAM presentation path)
- menus render slightly darker than retail (blend mode mismatch)
- HUD invisibility in the direct-boot build (deferred earlier)

Likely causes to check in `port/3ds/source/c3d_rasterizer.c`: the CLUT
upload/invalidations for the font pages, 4bpp glyph decoding in the tile
decoder, and texel/window handling for 8x8 text sprites (the same code that
handles the save-name text). Best tackled after the remaining stage
transitions, with one menu screen as the test case.

> **Update (2026-12-15)**: investigated further — see
> `docs/TEXT_RENDERING_RESEARCH.md`. The glyph page (tpage 6/7) is empty in VRAM:
> the load never happens, it is not a decode bug.

## STABLE PROMOTION (2026-11-20)

`dist/SOTN3DSGPU.3dsx` (and the SD-staged copy
`dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`) now carries everything below with **no
diagnostic instrumentation** (all Sotn3dsTrace/CdTrace call sites removed;
`port/3ds/source/cdtrace.c` stays for future investigations):

- 24 stage modules statically linked (transitions resolve the real
  destination overlay)
- warp-room marker fix (`IsWarpRoom`, retail tables use `tilesetId 1`)
- native room-def tables for the mod's NO0/NO4/RNO0/RNO4 (no more black
  room / endless fall)
- NP3 native gfx/sprite/clut tables (PS1-pointer crash)
- Richter/Alucard stats initialised on the first-boot path
- save load conversion fixed (retail layout -> mod layout); saving no
  longer recurses
- the 60 fps renderer, audio, HOME close from the previous stable

Verified on hardware: new game, hearts pickup, save, reload, second save,
reload, and transitions Entrance <-> Alchemy Lab, Alchemy Lab -> Marble
Gallery, Alchemy Lab -> Royal Chapel, and the mod's layer tables.

Remaining work: Cursed Prison + Underground Garden stage modules, the boss
overlays, the decomp-gap stages (NO1, NZ1, TOP, inverted RCAT/RLIB/RNO1/
RARE/RDAI/RNZ1/RNO3/RNO4), and the text-rendering/menu polish list.

## Map rendering (new): white map tiles + the darkening comes out lighter

Report: opening the map should dim the game image but brightens it, and the
map draws as all-white squares instead of the castle map.

Two independent suspects, and a cheap way to split them: build the same tree
with PsyZ's **software** rasterizer (`SOTN3DS_GPU=OFF`, the default) instead
of the C3D one - `dist/SOTN3DSSWMap.3dsx`. If the map also comes out white
there, the map bitmap/CLUT never reaches the texture (data path); if it
renders correctly there, it is the GPU backend's handling of the map.

Renderer observation so far: `c3d_rasterizer.c` sets one fixed blend factor
for everything:

```c
C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
               GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
               GPU_ONE_MINUS_SRC_ALPHA);
```

i.e. plain src-alpha over. The PS1 has four semi-transparency modes chosen
per primitive by the draw mode (0: 0.5B+0.5F, 1: B+F, 2: B-F, 3: B+0.25F).
Mode 1 (additive) and mode 2 (subtractive darkening) are not distinguished,
and a full-screen dim quad that uses mode 2 would come out *brighter* -
exactly the reported inversion. The map overlay is the obvious place to
start: read the draw mode the map primitives set (`abe`/`semitrans`/blend
bits) and implement PS1 modes 1 and 2 in the GPU path.

## Map: white tiles = F_MAP.BIN never loaded (data), dimming = GPU blend modes

Software-renderer build showed the same white map but the dimming works
there, which splits the two problems:

1. **White map (data, renderer independent).** On PS1 the boot code reads
   `F_MAP.BIN` (0x8000 bytes, the castle blueprint bitmap) into
   `CASTLE_MAP_PTR` (src/main/main.c). On PC/3DS `CASTLE_MAP_PTR` is
   `g_BmpCastleMap` - a zero-filled 0x20000 buffer that nothing ever
   filled. `paintMapTileOnCastleBlueprint` then reads zeros and every map
   tile is painted with colour index 0, hence white squares (and the
   "white tiles out of bounds" the user had seen before).
   Fix: `InitGame` now loads `disks/us/F_MAP.BIN` into `g_BmpCastleMap`
   (src/pc/sotn.c), warning if it fails. Build
   `dist/SOTN3DSGPUMap.3dsx`.

2. **Dimming comes out brighter (GPU only).** `c3d_rasterizer.c` sets one
   fixed blend state for every primitive:
   `C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
   GPU_ONE_MINUS_SRC_ALPHA, ...)`. The PS1 selects one of four
   semi-transparency modes per primitive from the draw mode (0: 0.5B+0.5F,
   1: B+F, 2: B-F, 3: B+0.25F); the map's dim quad uses mode 2
   (subtractive), which our "src-alpha over" renders as a *brighten*.
   Next step: implement modes 1 and 2 (per-primitive blend in the GPU
   path) - this also covers the "menus slightly darker/wrong" note.

## PS1 semi-transparency modes implemented in the GPU path

`c3d_rasterizer.c` had one fixed blend state (src-alpha over) for every
primitive. The PS1 picks one of four modes **per primitive** from bits 5-6
of the tpage word, so mode 1 (additive) and mode 2 (subtractive) - which
the map's dim overlay and the menu shadows use - rendered as the wrong
equation (a mode-2 quad brightens instead of darkening).

Now the vertex batch key is (texture, blend mode) and each batch sets its
own blend function before drawing:

| mode | PS1 | PICA200 |
|---|---|---|
| 0 | 0.5B + 0.5F | ADD, SRC_ALPHA / ONE_MINUS_SRC_ALPHA (vertex alpha 0.5) |
| 1 | B + F | ADD, SRC_COLOR / ONE |
| 2 | B - F | REVERSE_SUBTRACT, ONE / ONE |
| 3 | B + 0.25F | ADD, SRC_ALPHA / ONE (vertex alpha 0.25) |

The per-primitive vertex alpha now encodes the PS1 flat factor (0.5 for
mode 0, 0.25 for mode 3, full for 1/2).

Build: `dist/SOTN3DSGPUBlend.3dsx`.

### Blend modes: gate on the prim's semi flag (candles regression)

First cut applied the tpage mode bits to every primitive, so opaque ones
(candles and other plain sprites) whose texture page happened to carry mode
bits were drawn subtractively - they turned transparent. The software
rasterizer gates it explicitly (`blend = semi`, `abr = (tpage >> 5) & 3`),
which is also the hardware behaviour: the mode only matters for
semi-transparent primitives. The GPU path now uses
`semi ? ((tpage >> 5) & 3) : 0`.

Build: `dist/SOTN3DSGPUBlend2.3dsx`.

## Renderer promotion #2 (2026-11-20): map + blend modes + STP

`dist/SOTN3DSGPU.3dsx` (and the SD copy) now also carries:

- **F_MAP.BIN loaded at init** - the map screen shows the real castle
  blueprint instead of white squares (patch 0038). The mod's own file is
  used, so Cursed Prison / Underground Garden appear as its data defines
  them (the map grid is a fixed 64x64 tiles, 0x8000 bytes at 4bpp, shared
  by both castles).
- **PS1 semi-transparency modes 0-3** per primitive (mode 2 = B-F is the
  map's dim overlay; it darkened wrongly before).
- **Per-texel STP blending** (opaque/STP texture masks, two-pass for mixed
  CLUTs) - candles are opaque again, flames/glows stay blended.

Verified on hardware: map blueprint correct and dimming darkens, candles
opaque, map/blend regressions clean, other sprites improved.

### Open polish items (deferred by the user)

1. **Main menu slightly dark** (GPU only; software looks right). Not the
   blend modes (modes are now correct). Next step: capture a menu frame
   from both builds and diff it, rather than guessing - candidates are the
   menu's full-screen backdrop prim (mode 0 assumption) and the
   preserve-masked/`DRAW_HIDE` handling.
2. **Candles jitter/shake in place** (small, "like the old Alucard
   jitter"). Likely vertex rounding in the portrait/grid transform
   (`add_vertex`: integer `sx/sy` scaling + float mapping) or the PS1
   wobble/rounding differences: PS1 rasterises with fixed-point subpixel
   snapping, the GPU path snaps differently. Next step: compare a static
   candle frame against the software build, then add subpixel rounding
   (or 0.5 offset) in the transform.

## Playable Maria: player overlay statically linked (2026-11-20)

The Ultimate mod's character select already offers Maria with a
"Version | Saturn / PSP" row (`MOD_SATURN_MARIA`, which this tree defines),
but `USE_PLAYER_MARIA` was undefined, so `LoadFileSim`'s RIC.BIN branch
skipped `InitPlayerMaria()` and `g_PlOvl` stayed zeroed: the first
`g_PlOvl.D_8013C004` call (player init) was a NULL call - a crash on
starting a Maria game.

Maria's overlay is as static-friendly as Ric's: `MARIA_Load()`
(src/maria/ovl_load.c) just memcpys `MARIA_player` into `g_PlOvl` and
`maria_sprites` into `g_PlOvlSpritesheet`; the overlay's graphics/palette
data is already `#include`d into it.

Changes:
- `port/3ds/game_sources.cmake`: `GAME_SOURCE_FILES_MARIA` =
  `src/pc/pl_maria.c` + all `src/maria/*.c` (13 objects), mirroring the RIC
  list.
- `port/3ds/CMakeLists.txt`: the Maria sources are in the target and
  `USE_PLAYER_MARIA=1` is defined for the GPU build.

Build: `dist/SOTN3DSGPUMaria.3dsx`.

Next if it still crashes: the dump will name the fault - the likely
remaining suspects are Maria-specific tables that are read-only on native
targets (her gfx banks / HUD + subweapon icon frames) or the PSP-variant
code paths in src/maria.
