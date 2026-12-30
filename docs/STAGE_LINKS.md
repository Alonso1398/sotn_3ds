# Stage links audit (room transitions)

Generated from `RoomTeleport D_800A245C[]` (`src/dra/5087C.c`) against the
stages linked in `port/3ds/CMakeLists.txt`. Each row is a teleport the game
can take; a destination that is not linked fails silently (the module cannot
open, so `g_api.o` keeps the previous stage and the player stays put).

Entries in the table: **136**. Linked stages: **24** 
(ARE, CAT, CEN, CHI, DAI, DRE, LIB, MAD, NO0, NO2, NO3, NO4, NP3, NZ0, RCEN, RCHI, RNO0, RNO2, RNZ0, RTOP, RWRP, SEL, ST0, WRP).
Inbound teleports to **unlinked** stages: **52**.

> **STATUS NOTE (2026-12-18, latest):** this table is the early audit snapshot
> from when 24 stages were linked. The port now links **36 stage modules**
> (the 24 above + NZ1, NO1, RCAT, TOP, RNO1, RNZ1, GDN, PRS, RNO3, RGDN,
> RPRS, RARE) and **4 boss overlays** (BO1, RBO0, RBO3, RBO4). Stage palettes
> are real for all of them (see the RESOLVED notes at the end). Remaining
> unlinked destinations: boss overlays BO0/BO2/BO3/BO4/BO5/BO6/BO7, MAR
> (Clock Room; needs master data/config), RBO1/RBO2/RBO5/RBO6/RBO7/RBO8 and
> stages RLIB, RNO4, RDAI, TEK. The rest of this file is a chronological
> research log; where an older section contradicts the end, the last notes
> win.
>
> **STATUS NOTE (2026-12-30):** current `develop` links 39 stages and 13 boss
> overlays: BO0, BO1, BO2, BO3, BO4, BO5, BO7, MAR, RBO0, RBO3, RBO4, RBO6,
> RBO7. BO7 (Cerberus) was linked natively in patch `0035` (psyz `0032`); BO4
> (Doppelganger) was linked natively in patch `0036` (psyz `0033`, with
> generated BO4 `pcdata` sprite/animation tables); BO2 (Minotaur & Werewolf)
> was linked natively in patch `0037` (psyz `0034`, with generated BO2
> `pcdata` tables); BO0 (Olrox) was linked natively in patch `0038` (psyz
> `0035`); RBO6 (Dracula) in patch `0020` with visual stubs. Remaining
> unlinked destinations: RNO4, TEK and boss overlays BO6, RBO1, RBO2, RBO5,
> RBO8; see `docs/V1_6_MIGRATION.md`.

## Missing destinations, by number of connections into them

| destination | inbound | from | data available |
|---|---|---|---|
| **NO1** | 9 | NO0#2, LIB#6, NZ1#10, WRP#29, NO0#63, RBO4#78, RBO4#79, BO4#107, BO4#108 | NO gen/layers.h, NO tilemaps  (decomp gap) |
| **TOP** | 5 | NZ1#9, WRP#28, DAI#36, ?-1#38, TOP#44 | gen/layers.h + 11 tilemaps + palette_def.h  (complete) |
| **BO2** | 4 | ?37#92, ?37#93, ARE#115, ARE#116 | boss overlay: no PC wrapper yet |
| **BO4** | 4 | NO1#72, ?33#80, ?33#81, NO1#109 | boss overlay: no PC wrapper yet |
| **BO5** | 4 | ?41#76, ?41#77, DAI#105, DAI#106 | boss overlay: no PC wrapper yet |
| **NZ1** | 4 | NO1#43, TOP#45, NZ1#129, ?45#131 | gen/layers.h + 22 tilemaps; NO palette_def.h |
| **BO0** | 3 | ?42#122, ?42#123, NO2#126 | boss overlay: no PC wrapper yet |
| **BO1** | 3 | ?44#97, ?44#98, CAT#119 | boss overlay: no PC wrapper yet |
| **BO3** | 3 | ?38#84, ?38#85, NO4#112 | boss overlay: no PC wrapper yet |
| **BO6** | 3 | ?-1#8, ?40#73, TOP#102 | boss overlay: no PC wrapper yet |
| **BO7** | 3 | ?35#67, CHI#88, CHI#89 | boss overlay: no PC wrapper yet |
| **MOD_GDN** | 3 | NP3#132, WRP#134, NO3#135 | complete in mods/sotn-ultimate/src/garden/gdn (26 .c) |
| **MAR** | 2 | ?36#70, NO0#101 | boss overlay (Maria fight) |
| **?-1** | 1 | TOP#37 | ? |
| **TE1** | 1 | NO0#127 | ? |

## Suggested batches (cheapest + most-hit first)

1. **NZ1 + RNO1 + RNZ1** - 9 connections; layers and tilemaps present, only
   `gen/palette_def.h` is missing (the port derives CLUTs from the mod's
   native tables, so this may not even be needed - try it first).
2. **TOP, RCAT, RLIB** - 8 connections with complete gen data.
3. **MOD_GDN / MOD_RGDN / PRS** - the mod's new areas (26 .c each, own `gen/`
   with layers.h + tilemaps); they need a `src/st/<name>` wrapper and the
   module registry entry.
4. **RNO4 / RNO3** - 62/43 tilemaps; blocked on the `s16**` vs
   `SpriteParts*` sprite/palette type wiring.
5. **Boss overlays BO0-BO7, MAR** - ~22 connections; no PC wrappers yet.
6. **NO1, TEK, RARE, RDAI** - hard blocked: no `gen/layers.h` nor tilemaps
   (decomp gap). NO1 alone has 9 connections, so it is the biggest single
   win once the data exists.

## Notes

- `?NN` sources are teleports whose `unk6` stage field is a raw priority
  rather than a stage id (the boss/dialog warps); harmless, kept as-is.
- The mod's warp rooms use params 0x40/0x41 with `zPriority` as the teleport
  index; `IsWarpRoom()` accepts both the retail (`tilesetId 1`) and mod
  (`0xFF`) markers.


## Batch 1 progress: NZ1 linked (build `dist/SOTN3DSGPU+NZ1.3dsx`)

Linking a stage turned out to be mostly mechanical: `game_sources.cmake`
already carries a `GAME_SOURCE_FILES_STAGE_<NAME>` list for **35** stages (all
the wrappers in `src/pc/stages/` exist too), so a stage needs only

1. a line in `SOTN3DS_LINKED_STAGES` (`port/3ds/CMakeLists.txt`),
2. a registry entry in `tools/psyz/psyz/src/platform/3ds/3ds_module.c`
   (`extern` + `{"nz1", NZ1_ModuleStart, NZ1_ModuleStop},`).

NZ1 specifics: its list includes `src/st/nz1/palette_def.c`, which needs
`gen/palette_def.h` - **absent in this tree at the time**. (Corrected
2026-12-17: the palette data was never in the mod's bank tables; it is in the
retail overlay and `tools/gen_stage_palettes.py` now generates
`gen/palette_def.h`/`palette_data.h`. `palette_def.c` is compiled and the
dummy stub is gone.) The old stopgap was an empty stub in
`src/pc/stages/stage_nz1.c`:

```c
u_long* cluts[] = { 0 };
```

(the file is compiled with the stage's renaming definitions, so it becomes
`NZ1_cluts` like the rest). Build is clean.

**Still to verify on hardware**: NZ1 is Clock Tower, reached from NO1#43,
TOP#45, NZ1#129 and `?45#131` - three of those four sources are themselves
unlinked, so the practical entry point to test is *Clock Tower's own rooms*
(the NZ1 warp rooms among its 136 teleports) and the reverse direction once
TOP/RNO1/RNZ1 follow.

Next in this batch: **RNO1** and **RNZ1** (same recipe, check for their own
`palette_def.h`), then **TOP/RCAT/RLIB**.

Note: the registry entry and the stage wrapper stub live in the build tree
(gitignored) - capture them as a patch before the next session (see
`patches/sotn-ultimate/` for the pattern).

## Batch 2 progress: TOP + RCAT linked (`dist/SOTN3DSGPULink5.3dsx`)

Linked so far this session: **NZ1, RNO1, RNZ1, TOP, RCAT** (29 stages total).
RLIB was attempted and **removed again** - see below.

### Fixes each group needed

- **`SetMulMatrix`** did not exist as C (the decomp only declares it;
  `tools/psyz/decomp/src/libgte/mtx_00b.c` is `INCLUDE_ASM`). `rnz1/e_dw_batwings.c`
  calls it, so the link failed. The PSP port carries the implementation in
  `src/main_psp/28A90.c`; port-side `port/3ds/source/gte_compat.c` now provides
  it on top of psyz's `MulMatrix`/`SetRotMatrix`. Any 3D-prim stage needs this.
- **`cluts[]` stubs** in the PC wrapper for NZ1/TOP/RCAT (their
  `gen/palette_def.h` is missing; palette data lives in the mod's native bank
  tables). NZ1's source list also listed `palette_def.c`, dropped.
- **TOP's `g_CutsceneFlags` was `static`** in `src/st/top/cutscene.c` while other
  TUs reference it, so it never exported (`TOP_g_CutsceneFlags` undefined).
  Now non-static.

### RLIB: blocked on missing data tables

Linking RLIB fails with ~13 undefined `D_us_8018xxxx` symbols, e.g.
`D_us_8018082C` declared in `src/st/rlib/e_breakable.c` (animation frame data)
with **no definition anywhere in the tree**. Those tables are part of the
decomp gap, not a linking problem - stubbing them would silently break the
breakable walls, so RLIB stays out until the data exists.

Next: **RNO4/RNO3** (sprite/palette type wiring), then the mod areas
(**GDN/RGDN/PRS**), then the boss overlays. The four data-less stages
(NO1, TEK, RARE, RDAI) remain blocked.

### RNO3/RNO4 attempted: the known type wiring, not a linking issue

Adding them fails at compile time with

```
error: conflicting types for 'RNO3_spriteBanks'; have 's16 **[]'
error: gen/us/palette_def.h: No such file or directory
```

i.e. exactly the `s16**` vs `SpriteParts*` sprite/palette table wiring those
two stages need, plus their `gen/us/` palette header. Both were reverted (the
build is back to the 29 linked stages, md5 `d366021f0e8c` = `Link5`).

That makes the remaining work clearly separable:

| group | blocker | kind of work |
|---|---|---|
| RNO4, RNO3 | `s16**`/`SpriteParts*` tables, `gen/us/palette_def.h` | code (type wiring) |
| RLIB | `D_us_8018xxxx` data tables absent | data (decomp gap) |
| NO1, TEK, RARE, RDAI | no layers/tilemaps | data (decomp gap) |
| GDN, RGDN, PRS, RPRS | mod areas, no `src/st/` wrapper | code + include wiring |
| BO0-BO7, MAR | no PC wrappers | code |

## Generating the missing data from the disc - it is possible

The missing gen tables (NO1, TEK, RARE, RDAI layers/tilemaps, RLIB's
`D_us_8018xxxx` tables, RNO3/RNO4's `gen/us/`) are not hand-written: the
decomp's asset pipeline produces them from the disc, and everything needed is
already in this tree.

Verified on this machine:

- `tools/sotn-assets` **builds** (`go build -o /tmp/sotn-assets .`, Go 1.27) and
  is what writes `src/st/<stage>/gen/*.h`;
- `config/assets.us.yaml` already has stage entries for every missing stage,
  including `no1`, `nz1`, `rare`, `rdai`, `tek`, `rlib`, `rno3`, `rno4`;
- each has its splat config (e.g. `config/splat.us.stno1.yaml`) whose
  `target_path` is `disks/us/ST/NO1/NO1.BIN`;
- the US disc image is present locally
  (`Castlevania - Symphony of the Night (USA) (Track 1).bin`).

Steps per stage (NO1 as the example):

1. **Extract the overlay** to `disks/us/ST/NO1/NO1.BIN` from the disc image
   (our builder already knows how to walk the ISO - `builder/sotn3ds_builder/disc.py`
   - or use the decomp's own extract step).
2. **splat** the overlay with `config/splat.us.stno1.yaml` (needs the splat
   Python tool; it is *not* installed here yet - the one missing prerequisite:
   `pip install splat64` into a venv, plus `tools/splat_ext` for the custom
   segments).
3. **sotn-assets** with `config/assets.us.yaml` to emit
   `src/st/no1/gen/*.h` (layers, tilemaps, cutscene data, sprite/palette
   banks).
4. Re-run the stage linking recipe (source list + `LINKED_STAGES`), then check
   for the usual per-stage snags (cluts stub, static globals, `SetMulMatrix`).

Because the generated `.h` files are decomp outputs of the user's own disc,
they must **not** be committed to the repo - generate them at build time or
keep them in the ignored build tree, exactly like the rest of `gen/`.

Order of value: **NO1** first (9 dead connections - the single biggest win),
then RLIB (its tables are all that block it), then RNO3/RNO4 (also need the
`s16**`/`SpriteParts*` wiring, so data alone is not enough), then TEK/RARE/RDAI
(little or no content value).

## Batch 3 progress: the mod areas GDN + PRS linked (`dist/SOTN3DSGPULink7.3dsx`)

31 stages now. Underground Garden and Cursed Prison both link, plus their
`rgdn`/`rprs` source lists are prepared but **not** enabled (blocker below).

What mod stages needed beyond the vanilla recipe:

1. **A module wrapper each** - they define `Overlay g_Overlay` in their own
   `header.c` (no `Psyz_ModuleStart`), so `src/pc/stages/stage_gdn.c` /
   `stage_prs.c` copy the renamed overlay over the engine's, like the vanilla
   wrappers (`patches/sotn-ultimate/0042-...`).
2. **`gen/us/` sprite banks** - `sprites_gdn_N` live in `gen/us/sprites.c`,
   not `gen/`; both subdirs are in the source lists.
3. **Include dir reparenting** - mod sources share vanilla headers that include
   `"../pad2_anim_debug.h"`, which only resolves against a *child* of `src/st`;
   mod stages therefore also get `src/st/st0` on their include path.
4. **Nine more renaming entries** - the mod areas reuse retail enemy code
   (`EntitySlinger*`, `g_EInitSlinger*`, `SlingerAttackCheck`, plus two
   `stage_*` globals) that collides with NO0; added to `stage_dup_syms.cmake`.

### RGDN/RPRS (inverted twins): blocked on a 3-argument AnimateEntity

Compiling them fails on mod enemy headers, e.g.
`mods/sotn-ultimate/src/enemies/e_cave_troll.h:216`:
`AnimateEntity(anim_turn, self, explosion)` - a **3-argument** form, while
`include/stage.h` declares `u8 AnimateEntity(u8 frames[], Entity* entity);`.
The mod's own decomp fork declares the 3-arg variant; this tree does not, and
its C implementation is 2-arg. Fixing it properly means either teaching
`include/stage.h` a compat macro that accepts both arities, or porting the
mod's 3-arg semantics (the third parameter is its "explosion" variant) - not a
one-liner, so it is parked. `rgdn`/`rprs` source lists and wrappers stay in the
tree, one `LINKED_STAGES` line away once that is solved.

## Why NO0 -> PRS / NO0 -> NO1 "loaded a glitched Marble Gallery"

Hardware report: walking into the Cursed Prison door (and the Outer Wall door)
from Marble Gallery re-loaded a broken Marble Gallery - the classic
"module open failed, so `g_api.o` keeps the previous stage" symptom.

- **Outer Wall (NO1)** is simply not linked yet (decomp gap), so that one is
  expected - nothing to fix until its data exists.
- **Cursed Prison (PRS)** *was* linked, which exposed a name mismatch: the
  loader asks for the overlay by `g_StagesLba[g_StageId].ovlName`, and the mod
  registers its new areas in the disc table under the **unused TE1/TE2**
  names (`LBA_NAMES("F_TE2", "TE2", "prs", TE2)`). `LoadStagePrg` lowercases
  that field, so the module requested is `"te2"`, not `"prs"` - the registry
  had `"prs"` only, the open failed and the old stage stayed.

Fix (3DS registry): register both names for the mod areas -

```c
{"gdn", GDN_ModuleStart, GDN_ModuleStop},
{"te1", GDN_ModuleStart, GDN_ModuleStop},   // g_StagesLba[].ovlName
{"prs", PRS_ModuleStart, PRS_ModuleStop},
{"te2", PRS_ModuleStart, PRS_ModuleStop},
```

Build `dist/SOTN3DSGPULink8.3dsx`. **Lesson for every future stage: the registry
key must be the disc table's `ovlName` (lowercased), not the stage's directory
name.**

## Crash entering the Cursed Prison: the mod wrappers were incomplete

Dump `dumps/crash_dump_00000002.dmp`, decoded by locating the faulting code
words in the ELF (file offset -> vaddr): the fault was at
`EntityDiplocephalusTorso` (`src/st/no0/e_diplocephalus.c:622`), i.e. **an NO0
entity update running after the stage had already changed**, with a garbage
`self` (the first `ldrh r3,[r0,#0x2c]` faulted).

Cause: the mod areas' wrappers copied the overlay descriptor but **not the
engine-facing globals**. Vanilla wrappers end with

```c
PfnEntityUpdates = EntityUpdates;
g_pStObjLayoutHorizontal = entityLayoutHorizontal;
g_pStObjLayoutVertical = entityLayoutVertical;
```

and that is essential: the mod's sources are written against the *engine's*
globals (on the PC build the stage is a shared object, so its references bind
to the engine's symbols at load). In a static link those become
`PRS_PfnEntityUpdates` etc., so nothing updates the engine's table and it kept
pointing at NO0's - PRS entity ids then indexed NO0's update table and called
a Diplocephalus routine with an entity that was never set up for it.

The wrappers now set the three globals (with NULL layouts - these stages have
no BgLayout). **Rule for any future statically linked stage: copying the
overlay is not enough, the engine globals the stage's own code writes must be
assigned too** - the vanilla `stage_*.c` files show which.

Build `dist/SOTN3DSGPULink9.3dsx`.

## Crash approaching the Garden door: an out-of-bounds red-door index

Dump `dumps/crash_dump_00000003.dmp` decoded (faulting code words located in
the ELF) to `EntityRedDoor`, `src/st/e_red_door.h:371` - the loop that paints a
red door's tiles into the tilemap.

Cause: the mod's Entrance -> Underground Garden shaft

```c
// src/st/no3/mod_layout2.h (NP3's shaft layout, shared)
{0x00F8, 0x0361, E_RED_DOOR | 0x0000, 0x0090, 0x0100},
```

carries **`params = 0x0090`** - a marker, not a tile-set index - while the door
code does `params = self->params & 0xFF` and indexes
`g_RedDoorTiles[params][i]`. NO3's table has **2 rows**, so it read 144 rows out
of bounds and wrote the resulting garbage tile ids into `g_Tilemap.fg`. This
crash predates the stage-linking work (it is triggered by the door being *on
screen*, before entering anything), and NP3's shaft uses the same layout with
the same 2-row table, so it will hit there too.

Fix (port-side guard in the shared header): no retail table exceeds 6 rows
(NO1/RNO1 have 6), so any larger `params` is clamped to row 0 and logged as
`REDDOOR params=N clamped`. The door draws its default tiles instead of the
shaft's - cosmetic, and a follow-up once the mod's intended marker semantics
(0x90 = "mod shaft door") are known: most likely the mod's own `e_red_door.h`
masks a narrower field than `0xFF`.

Build `dist/SOTN3DSGPULink10.3dsx`.

### Same door, second crash: `g_Tilemap.fg` null/stale

The next dump (`crash_dump_00000004.dmp`) faulted one line further down the same
function (the tilemap write) - the params clamp had done its job and the crash
moved to `g_Tilemap.fg[tileIdx] = ...`.

`g_Tilemap.fg` is set from `layerDef->layout` in `LoadTilemap`-style code
(`src/dra/4CE2C.c`), and a room whose layer def carries **no layout** leaves
either NULL or the *previous room's* pointer in place. The mod's Garden shaft
room has no foreground layer, so the write went through a null (or stale)
pointer.

Fix in the shared header: skip the whole paint when `g_Tilemap.fg` is NULL, and
bound each write by the tilemap's own size
(`(hSize*0x10) * (vSize*0x10)`), keeping the original closed/open tile
semantics (only out-of-range writes are dropped).

Build `dist/SOTN3DSGPULink12.3dsx`.

### Third crash on the same door path (NZ0), and the user's layout hint

`crash_dump_00000005.dmp` decodes to `NZ0_EntityRedDoor`
(`src/st/e_red_door.h:399/406`, the tile write added by the previous guard) - so
the next fault is the `strh` into `g_Tilemap.fg` with an index the guard
considered in range.

The user's observation is the important clue: **the mod extended that room one
square larger vertically towards the bottom, exactly where the crash happens.**
That fits a size mismatch: the door's tile index is computed from the room's
`hSize`/`vSize` (which now describe the *extended* room), while `g_Tilemap.fg`
may still point at the previous (smaller) buffer - or the extended row exists in
the room def but not in the layer data. Either way the write lands past the end
of the buffer, and my size bound (computed from the same hSize/vSize) cannot
see the difference.

To settle it from data rather than guess, `Link13-RedDoorTrace` logs one line
per door paint:

```
REDDOOR fg=%p h=%d v=%d idx=%d max=%d pos=%d,%d scr=%d,%d
```

Requested from the next test: **which stage/room** (the door is in NZ0 =
Alchemy Laboratory, but the report said "this room" - we need the room), plus
`sdmc:/3ds/SOTN3DS/trace.log` right after the crash. With `fg`, `h`, `v`, `idx` and
`max` from the last line before it dies we can tell a stale pointer (fg from the
previous room) from an undersized buffer (idx < max but still past the data).

### The NZ0 door in NO3: a stale stage module, not a room-data bug

The user's location report (the Saturn's Garden-shaft room in the **Entrance**,
one square below the start room, extended one row downwards) is decisive,
because dump 5 faults inside **`NZ0_EntityRedDoor`** - the *Alchemy Laboratory*
copy - while the player is in NO3.

Under static linking every stage's `e_red_door.c` is compiled separately and
renamed (`<STAGE>_EntityRedDoor`), and each copy reads **its own** renamed
`g_Tilemap`/`g_RedDoorTiles`. So an NO3 door entity must never call NZ0's
function; if it does, it consults NZ0's tilemap globals - stale dimensions and a
stale `fg` pointer - and the write goes out of bounds. That explains both the
"extended room" coincidence and why my size guard (computed from the *current*
room) could not prevent it.

Why a stale function: entity `pfnUpdate`s are resolved from `PfnEntityUpdates`
when the entity is created, and the engine's copy of that table is only
repointed by a stage module's start. If the stage started by the character
select / attract-mode path leaves the table pointing at another stage (the title
demo runs NZ0), every entity created in the next stage inherits the wrong
stage's code. This is the same family as the first-boot stats bug.

`Link14-DoorDiag` traces both halves so the next test settles it:

- `MODULE open=<name>` - in `Psyz_ModuleOpen`, i.e. every stage module start;
- `REDDOOR fg=... h=... v=... idx=... max=...` - the door paint inputs.

If the log shows `MODULE open=nz0` as the last start before the crash (and no
`open=no3` after it), the fix is to ensure the starting stage's module starts
before its entities are created; if instead the last module is `no3` but the
door still runs NZ0's copy, the entity was created under the wrong table
earlier and the fix moves to entity creation.

### Log analysis (Link14): the crash is *before* the paint loop

`dumps/trace.log` from `Link14-DoorDiag` contains, in full:

```
boot: ...
GPU ot last_slot=0
MODULE open=sel
MODULE open=np3
```

Two facts worth writing down:

1. **No `REDDOOR` line at all** - the door's paint loop never ran, so the fault
   is *earlier* in `EntityRedDoor` than the code my guard covers (and the
   address attribution to the paint path was one instruction too deep). The
   likely target is the very first field read, i.e. a bad `self`.
2. **The last module opened is `np3`, not `no3`** - yet the faulting code is
   `NZ0_EntityRedDoor` (address 0x1ee980 falls inside NZ0's copy, which starts
   at 0x1ee32c, well before NP3's at 0x258f40). So while the engine's stage is
   NP3, an entity is running *NZ0's* door code. That means `pfnUpdate` came
   from NZ0's update table (or was read out of range of the current one), not
   from the stage's own.

`Link15-DoorEntryDiag` therefore logs on *entry*, before any dereference:

```
REDDOOR enter self=%p fg=%p h=%d v=%d
```

- **line present** -> `self` is valid and the tilemap state is wrong for the
  room (dimensions/fg belong to another stage);
- **line missing** -> `self` itself is garbage, i.e. an entity was created from
  a wrong/out-of-range `PfnEntityUpdates` entry - the fix then belongs in
  entity creation (re-resolve `pfnUpdate` when a stage module starts).

Also to confirm with the user: the trace says the last stage module opened was
**np3**, while the room described is the Entrance shaft - worth double-checking
where the run actually was, because that changes which stage's tables are
expected.

### Log analysis (Link15): the entity is fine, the shaft's tilemap is 1x4 pages

`Link15` trace, in full:

```
MODULE open=sel
MODULE open=np3
REDDOOR enter self=0xb97f84 fg=0x56f03c h=1 v=4
```

So, on this run:

- `self` is a plausible entity pointer (in `.bss`), so the entity is **not**
  garbage - it was created properly, just with a `pfnUpdate` from another
  stage's copy (the faulting code is `NZ0_EntityRedDoor`, address 0x1ee980,
  while NP3's copy sits at 0x258f40);
- `g_Tilemap` is a **single engine global** (not per stage - only
  `g_RedDoorTiles` is renamed), so the dimensions printed are the *current*
  room's: **h=1, v=4 pages**, i.e. one page wide and four pages tall - the
  vertical shaft the user described ("the Saturn's Garden shaft, extended one
  square downwards");
- the tile cap is therefore `(1*0x10) * (4*0x10) = 1024` entries, and a door at
  the *bottom* of that shaft sits exactly at the boundary.

Two separate things are in play, and they should not be conflated:

1. **wrong stage's door code** - `g_RedDoorTiles` is renamed per stage, so an
   entity whose `pfnUpdate` came from another stage's table paints that stage's
   door art. Here it is NZ0's copy in an NP3 room. Fix belongs in entity
   creation / module start ordering (a stale `PfnEntityUpdates` when the room's
   entities are created).
2. **the actual fault** - still to be located precisely. `Link16-WriteDiag`
   logs `REDDOOR write i=%d idx=%d max=%d y=%d` *before* each store, so the log
   names the exact iteration that dies instead of us needing another dump.

## Research: the Garden-shaft door crash (does not add up to a plain OOB)

Evidence collected so far, in order of confidence.

### What the trace proves (`Link16-WriteDiag`)

```
MODULE open=sel
MODULE open=np3
REDDOOR enter self=0xb96f84 fg=0x56e03c h=1 v=4
REDDOOR write i=0 idx=879 max=1024 y=295
```

- `Sotn3dsTrace` drops only *consecutive* duplicates and `fflush`es every line,
  so this ordering is exact: the door entered, the i=0 write was about to
  happen, and the crash came before the i=1 line.
- The room is `h=1, v=4` pages = 16 x 64 tiles = **1024** entries, which is
  exactly `maxTile`; `idx=879` is 54 rows down and one column from the right,
  i.e. **legitimately inside** the buffer. `879*2 + 0x56e03c = 0x56e71a`, well
  within `fg`'s 2 KB.
- Therefore this write is *not* an out-of-bounds write - the earlier "the room
  was extended one row" theory explains the geometry but not the fault.

### The real anomaly: two stages' copies of the same function execute

`crash_dump_00000006.dmp` contains **two code windows**: one inside
`NZ0_EntityRedDoor` (0x1ee550-0x1ee588) and one inside `NP3_EntityRedDoor`
(0x258fb4-0x258fc0) - the *same instruction offset* in both copies (the trace
call site added in Link16). With `e_red_door.c` compiled once per stage and
renamed, only one copy can be running in a stage at a time.

So an entity in an NP3 room holds `pfnUpdate` pointing at **NZ0's** copy. That
is the bug worth fixing, and it explains the sequence of "impossible" dumps
(NZ0 code in NO3/NP3 rooms, crashes whose line numbers moved as guards were
added).

### Why a stale pfn can crash at all

`g_Tilemap` is a single engine global (not renamed), so the *tilemap* state is
correct - but each copy reads **its own renamed stage data** (`g_RedDoorTiles`,
the door tile graphics and the room's `EntityUpdates` neighbours). A door
entity created under another stage's table therefore paints with another
stage's tables, and any pointer-derived access inside them can fault even
though the index is in range for the tilemap.

`Link17-PfnDiag` logs the decisive number:

```
REDDOOR enter self=%p pfn=%p this=%p fg=%p h=%d v=%d
```

`pfn != this` proves the stale-table theory outright (and names which stage's
copy: compare the pointer against `nm` addresses of `<STAGE>_EntityRedDoor`).
`pfn == this` would mean the fault is something else inside the function and
the search moves to the door's primitive/animation code.

### Candidate fixes (in order, once confirmed)

1. **Re-resolve `pfnUpdate` when a stage module starts.** Nothing should
   survive a stage change, but a room initialised *during* the transition (the
   mod's shaft is entered from a CD room, not a stage load) can be created
   before the module start. Cheap: walk the entity array in the wrapper's
   module start and re-resolve every `pfnUpdate` from the new table.
2. **Resolve at call time.** `UpdateEntity` looks the pointer up from
   `PfnEntityUpdates` each frame instead of caching it in the entity. Correct
   by construction, small cost per entity per frame.
3. **Make the door data stage-agnostic.** Have the shared `e_red_door.h` read
   its tables through `g_api.o` (the overlay the engine loads per stage)
   instead of renamed globals, exactly like the PS1 does. Correct long-term
   fix, touches the mod's data model.

## ROOT CAUSE of the Garden-shaft door crash: writing a const layer

`Link17`'s log settled it in one line:

```
REDDOOR enter self=0xb96f84 pfn=0x258d90 this=0x258d90 fg=0x56e03c h=1 v=4
REDDOOR write i=0 idx=879 max=1024 y=295
```

- **`pfn == this`** - the entity runs the *current* stage's own copy, so the
  stale-`PfnEntityUpdates` theory is **wrong** (it was a good hypothesis: the
  dump carried two code windows, one per stage's copy).
- **`fg = 0x56e03c`** is inside `.rodata` (0x54a000-0x5b438c).

That is the whole story: the foreground layer is generated C data, so it is
`const` and lands in read-only memory, while the game **writes** into it at
runtime - a red door paints its own tiles into `g_Tilemap.fg[tileIdx]`,
breakables erase tiles the same way. On the PS1 that layer lives in the stage
overlay's *data* section, i.e. in RAM. The write was therefore a permission
fault at a perfectly valid index, which is why every bounds guard passed and
every earlier line-number lead moved as guards were added.

Fix: `port/3ds/source/fg_layer_ram.c` keeps a 64 KB static buffer
(`Sotn3dsFgWritable`), and `SetRoomForegroundLayer` (`src/dra/4CE2C.c`) copies
the room's layer into it once per room load and points `g_Tilemap.fg` at the
copy - PS1 semantics, no per-write checks, and it fixes *every* stage that
mutates its foreground (doors, breakables, hidden walls), not just this one.
The copy is skipped with a trace line if a room ever exceeds 32768 tiles.

Build `dist/SOTN3DSGPULink18-FgRam.3dsx`.

## The "<10 fps near every red door" regression: my own diagnostic logging

After `Link18` fixed the crash, every red door in the game dropped the frame
rate below 10 fps. That was **the temporary door tracing**, not the fg RAM
copy:

`Sotn3dsTrace` does `fputs` + **`fflush` per line**, and its dedupe only drops
*consecutive* identical lines. The per-frame sequence was
`enter / write i=0 / write i=1 / write i=2 / write i=3`, so the next frame's
`enter` never matched the previous line - 5 SD-card flushes *per door per
frame*, which is fatal for a 60 fps target.

Fix: the per-write and per-entry traces are gone; the remaining clamp message
fires once (static flag). Lesson: any trace inside a per-frame path must be
gated by a one-shot flag, never rely on the consecutive-dedupe.

`Link19-NoDoorTrace` is the build to validate: the fg RAM copy (the real fix)
is retained, the diagnostics are not.

## Batch 4: NO1 (Outer Wall) LINKED - the asset pipeline runs after all

The trace from a failed Marble Gallery -> Outer Wall attempt contained
`MODULE open=no1` (the trace logs the *requested* name; NO1 was not linked, so
the open failed and the previous stage stayed - exactly the symptom).

NO1 turned out not to be a hard decomp gap but an **unfinished one**: upstream
comments out NO1's extraction in `config/assets.us.yaml` (sprite_banks, layers,
gfx_banks, cutscene_data), leaves `src/st/no1/header.c`'s gen includes
commented, ships no `gen/*.h` at all, and its entity code still uses the
pre-rename sprite bank name. The data is all on the disc.

### The pipeline, verified end to end on this machine

```sh
# 1. toolchain (network once)
python3 -m venv /tmp/splatvenv
/tmp/splatvenv/bin/pip install splat64 spimdisasm n64img pygfxd crunch64
(cd tools/sotn-assets && go build -o /tmp/sotn-assets .)

# 2. extract the overlay from the disc (our own ISO reader)
python3 -c "import sys;sys.path.insert(0,'builder');from sotn3ds_builder import iso;\
iso.extract('Castlevania - Symphony of the Night (USA) (Track 1).bin',\
'build/upstream/disks/us', force=True)"

# 3. split + convert (NO1 entry of config/assets.us.yaml, with sprite_banks /
#    layers uncommented; gfx_banks still refused, see below)
PYTHONPATH=tools /tmp/splatvenv/bin/python -m splat split config/splat.us.stno1.yaml
/tmp/sotn-assets extract-assets /tmp/no1_assets.yaml   # disc -> *.json
/tmp/sotn-assets build-assets   /tmp/no1_assets.yaml   # *.json -> gen/*.h
```

Result: `layers.h`, `no1_tilemap_0..15.h`, `no1_tiledef_{load,no1,save}.h`,
`sprite_banks.h`, `sprites.c` - i.e. the stage's tilemaps and sprite banks.

### What the tree still needed

1. `src/st/no1/layers.c`, `tilemaps.c`, `sprite_banks.c` - the same tiny
   `#include <gen/...>` wrappers NZ1 uses (the gen includes must NOT go into
   `header.c`: they define `s16** spriteBanks[]`, which collides with its
   `SpriteParts*` declaration - that was one of the build errors on the way);
2. `bss.c` - upstream has none for NO1; the ten `D_us_801D6FFC..7020` globals
   its `unk_40E98.c` writes are declared there;
3. `graphics_banks.c` - the extractor refuses NO1's gfx bank table ("gap
   between data detected: 0x801805DC != 0x801805FC", which is why upstream
   keeps it commented out). The table is **empty for now**: the stage links and
   runs, but enemy sprite pages may be incomplete - to revisit;
4. `stage_no1.c` gets an empty `cluts[]` (no `gen/palette_def.h`, upstream
   issue #2401) - **superseded 2026-12-17**: NO1 has real palettes via
   `tools/gen_stage_palettes.py` + `src/st/no1/palette_def.c`;
5. `e_blue_axe_knight.c`: `SPRITE_BANK sprites_3` -> `sprites_no1_3` (the file
   predates the per-stage rename pass).

**32 stages linked.** Test build `dist/SOTN3DSGPULink20-No1.3dsx`; captured as
`patches/sotn-ultimate/0043-no1-outer-wall.patch` (the generated gen data itself
is the user's disc output and must never be committed - generate it as above).

### NO1 crash on load: the empty `cluts[]` table

`crash_dump_00000007.dmp` decodes to `func_800EA720` (the per-component colour
stepper) reached from the palette path, and the culprit is the empty table the
previous step used as a stopgap:

```c
clut = g_api.o.cluts[arg0];   // src/dra/4A538.c:51
if (clut[0] == 0) return 1;
```

With `cluts[] = { 0 }` any `arg0 > 0` read out of bounds and produced a garbage
pointer, which `clut[0]` then dereferenced.

NO1's real palette table cannot be generated by upstream `sotn-assets`: the
extractor reports **"no palette defs found at 0x8018008C"** (the paldef op
lists actually start at 0x90 = `cluts[0]`, and one palette is embedded inline
at 0x158 - issue #2401, "embedded interleaved clut"). **Correction
2026-12-17:** the data *is* in `NO1.BIN` and is now generated by
`tools/gen_stage_palettes.py` (see RESOLVED section at the end).

Stopgap that is safe rather than crash-prone: `cluts[]` now has 256 entries,
all pointing at one zeroed palette. `clut[0] == 0` is the "nothing animating"
case the palette code already returns early on, so NO1's palette *animations*
become no-ops; the stage's display colours come from the tiledef cluts, which
the layers extraction did produce, so the room renders normally.

**RESOLVED 2026-12-17** (see the RESOLVED section at the end): rather than
teaching sotn-assets the interleaved layout, `tools/gen_stage_palettes.py`
reads the `cluts[]`/`pal_def_*` op lists straight out of the retail overlay.
This also fixed NZ1/RNO1/RNZ1/TOP/RCAT; all six now use real palettes.

## NO1 crash, studied properly: it was the empty gfx-bank table, not the palettes

Dumps 7 and 8 are **byte-identical in effect** (same PC/LR/DFSR/FAR), which is
the first hint that the `cluts` change was irrelevant. Decoding them with the
real Luma dump layout (`magic, [8 words of header], registers[r0..r12, sp, lr,
pc, cpsr, dfsr, ifsr, far, ...]`, code dump, stack dump):

```
pc=0x001270fc  lr=0x00133c34  dfsr=0x5 (Translation - Section)  far=0x0 write=no
```

- `pc` -> `LoadGfxAsync`, `src/dra/4AEA4.c:70`; `lr` -> `UpdateGame`
  (`game_handlers.c:497`).
- The faulting instruction is `ldrb r0, [r1]` right after
  `ldr r1, [r3, r0, lsl #2]` - i.e. **`gfxBanks[i]` was NULL** and the code
  dereferenced it (`far = 0`).
- `gfxBanks` was my **empty stub** for NO1 (the asset the extractor refused).

So: no palette involvement at all. Lesson recorded: decode the dump properly
(registers + DFSR/FAR) *before* trusting the code-window heuristic - the window
match had pointed at palette code in the two previous rounds.

### The gfx-bank table was extractable after all - the config offset was wrong

The extractor's rule (`tools/sotn-assets/assets/gfxbanks/handler.go`): scan
forward from the configured start until a word points *back* into the already
scanned range - that word is the first entry of the `gfxBanks[]` pointer array -
then validate that bank data and the array are contiguous ("gap between data
detected" otherwise).

NO1's raw data at the configured `0x5A4` starts **mid-bank** (an entry, not a
kind word), and the pointer array's own entries point at `0x3AC, 0x3C0, 0x3E0,
0x538, 0x5A0, ...` - the bank data really begins at **0x3AC**. With the offset
corrected (`[0x3AC, gfx_banks, graphics_banks]`) the extraction succeeds and
emits `graphics_banks.h` (10 banks) plus the referenced animation-set symbols.

Those symbols (`D_801844FC` ... `D_8019519C`, 25 blobs) still had no data
because upstream's splat config for NO1 has no segments for them. They are
recoverable mechanically: `graphics_banks.json` names each blob by its VRAM
address, so `offset = addr - 0x80180000` and `size = next symbol - addr` gives
the bytes straight from the user's disc; `src/st/no1/gfx_blobs.c` includes them
as `u8 <sym>[]` arrays.

One collision surfaced: `D_801905E4` is also defined by RNO2's `stage_data.c`
(the inverted-twin stage), so it joins `stage_dup_syms.cmake` like the other
shared symbols.

Build `dist/SOTN3DSGPULink24-No1Full.3dsx` - NO1 now has its real sprite/gfx
bank tables, so `LoadGfxAsync` gets valid pointers.

## NO1 hardware report (first visit): what works and what is left

Working: **Marble Gallery -> Outer Wall loads**, background tiles correct,
**Outer Wall -> Long Library** works. Not working yet, in the order they should
be attacked:

1. **Wrong colours on enemies and candlesticks.** ~~Expected: NO1's palette
   definition is not extractable (upstream #2401)...~~ **RESOLVED 2026-12-17:**
   the real palette ops are generated from the retail overlay and uploaded;
   Outer Wall / Clock Tower / Inverted Clock Tower colours are correct on
   hardware. (The earlier "not extractable" conclusion was wrong - the raw
   `cluts[]` pointers lead straight to the `pal_def_*` op lists.)
2. **Some rooms crash** (the bottom room of Outer Wall, the room before the
   Doppelganger). Needs a dump: the Luma format is now decoded properly (see
   above), so a single `crash_dump` names PC/LR/FAR and the translation vs
   permission fault - no more guessing.
3. **Outer Wall -> Clock Tower crashed**: this one is very likely the *same bug
   NO1 had*, because NZ1 (and TOP, RCAT, RNO1, RNZ1) still carried the
   one-element `cluts[] = { 0 }` stub. Historically they were switched to
   `Sotn3dsClutsFill()` (`port/3ds/source/cluts_safe.c`, 256 entries -> one
   zeroed palette) to stop the crash; **superseded 2026-12-17**: the dummy is
   gone, all six stages use their real `cluts[]` from `palette_def.c`.
4. **Saving in Outer Wall and loading it shows invisible enemies until the room
   is re-entered.** ~~Not yet diagnosed...~~ **RESOLVED 2026-12-17:** this was
   the same zero-CLUT cause as item 1 (index-0 texels transparent), not a
   missing stage-level `LoadGfxAsync`. With real palettes uploaded, loading a
   save in Outer Wall now shows the enemies (hardware-verified).

### NO1 room crashes: NULL `entity->anim` (guarded)

`crash_dump_00000009` (bottom room of the Outer Wall) and `00000010` (room
before the Doppelganger) are identical:

```
pc=0x00152fac  lr=0x00000000  dfsr=0x5 (Translation)  far=0x0 write=no
```

`pc` -> `UpdateAnim` (`src/dra/alu_anim.c:290`), the `ldrh` of the current
animation frame, and the faulting base is `g_CurrentEntity->anim` = **NULL**:
the entity's sprite bank never loaded. NO1's `spriteBanks[]` still has empty
slots (indices 16..23) that this tree cannot fill yet.

The code already carries exactly this guard for the PSP build
(`if (!g_CurrentEntity->anim) return -1;`), so it is now enabled for SOTN3DS
too: those entities simply have no animation instead of taking the game down.
Their sprites will be missing/static until the sprite banks are complete - a
data problem, not a crash.

## Blocked warps: the guard was REMOVED (user request, 2026-12-14)

A `Play_PrepareNextStage` guard (patch 0044 + psyz `Psyz_ModuleLinked`) refused
stage changes whose overlay is not linked. It was meant to stop a boss door
from warping into a wrong room, but on hardware it blocked walking **between
areas** as well, which is far worse than the bug it aimed at. Removed together
with its psyz query; the registry (now `patches/psyz/0015-module-registry.patch`)
stays.

So the original symptom is back as it was in 1.4: entering an unlinked boss
overlay (`bo0`-`bo7`, `mar`, `rbo0`-`rbo8`) still warps to the wrong room with
the music dead. The real fix is linking those overlays (`bo3`/`bo5` are
decompiled upstream on the diverged `master` lineage; `bo7` - Cerberus - is
still PS1 assembly upstream).

<details><summary>The removed guard, for the record</summary>

## Blocked warps: refuse the stage change instead of half-performing it (patch 0044)

When a door requests an overlay that is not statically linked (all boss arenas
still in this state: `bo0`-`bo7`, `mar`, `rbo0`-`rbo8`), `Psyz_ModuleOpen()`
returns 0 and starts nothing - but the engine had already committed the change:
entities destroyed, music muted, new layout loaded with the *previous* overlay's
update tables. On hardware that is the reported "the boss room warps me
somewhere else and the music dies".

Patch `0044-blocked-stage-warp.patch` (with `patches/psyz/0015-module-linked-query.patch`
for the query) checks the destination *before* `MuteSound()` in
`Play_PrepareNextStage`:

- `Psyz_ModuleLinked(name)` reports availability without starting anything;
- the destination comes from `func_800F16D0()`, looked up in `g_StagesLba[]`
  **after clearing `STAGE_INVERTEDCASTLE_FLAG`** (the disc table only lists the
  forward stages; the engine XORs the id for the inverted castle);
- if it is not linked: trace `STAGE BLOCKED stage=.. ovl=.. not linked`, set
  `g_GameStep = Play_Default` and `break` - the room stays, the music keeps
  playing, the door simply does not open.

This is deliberately a no-op rather than a fallback room: spawning somewhere the
engine did not set up is the failure being removed. It does **not** make those
bosses fightable - see the per-overlay status table above; `bo5` and `bo3` are
decompiled upstream (v1.5 sync pending) but `bo7` (Cerberus) is still PS1
assembly upstream, so it cannot be linked at all until that is decompiled.

## v1.4 -> v1.5 sync: dry run (non-destructive)

Method: a fresh export of tag `v1.5` into `/tmp/up15` (a throwaway git repo),
then the frozen patch series applied **cumulatively** with `git apply`
(`tools/verify_patches.sh` proves the same series reproduces the v1.4 tree).

```
cumulative: clean=45  failed=4
failed: 0011-native-dub-state, 0017-sel-reset-primitives,
        0018-sel-reset-gpuusage, 0037-save-layout-and-mod-layer-tables
```

That matches the independent risk analysis exactly:

- **0011** anchors on `ModJpDubTable`, which v1.5 rewrote *and* shortened
  (it deleted the `didYouNot` member), so it must be re-authored, not refuzzed.
- **0017 / 0018** anchor on `case Upd_Eng_MenuInit:` and the top of `Update()`
  in `src/st/sel/2C048.c`; v1.5 inserted its `MOD_PTBR` block between them.
- **0037** carries the native mod layer tables, which are derived from the
  *disc*: they have to be re-derived from the v1.5 generated data anyway.

Everything else (45/49) applies textually, including the whole Maria series
(0040) and the stage-module plumbing (0036/0042/0043) - `src/pc/**` is
untouched by v1.5.

### What the sync still needs beyond the patches

1. **Regenerate the generated stage data** (`src/st/*/gen`, `src/boss/*/gen`:
   42 dirs today) from the **v1.5 disc** with the v1.5 tree's asset config -
   v1.5 moved every LBA in `include/lba_us.h` and changed stage data.
2. **Re-derive the native tables** (0037 `g_ModRoomsLayersNative`, 0033
   `g_ModGfxBanksNative`) from that new generated data.
3. **Port tuning**: `MOD_DRA_PAD` 40 -> 104 and `MOD_DATA_PAD` 64 -> 60
   (their layout checker), and `MOD_CHARMENU` (see below).
4. **Full re-verification**: PC baseline, boot, Maria (Saturn + PSP), saves
   including a v1.4-era save (`MOD_FLAG_BOSSES_ON` migration), stage links,
   and the water room (the `g_ModDub` struct grew ~1 KB).

### The new pause menu (Richter / the Marias) on 3DS

v1.5 adds `MOD_CHAR_MENU`: a pause menu for the non-Alucard characters. Its
drawing code lives in `mods/sotn-ultimate/src/menu/charmenu.c` and is shipped on
the disc as **PS1 MIPS code** (built by `tools/build_charmenu.sh` against DRA's
symbols), read at menu-open time into `g_Pix[1..3]` through the demo-key load
(`g_LoadOvlIdx = MOD_CHARMENU_OVL 0x7E`, `CdIntToPos(OFF_BIN_CHARMENU, ...)`).

Verified on the user's v1.5 image: the blob is at **sector 0xCCD5**, starts with
`MOD_CHARMENU_MAGIC` (`43 4D 4E 55` = "CMNU") followed by a table of
`0x8008xxxx` pointers and MIPS instructions (`0x27BDFFE0` = `addiu $sp,-32`).
PsyZ has no MIPS interpreter, so a port cannot execute it as-is.

**Plan for the 3DS**: compile `charmenu.c` **natively** (1164 lines, uses only
engine globals/APIs that exist in this tree: `g_MenuStr`, `g_Menus`,
`MenuDrawStr`, `g_Pix`, `g_pads`, ...), set `MOD_CHARMENU_BLOB->magic` at init
instead of loading the overlay (RAM is not the constraint it is on PS1), and
call its entry points directly instead of through the blob's function pointers.
That gives the exact menu the mod ships, with no interpreter.

## v1.5 sync: what it took

Landing the tree on tag `v1.5` needed four things beyond re-applying the series:

1. **Re-authored patches**: `0017`/`0018` (v1.5 moved the `MOD_PTBR` block to the
   top of SEL's `Upd_Eng_MenuInit`, so the primitive/GPU-usage resets now go
   before it), `0011` (`MOD_DUB_STATE` gets a native override: v1.5 deleted
   `ModJpDubTable.didYouNot` and `src/pc/sim_pc.c` now defines `g_ModDub` itself,
   so our hunk for it is obsolete), `0037` (one hunk only: the `StoreSaveData`
   NOTE, because `0011` edits the same lines).
2. **Generated headers**: v1.5's tree will not preprocess without the mod's
   disc-derived headers (`mod_prologue_scroll.h`, `mod_charmenu_portraits.h`,
   `mod_xa_music.h`, `mod_{psp,jp}_xa.h`, `mod_psp_script.h` x17,
   `mod_bal*`, `mar_*`). They are gitignored and produced from the player's own
   discs by `mods/sotn-ultimate/tools/*`. Only the PT-BR one is stubbed, exactly
   as `build_disc.sh` leaves it when `MOD_PTBR` is off. Two gotchas: `NODE` must
   be an **absolute path** (`psp_dub.py` does `os.path.exists(NODE)`), and
   `disks/us` must be the **retail** extraction, not the Ultimate one.
3. **`g_LbaBinDemokey`**: v1.5's `menu_mod_charmenu.h` references it, but it is
   defined in `src/dra/cd.c`, which this port does not compile (psyz replaces the
   CD driver). Port-side definition in `source/lba_demokey.c` with `src/dra/cd.c`'s
   US values - and the sector is real on the v1.5 disc (`BIN/DEMOKEY.BIN` at
   `0x7415`), so it is not a fabricated constant.
4. **Saturn Maria link aliases**: v1.5's `gen_mar_assets.py` emits some animations
   as *linker aliases* (`build/us/mod/mar/mar_alias.txt`, consumed by
   `build_mar.sh` as `mar_syms.txt`) instead of definitions. One binary here, so
   the port reads that file at configure time and turns each alias into a
   preprocessor rename on top of the `MAR_` prefixing.

Result: 1551 translation units compile, the executable links, and the v1.5 disc
boots to SEL on hardware-equivalent settings (`MODULE open=sel`).

Still to do at that point: regenerate the **stage** `gen/` data from the v1.5
disc (the trees compiled then still carried v1.4-derived tables). That was done
afterwards - see "What v1.5 actually changed" below.

### What v1.5 actually changed: code, not stage data

The v1.5 regeneration was run for all 42 `src/st/*/gen` + `src/boss/*/gen` dirs and
the four mod-stage gens, from a fresh v1.5 extraction
(`build/upstream/disks/us-v15`, 314 files). Result: **every extracted payload is
byte-identical** to the 2026-11-11 (v1.4-derived) tables; the aggregate hash of
the 42 asset trees is the same on both discs. The regenerated `.3dsx` has the
same md5 as before regeneration, which is the practical confirmation.

The v1.4 -> v1.5 disc diff is *code and audio layout*:

- 30 stage overlays grew at their **tail** only (e.g. NO3 392760 -> 392896, ST0
  273436 -> 276296); the extracted asset ranges are untouched;
- `DRA.BIN` changed (same size), `BIN/{ARC_F2,BO6RIC2,CENP,MARIA,MARIA2,RIC,RIC2,
  SELRIC2}.BIN` and `BOSS/{BO0,BO2,BO5,BO6,MAR,RBO2,RBO6}` changed;
- `SD/XA_STR1` (505 MB) was re-laid-out, i.e. **every XA music/voice LBA moved**.

Four practical notes for future runs:

1. `disks/us` must stay the **retail** extraction: the mod's `gdn_assets.py`
   reads PS1 palette data from `disks/us/ST/<X>/<X>.BIN`. The v1.5 extraction
   lives beside it as `disks/us-v15`.
2. The tree's own `tools/sotn-disk` extractor **panics** on the mod image after
   33 files (a malformed directory record under `BIN/`); the port's builder
   reader (`builder/sotn3ds_builder/iso.extract`) parses all 314 entries.
3. `gen/layers.h` lists `extern` tilemaps in Go-map order, so it differs between
   runs of identical input; sort before diffing, and don't treat it as data churn.
4. `src/dra/gen` (equipment/accessories) cannot be extracted with the current
   tool (`pointer 0x00000001 precedes RAM base 0x800A0000`) - it fails the same
   way on retail, so it is a pre-existing tooling gap. It still carries the
   mod data from the v1.4 run; DRA.BIN's code changed in v1.5 but the port's
   `mod_balance.h` (the balance tables) was regenerated from the discs.

## Patch series: frozen against v1.5

`tools/verify_patches.sh` prints `PARITY OK` again: the 49 patches export
`5c5173b` (v1.5, from `upstream.lock`) and reproduce `build/upstream` byte for
byte (4788 source paths compared). Four patches were re-authored by hand during
the sync, the other 45 applied unchanged:

- `0011-native-dub-state`: `MOD_DUB_STATE` layers a native override on the PS1
  address (v1.5 now defines the PS1 form unconditionally) instead of the old
  `#if/#else` pair.
- `0017-sel-reset-primitives`: v1.5 inserted its `MOD_PTBR` block directly after
  `case Upd_Eng_MenuInit:`, so the `DestroyAllPrimitives()` reset now goes
  before that block.
- `0018-sel-reset-gpuusage`: same block plus the `Update()` prologue, where the
  `MOD_PTBR` frame hooks moved the `g_GpuUsage` memset; `func_801B27A8` also
  keeps its `otIdx` declaration after the new bounds check.
- `0037-save-layout-and-mod-layer-tables`: only its `StoreSaveData` NOTE hunk
  needed re-anchoring, onto the `{ ... }` block form `0011` now uses.

Nothing was dropped: the two patches the v1.4 freeze dropped
(`0024-3ds-load-player-data`, `0034-cdroom-walkout-native-commit`) are already
gone, and every remaining patch still has a net effect against v1.5 - a patch
whose change v1.5 had absorbed fails to apply, and one that re-applied anyway
would break byte parity.

## RESOLVED (2026-12-17): stage palettes for NO1/NZ1/RNO1/RNZ1/TOP/RCAT

`cluts[]` dummy tables are gone (patch `0059-stage-palettes.patch`):

- TOP, RCAT: the upstream `palette_def.c` + `gen/palette_def.h` already
  existed in the asset tree; the port just had not compiled `palette_def.c`
  and RCAT's palette arrays were still commented out in `gfx_data.c`. Both are
  wired now.
- NO1, NZ1, RNO1, RNZ1: `python3 tools/gen_stage_palettes.py` reads the retail
  `disks/us/ST/<ST>/<ST>.BIN`, follows the header `cluts[]` pointers and
  `pal_def_*` op lists, and generates `src/st/<st>/gen/palette_def.h`,
  `palette_data.h` and `<st>_pal_*.h` (disc data, gitignored). The tracked
  `src/st/<st>/palette_def.c` is a one-line wrapper including
  `<gen/palette_data.h>`. Palette array names from TOP/RCAT were added to
  `port/3ds/stage_dup_syms.cmake` because several stages share names like
  `pal_skeleton`/`pal_02F`.
- With `cluts[]` pointing at real `pal_def_*` op lists, `func_800EA5E4` now
  runs the initial `PAL_BULK_COPY` and uploads the enemy/candlestick CLUTs.
  Hardware-verified (2026-12-17): Outer Wall, Clock Tower and Inverted Clock
  Tower colours fixed; the invisible Outer Wall enemies returned, including
  after loading a save in Outer Wall (so that was also the zero-CLUT
  transparency, not a missing gfx-bank load).

## 2026-12-18 — anti-chapel (RDAI) crash: unlinked destination; link from master

`crash_dump_00000001.dmp` (RTOP -> anti-chapel/RDAI), fully matched to the
`a6b355b38cf8` ELF:

- `pc=0x139968` = `LoadRoomLayer+0x168`, `ldrd r0,[r2]`, `r2=0`, `far=0`.
- `r6=0xb7a3c8` = `g_api`; `[r6,#32]` = `g_api.o.tileLayers`. `r5=0xab18d0`
  = `&tileLayers[48]` (RTOP_rooms_layers is at `0xab1750`, 13 entries, so
  index `(0xab18d0-0xab1750)/8 = 48`).
- Why 48: RTOP->DAI teleport has `roomId=0x88` (valid offset into RDAI's
  rooms[]). RDAI's overlay is not linked in v1.5, so `g_api.o` stayed RTOP;
  `RTOP_rooms` is at `0xab181c` (only `0x81` bytes), `rooms+0x88+4 = 0xab18a8`
  lies in `ring_vertices` and its `.data` byte is `0x30` = 48. Then
  `tileLayers[48].bg` (`.data` at `0xab18d4`) is 0 -> crash.
- Verified against ELF .data: `ab18a0: d0ffd0ff 00000000 3000d0ff 00000000`.

Decision: **link RDAI properly** by porting the completed upstream `master`
RDAI sources (master has 0 `INCLUDE_ASM`; v1.5 has 17) + extracting
`assets/st/rdai` from the retail disc + wiring `GAME_SOURCE_FILES_STAGE_RDAI`/
`SOTN3DS_LINKED_STAGES`/registry. The earlier transition-guard experiment was
reverted (not in the tree/stable) per user preference. The same master
cherry-pick batch can cover Hippogryph (`bo5`) and other boss overlays later.

## 2026-12-18 — RNO0 (Black Marble Gallery) crash fixed: native room-layer table

`crash_dump_00000003.dmp`: `pc=0x133238` (`UpdateGame`, `mods/sotn-ultimate/
src/menu/game_handlers_mod_access.h:92` `ModCastleAccess`), reading
`coll[fg[i]]` with `coll == NULL`; `g_StageId=0x20` (RNO0), `far=0x294`.
`rno0/header.c` defined `g_ModRoomsLayersNative[]` (real `LayerDef*` pointers
for the one non-static `layers[]` table) but still expanded
`MOD_ROOMS_LAYERS` to `g_ModRoomsLayers` (the PS1 byte-offset table in
`mod_rooms.h`). Native code dereferenced those offsets as pointers, got a
bogus LayerDef/tileDef, and `TileDefinition->collision` read as NULL.
Patch `0063-rno0-rno4-native-room-layers.patch` points both RNO0 and RNO4
(Reverse Caverns, not yet linked) at `g_ModRoomsLayersNative` like NO0/NO4.
Test build `dist/SOTN3DSGPU-v15-RNO0Fix.3dsx`, md5 `31325da5eb14`.

## 2026-12-18 — RNO0 Nova Skeleton crash fixed (`crash_dump_00000004.dmp`)

`pc=0x4179ec` in `RNO0_EntityNovaSkeleton` (`src/st/e_nova_skeleton.h:196`)
calling `UnkPolyFunc2(prim)`, which writes `prim->next->...`
(`src/st/prim_helpers.h:209`); `prim->next` was NULL. The v1.5 source
allocated 2 primitives only under `VERSION_PSP` and 1 otherwise, but
`UnkPolyFunc2` always needs two. Upstream master guards it with
`#if defined(VERSION_PSP) || defined(FIX_UB)`; restored that guard in patch
`0064-nova-skeleton-fix-ub.patch` (VERSION_PC defines FIX_UB). Promoted to
stable as `dist/SOTN3DSGPU.3dsx`, md5 `e7249e1fa2e4`; hardware-confirmed.

## 2026-12-18 — no-cherry-pick candidates vs master-needed

Audited v1.5 `src/st` and `src/boss` directly:

- **Can be fixed without upstream master cherry-pick:**
  - **RNO3**: 46 C / 0 ASM; type wiring + `gen/us/palette_def.h`.
  - **RARE**: 29 C / 0 ASM (same as master); needs generated `gen/`.
  - **RPRS/RGDN**: mod sources already present; 3-arg `AnimateEntity`
    compatibility work only.
  - **Boss overlays BO1, RBO0, RBO3, RBO4**: 0 ASM, gen present, wrappers
    exist; need linking/registry. **MAR**: 0 ASM + gen present, wrapper to be
    authored (`boss_mar.c`).
- **Need master cherry-pick (or manual ASM replacement):**
  - **RNO4**: v1.5 5 ASM files + missing `gen/us/` + type wiring (master 8
    ASM files, expanded C).
  - **RLIB**: v1.5 3 ASM + missing data tables (master 0 ASM + asset config).
  - **RDAI**: v1.5 9 ASM + no gen data (master 0 ASM + asset config).
  - **BO3/BO5/RBO7**: master 0 ASM; BO0/BO2/BO4/BO6/BO7/RBO1/RBO2/RBO5/
    RBO6/RBO8 still have ASM in master.

## 2026-12-18 — no-cherry-pick batch implemented (test build `NoPickLinks`)

Test build `dist/SOTN3DSGPU-v15-NoPickLinks.3dsx` (63 sotn patches, 19 psyz
patches) adds **RNO3**, **RGDN**, **RPRS**, **RARE** and boss overlays
**BO1**, **RBO0**, **RBO3**, **RBO4**. Details:

- **RNO3**: patch `0067` fixes the `s16**`/`SpriteParts*` clash in
  `header.c` and fills `ModGfxBanksNativeInit` at module start.
- **RGDN/RPRS**: patch `0068` drops the two trailing `explosion` arguments
  in the mod's `e_cave_troll.h` (same decomp leftover already fixed in v1.5
  `rno4/unk_55D5C.c`); many duplicated mod/stage globals were added to
  `stage_dup_syms.cmake`.
- **RARE**: patch `0069` adds extraction segments to `config/assets.us.yaml`
  (from `sotn-assets info`, generated from the retail disc) plus wrappers
  (`sprite_banks.c`, `palette_def.c`, `graphics_banks.c`, `layers.c`,
  `tilemaps.c`, `stage_data.c`) and data tables `e_red_door_tiles.c` /
  `background_block_init.c`. Generated `gen/` files are not committed.
- **Boss overlays BO1/RBO0/RBO3/RBO4**: registered in `3ds_module.c`
  (`patches/psyz/0019`) and built from existing v1.5 sources/wrappers.
- **RGDN/RPRS black screen at ~1 fps**: reproduced in Azahar (stuck in
  `HandleNowLoading` at `Play_LoadStageSfx`, `gstate=4 gstep=7`). Three
  causes fixed: wrappers missing `PfnEntityUpdates`/layout publication
  (`0070`), overlay registry missing the disc names `TE3`/`TE4` (psyz
  `0020`), and `sim_pc.c` asking for nonexistent `ST/TE3/SD_ZTE3.VH` and
  `ST/TE4/SD_ZTE4.VH` instead of the built `SD_ZKTE3`/`SD_ZKTE4` banks
  (`0071`). Hardware-confirmed and **promoted to stable** as
  `dist/SOTN3DSGPU.3dsx`, md5 `f537b224f9fc` (65 sotn / 19 psyz patches).

### Boss overlay identities

| overlay | boss / purpose | v1.5 status |
|---|---|---|
| BO0 | Olrox | **linked** (patch `0038`; native C; hardware-confirmed full fight, small issues pending report) |
| BO1 | Granfaloon / Legion | **linked** (v1.5 0 ASM) |
| BO2 | Minotaur & Werewolf | **linked** (patch `0037`; native C + generated `pcdata`; Maria tested, Alucard cutscene pending) |
| BO3 | Scylla (+ Scylla Wyrm) | master 0 ASM; v1.5 5 ASM |
| BO4 | Doppelganger | **linked** (patch `0036`; native C + generated `pcdata`; known cosmetic pixel-line issue) |
| BO5 | Hippogryph | master 0 ASM; v1.5 9 ASM |
| BO6 | Richter Belmont / Shaft | 4 ASM |
| BO7 | Cerberus | **linked** (patch `0035`; native C, no ASM stubs) |
| MAR | **Marble Gallery Clock Room** (not a boss) | needs master data/config |
| RBO0 | Fake Trevor / Grant / Sypha (Reverse Colosseum) | **linked** (0 ASM) |
| RBO1 | Beelzebub | 2 ASM |
| RBO2 | Death | 5 ASM |
| RBO3 | Medusa | **linked** (0 ASM) |
| RBO4 | The Creature (Frankenstein) | **linked** (0 ASM) |
| RBO5 | Doppelganger (inverted) | master 3 ASM |
| RBO6 | Dracula | master 7 ASM |
| RBO7 | Akmodan II | master 0 ASM; v1.5 1 ASM |
| RBO8 | Galamoth | 2 ASM |

## 2026-12-29 — BO7 Cerberus linked

Patch `0035-v16-link-bo7-boss` (with psyz `0032-v16-register-bo7-overlay`)
links the normal-castle Abandoned Mine boss overlay BO7. The reference's
`VERSION_PC` native C implementations were ported under `SOTN3DS` for all 21
`INCLUDE_ASM` functions (`unk_14CE0.c` Cerberus manager/attacks,
`e_breakable_wall.c`, `e_demon_switch_wall.c`, `e_debug_cerberus_gate.c`,
`unk_13258.c` braziers via `e_breakable_with_lighting.h`, and `e_misc.c` via
shared `src/st/e_misc.h`). Added tracked data/wrapper sources
(`background_block_init.c`, `graphics_banks.c`, `layers.c`, `palette_def.c`,
`sprite_banks.c`, `stage_data.c`, `src/pc/bosses/boss_bo7.c`), BO7 asset
segments in `config/assets.us.yaml` (disc-derived `src/boss/bo7/gen/*` stay
untracked), upstream CMake source set/overlay registration, `BO7` in
`SOTN3DS_LINKED_BOSSES`, `EntityCerberusGateDebug` in `STAGE_DUP_SYMS`, the
psyz module registry entry, and regenerated `port/3ds/game_sources.cmake`.
No ASM stubs remain. Hardware-confirmed by the user on 2026-12-29 (arena
gates, boss music, attacks, death and reward all working).

## 2026-12-30 — BO4 Doppelganger linked

Patch `0036-v16-link-bo4-boss` (with psyz `0033-v16-register-bo4-overlay`)
links the normal-castle Doppelganger overlay BO4. Its `INCLUDE_ASM` lines
are PSP-only; the non-PSP branch is native C, so no boss-AI port was needed.
The extra piece was BO4's raw PSX sprite/animation data: added the
reference `pcdata` generator (`tools/pcdata/pcdata.py`, originally from
`sotn-vita` via the rashevskyv/sotn-native reference) and template
`tools/pcdata/src/boss/bo4/d_pc_sprites.c.in`; `tools/v16_3ds_headers.sh`
expands them from the user's `BO4.BIN` into untracked
`src/boss/bo4/d_pc_sprites.c` (496 symbols; replaces the six placeholder
stubs in v1.6's `boss_bo4.c`). Patch `0036` also adds the BO4 CMake source
set/`add_overlay(bo4)`, removes the wrapper stubs, and ports the
`PLATFORM_PSYZ` primIndex guards plus the GCC `UNUSED` placement fix.
`port/3ds` adds `BO4` to `SOTN3DS_LINKED_BOSSES`, regenerates
`game_sources.cmake`, and dedupes 32 shared Alucard/DRA symbols in
`STAGE_DUP_SYMS`. Hardware test: fight works (doors, forms/attacks,
death/reward) and normal Alucard afterimages are unaffected. Known
cosmetic follow-up: a black vertical pixel line appears beside the
Doppelganger sprite (not on normal Alucard; transformations not yet tested);
deferred. RBO5 (inverted Doppelganger) remains unlinked because the reverse
Caverns path is not linked yet.

## 2026-12-30 — BO2 Minotaur & Werewolf linked

Patch `0037-v16-link-bo2-boss` (with psyz `0034-v16-register-bo2-overlay`)
links the normal-castle Colosseum boss overlay BO2. Ported the reference
native implementations for the 7 unmatched functions (`unk_26EF8.c` intro
cutscene controller, `unk_224DC.c` fight controller keeping the Ultimate
non-Alucard dialogue-skip mod block, `unk_337D0.c` energy wave/fire
pillars/`EntityWerewolfDeathFlames` with the `gte_stszotz(&otz)` crash fix,
and native `EntityCutsceneDialogue` adapted to v1.6's existing cutscene
helpers). Added the tracked data/wrapper files
(`background_block_init.c`, `graphics_banks.c`, `layers.c`, `palette_def.c`,
`sprite_banks.c`, `stage_data.c`, `src/pc/bosses/boss_bo2.c` with cutscene
symbol ranges), the BO2 `pcdata` template
(`tools/pcdata/src/boss/bo2/d_pc_data.c.in`, generated locally as untracked
`src/boss/bo2/d_pc_data.c`), BO2 assets config/generated `gen/*`, upstream
CMake source set/`add_overlay(bo2)`, `BO2` in `SOTN3DS_LINKED_BOSSES`,
regenerated `game_sources.cmake`, 19 shared Minotaur/Werewolf symbols in
`STAGE_DUP_SYMS`, and the psyz module registry entry. Hardware test:
fight works with Maria (doors, attacks, death/reward). Pending hardware
test: Alucard intro/outro cutscene path (user has not reached the Colosseum
with Alucard yet). Observation: the boss-spawn flames appear anchored to
the screen while moving; the spawn-flame entity/draw-env code is unchanged
stock v1.6 code, so this is believed stock behavior and left as-is.

## 2026-12-30 — BO0 Olrox linked

Patch `0038-v16-link-bo0-boss` (with psyz `0035-v16-register-bo0-overlay`)
links the normal-castle Olrox boss overlay BO0. Ported the reference native
`e_true_form.c` implementation for all 36 `INCLUDE_ASM` functions
(normal/true form, head/tail/hands, lasers, fireballs, etc.), added the
tracked `bss.c` and `src/pc/bosses/boss_bo0.c` wrapper, named the
`ET_OlroxLaser` `unkA8`/`unkAC` fields in `include/entity.h`, and ported the
`e_normal_form.c` signed-literal and `e_olrox_drool.c` `UNUSED` placement
fixes. No `pcdata` needed (BO0 assets/config/gen already present). Added
`SOURCE_FILES_BOSS_BO0`/`add_overlay(bo0)`, `BO0` in
`SOTN3DS_LINKED_BOSSES`, regenerated `game_sources.cmake`, 12 shared
Olrox/marionette symbols in `STAGE_DUP_SYMS`, and the psyz module registry
entry. Hardware-confirmed by the user: full fight works from start to
finish; small issues to be reported later.
