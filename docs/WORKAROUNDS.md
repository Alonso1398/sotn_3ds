# Workarounds / technical debt

Places where the port or the mod-tree integration was made to **work** by
avoiding a problem instead of fixing it. Each entry says what the workaround
is, why it exists, what it costs today, and what the proper fix looks like.
Nothing here is a bug in gameplay (the workarounds keep the game playable);
they are the things to revisit when there is room.

---


> **v1.6 branch update (2026-12-25):** #1 is superseded on the v1.6 branch by
> the native writable mirror (`g_ModDubMirror`); its copy loop UB was fixed
> in `ebcf8a9`, and menu text switches with the Dub flag. Voice-bank Dub
> switching remains a separate 3DS sim-loader limitation (see
> `docs/V1_6_MIGRATION.md`).

## 1. Dub text: per-frame menu-string patch skipped on 3DS (early return)

**Where**: `mods/sotn-ultimate/src/menu/game_handlers_mod_balance.h`,
`ModApplyDubText()`, called every frame of play from `HandlePlay()`
(next to `ModApplyBalance()`).

**Workaround**:

```c
#if defined(SOTN3DS)
    (void)t; (void)s; (void)d; (void)i; (void)n; (void)psp;
    return;                       // ← skip the whole per-frame patch
#endif
```

**Why**: the mod writes the chosen dub's version of each menu string over
the PS1 string in place (`t->e[i].dst`). Those destinations are string
*literals* and item/enemy names, which are in read-only `.rodata` on the
3DS. Writing them is a permission fault - the port crashed on the first
gameplay frame after the character select set the dub magic.

**Cost today**: menu text does not switch languages live with the Dub row;
the menus keep whatever variant they had at init. Gameplay voices are
unaffected (those come from the sound banks - see the Maria work).

**Proper fix (option B from docs/NO3_BOOT_CRASH_RESEARCH.md)**: a
boot-time **writable string mirror**: at init, copy every string the mod
patches into a RAM table and repoint the menu/defs tables at the copies.
Then `ModApplyDubText()` can write freely, and the Dub row behaves as on
the mod's own builds. This is the same class as the writable
sprite/clut tables we already made for Ric/NP3.

---

## 2. Stats initialisation on the first-boot path (Play_Reset)

**Where**: `src/dra/game_handlers.c`, `Play_Reset` (guarded
`#if defined(SOTN3DS)`), plus the `SOTN3DS_MARIA_SAT` dispatch in
`src/pc/pl_maria.c`.

**Workaround**:

```c
if (D_8003C730 == 0 && g_Status.hpMax == 0) {
    InitStatsAndGear(false);
}
```

**Why**: `InitStatsAndGear()` - the only place that gives a character its
starting HP, hearts, MP and base stats - is called from
`Play_WaitStagePrg`, i.e. only in the *stage-change* chain
(`Play_PrepareNextStage` → …). The character select starts the game at
`Play_Reset`, which skips that chain entirely, so the first stage of a new
game began with a zeroed `g_Status`: 0 HP/hearts, zero base stats (zero
defence = one-hit deaths), and saves written from that state were poisoned.

**Cost today**: none visible - the call is a no-op for stage changes
(`hpMax` is already set) and for save loads (that branch is separate,
`D_8003C730 != 0`).

**Proper fix**: move the stats init to the place the *character* is
committed (character select start), or make `Play_Reset` always run the
initialisation for a new game through a single well-defined entry point,
so the retail stage-change path and the 3DS start path share one code
path. Worth doing when the select screen work is revisited.

---

## 3. Poisoned saves: report, never repair

**Where**: `src/dra/game_handlers.c`, `Play_Reset` (was a repair, now a
`ST BAD-SAVE` trace line only).

**History**: saves written while workaround #2 was active contain
`hp = hpMax = hearts = heartsMax = 0` and `statsBase = 0`. A repair was
implemented, then removed on the user's request so corrupt data is never
masked: the trace logs `ST BAD-SAVE hp=…/…` and the game plays as saved
(empty bar, no hearts). Old saves must be re-made or deleted.

**Proper fix**: a save-format version/migration that recognises the
degenerate status and rebuilds it from the character's defaults at load,
*visibly* (log + an in-game notice).

---

## 4. Subweapon index clamp for old saves

**Where**: `src/dra/5F60C.c` (`DrawHudSubweapon` / load path).

**Workaround**: `if ((u32)g_Status.subWeapon >= 11) g_Status.subWeapon = 0;`

**Why**: early-build saves could hold an out-of-range subweapon index,
which walked past the 11-entry `D_800C52F8` icon table (read as pixel
data → crash).

**Proper fix**: validate and migrate on load in the save layer (see #3),
then drop the gameplay-side clamp.

---

## 5. NP3: PC-only palette fix skipped on 3DS

**Where**: `src/pc/stages/stage_np3.c`, `PatchSlograPalettePc()` behind
`#if !defined(SOTN3DS)`.

**Why**: the PC port patches a PAL_BULK colour count (0x90 → 0x30) in a
palette table that lives in `.rodata`; on 3DS that write faults. The
native loader reads exact file sizes, so the over-long count does not
overflow anything.

**Proper fix**: bake the correct count into the generated table (an
upstream/mod-data fix) instead of patching at runtime.

---

## 6. Mod tables that assume the PS1 memory layout

**Where**: `src/st/no3/header.c`, `src/st/np3/header.c` (gfx/sprite/clut
tables → `MOD_RO`, raw PS1 pointers) and NO0/NO4/RNO0/RNO4's generated
room-def tables (`gen_prs_links.py`, byte offsets before `rooms_layers`).

**Workarounds**:
- native writable copies filled at module start
  (`ModGfxBanksNativeInit`, `g_ModRoomsLayersNative`) instead of using the
  mod's tables directly;
- `patches/sotn-ultimate/0033` and `0035`/`0037` document the details.

**Why**: the mod's tables are PS1 artefacts: absolute overlay addresses
(dereferencing them is a data abort) and linker-layout assumptions that
LTO/`--gc-sections` do not preserve.

**Proper fix**: have the mod's generators emit *relative* references (or
native-pointer tables) so no runtime translation is needed. That is an
upstream (mod) change, not a port one - worth proposing upstream.

---

## 7. Generic stage/player module plumbing

**Where**: `port/3ds/CMakeLists.txt` + `stage_dup_syms.cmake` +
`ric_maria_rename.cmake` + the `port/3ds/ric_maria/` wrappers.

**What it does**: every statically linked stage (and the Saturn Maria's
second compilation of `src/ric`) is compiled with per-module symbol
renaming, and the Maria copy with `-fno-lto` (LTO section-type conflict in
the mod's generated menu-text arrays).

**Cost**: build complexity, longer link times, and the wrappers rely on
`#include`-ing the original sources (a second object per source).

**Proper fix**: make the module symbols uniformly prefixed in the source
tree (as the Saturn decomp does with `mar_`/`ric_`), or build the modules
as real separate objects with a manifest instead of `-D` bulk renames.

---

## 8. Bottom-screen minimap renders its own map image

**Where**: `src/dra/5087C.c` (`Sotn3dsMapCursor`, `Sotn3dsMapFlags`,
`Sotn3dsMapBuild`) + `port/3ds/source/c3d_rasterizer.c`.

**Workaround**: instead of sampling the retail map page (as the top-screen
map does), the port re-implements the retail reveal painter
(`func_800F1B08`'s 5×5 window, 2→1 conversion, index 14 borders) in
software and uploads its own texture. It also simulates opened secret passages
(`D_800A2BC0` + `g_CastleFlags`, `DrawSecretPassageOnMap`) and uses its own
palette (teleport rooms index 5 = dark amber `#C88410`; save rooms red).

**Why**: the retail map page's palette (clut `0x1C0`) has **no loader
anywhere in this tree** - the DRA palette ops cover `0x000/0x100/0x1A1/
0x1D0/0x1F0` and the 4A538 re-upload loop targets rows `0xF0+`. Sampling it
therefore yields black.

**Cost**: a second implementation of the map painter to keep in sync with
the mod's map data (and the 512×512 texture it lives in).

**Update 2026-12-22**: the painter now matches the pixel-perfect in-game map
for both castles, including the previously pending inverted-castle 1-texel
offset and room-corner square fix (stable `40e2bfc644f6`, patch `0039`; see
`docs/BOTTOM_SCREEN_MAP.md`). The custom painter itself remains technical debt
for the palette/reveal reasons above.

**Proper fix**: locate/restore the retail map-palette load (it must come
from the disc-loaded palette bulk) and sample the page instead; or move
this painter into the mod as the canonical implementation for both
screens.

---

## 9. The pause menu is PS1 overlay code; the 3DS compiles it in

**Where**: `mods/sotn-ultimate/src/menu/charmenu.c` +
`port/3ds/source/charmenu_native.c`, patches `0053`, `0054`.

**What v1.5 does**: Richter and the Marias get their own pause menu (two rows,
Commands/System). The drawing code is a PS1 MIPS overlay appended after
`ARC_F2.BIN` (`OFF_BIN_CHARMENU`), read into `g_Pix[1..3]` through the demo-key
CD load and called through a function table that starts with
`MOD_CHARMENU_MAGIC` (`ModCharMenuBlob`). It exists as an overlay only because
PS1 RAM has no room for it in DRA.

**What the port does**: compiles the same C into the binary (`-fno-lto`: it
pulls in `mod_dub_text.h`, which hits the same `g_ModFixedTextBytes` section-type
conflict as the Saturn Maria), points `MOD_CHARMENU_BLOB` at a table built at
compile time with the magic already set, and short-circuits
`ModCharMenuLoaded()` so no CD request is made.

**Why glue was needed**: the overlay was linked against DRA's *symbol table* at
PS1 addresses, so it references symbols our build keeps `static` (`g_Menus`,
`MenuShow`, `D_800A2D68`, `D_8013784C`) and the character SD `CdFile`s that live
in `src/dra/cd.c` (not compiled here — psyz replaces the CD driver). Patch `0053`
exports the four through `MOD_CHARMENU_EXPORT` (a no-op outside `SOTN3DS`), and
`port/3ds/source/lba_char_sd.c` supplies the four `g_LbaSd*` descriptors plus the
mod's real `ModCharSdLocs()`.

**Two traps found while wiring it**:
- the tree's `include/lba_us.h` is retail-generated and has no `OFF_BIN_MARIA_SD`/
  `OFF_BIN_JP_SD`/..., so `cd_mod_char_sd.h` would have pointed the descriptors at
  sector 0: the real LBAs were read from the v1.5 image's directory
  (`MARIA_SD` 0xBC26, `MARIA2_SD` 0xBD97, `RIH_PSP` 0xBF64, `JP_SD` 0xC79E;
  `BIN/DEMOKEY.BIN` cross-checks to 0x7415);
- `ModCharSdLocs()` walks the four descriptors as `sd[1..3]`, i.e. it relies on
  declaration order, which `-fdata-sections` does not preserve: they share
  `section(".data.sotn3ds_char_sd")` and the file is built with
  `-fno-toplevel-reorder`. Verified in the linked ELF (0xb453f8/408/418/428).

**Cost today**: the menu links and the engine calls it. Opening the pause menu
used to hang every character (black screen, `DispatchPackets` walking past
`__bss_end__`) - that was a *pre-existing* port bug, not this patch: DRA's
`MenuDrawImg()` never checked the 512-sprite pool, so a menu frame wrote sprite
512+ into the next GpuBuffer's header and linked it into the OT. Fixed in patch
`0055` (drop the overflow, trace it once per frame); see
`docs/PAUSE_MENU_RESEARCH.md`. Whether the menu legitimately wants >512 sprites
is still to be read off the hardware trace.
`CharBanks()`'s voice-bank reload is inert here either way (`UpdateCd()` is a stub),
so a Dub change does not reload Maria's/Richter's banks on the 3DS.

---

## 10. White squares after playing a while (two separate causes: RESOLVED 2026-12-15, RESOLVED 2026-12-18)

On the v1.5 builds (`v15-*`), after playing for a while and moving between
rooms, **everything renders as white squares** and remains so even going back to
previously fine rooms. First seen after the `v15-Audio` build; the `v15-State`
build also adds `MAX_SPRT_COUNT` 0x200 -> 0x800 (patch 0057) and the pool
census, so either is a candidate. The renderer's `novictim` path returns an
all-white texture when the texture cache cannot supply a page, and `texfail`
counts failed `C3D_TexInit`s - `PERF6` reports both (`novictim=`, `texfail=`,
`evict=`, `free=`), so a hardware run with `perf.txt` present settles it:
`novictim>0` = cache/eviction or VRAM corruption; `texfail>0` = out of memory;
`evict` huge = thrash again.

Related observation (same builds): **some blackout fades go to white instead of
black** - going from the title/main menu into gameplay and back - while normal
room transitions still fade to black correctly. That points at the *transfer*
fade path (a full-screen primitive / blend, not the room fade) rather than at
textures generally; it is listed here because it appeared around the same
`v15-*` builds as the white squares and may share a cause (a primitive drawn
white when it should be black, or a blend/colour field misread).

**RESOLVED (2026-12-15):** the white squares/fades were caused by the temporary
`MAX_SPRT_COUNT` 0x800 change (patch 0057 at the time, reverted): with the
enlarged pool the 12x16 text sprites (sampling the never-uploaded page 6) were
drawn untruncated -> texture keys 830 -> ~1137 -> `tex=200`,
`evict=fulls=120/s`, `novictim` 2600/s -> all-white fallback. With the pool back
at 0x200 the Audio baseline is clean; the sprite pool must not be raised again
until the text page is fixed. (Patch `0057` now names the unrelated
`LoadGfxAsync` terminator fix.)

**RESOLVED (2026-12-18) — second white-square cause (prologue -> NO3):**
reproducible by new game Alucard -> Richter prologue -> Alucard Entrance.
Trace `dumps/trace.log` showed prologue filled `tex=200/200` (`free=1156K`),
the NO3 transition had `C3D_TexInit` failures (`texfail=191`) leaving dead
`used=0` slots, and every later miss failed with `novictim~7400/s evict=0`.
Fix in `port/3ds/source/c3d_rasterizer.c`: reuse unused slots, drain parked
deletes synchronously on ring overflow/allocation failure, and retry a failed
allocation after reclaiming one old cache entry. Hardware-confirmed without
performance loss; stable promoted to `8746345661c8` (see
`docs/WHITE_SQUARES_PROLOGUE_RESEARCH.md`).

## 2026-12-20 — Lesser Demon projectile null pointer (crash_dump_00000007)

**RESOLVED (2026-12-20):** `func_us_801BCC10` (`src/st/lib/e_lesser_demon.c`)
read `uninitializedPrim->x0` into `prim->x3`; the decomp's uninitialized local
became NULL under the 3DS LTO build -> data abort at `0x0c` (PC `0x2ae2f4`,
line 636) when a Lesser Demon fired its projectile. Fixed to use
`prim->x0` (matching the PSP branch) in patch `0072`; hardware-confirmed after
`MapPolish3`. The inverted-castle twin `EntityLesserDemonFireball`
(`src/st/rnz0/e_lesser_demon.c`) had the identical bug and was fixed in patch
`0073` (`crash_dump_00000008`), promoted to stable `4ab60bf834c9`.

## 2026-12-18 — offscreen temporary draw areas (black square / giant warg)

**RESOLVED (2026-12-18):** the C3D backend used the current PS1 draw area as
the screen viewport, so temporary offscreen `DR_ENV` areas rendered onscreen:
Alucard/wolf afterimage `(512,448) 64x64` with `isbg` became a black square
behind the HUD, and the warg-death `(0,256) 128x128` area became a giant warg
background. Fix in `port/3ds/source/c3d_rasterizer.c` (renderer-only): capture
the frame base draw-area Y range after `PutDrawEnv` and reject primitives
whose current temporary draw area is vertically disjoint from it. Hardware
confirmed for walking Alucard and warg death; stable promoted to
`e438b6565321`. See `docs/C3D_OFFSCREEN_DRAW_AREA_RESEARCH.md`.

## 2026-12-18 — Alucard familiars are statically linked on 3DS

The 3DS target compiles `src/servant/tt_000..tt_004` directly and registers
`tt_000..tt_006` in the PsyZ static module registry (`patches/psyz/0018`);
`tt_005/006` (Sprite/Pixie, Nose Devil) are cherry-picked from upstream
`origin/master` (patch `0066`, completed C decomp) with their JP voice enum
values added to `include/sfx.h`. `sim_pc.c`'s familiar bank table now has all
seven servant bank pairs and correct SD_* lengths; `InitializeServant` only
calls `g_ServantDesc.Init` when an overlay was actually loaded.

**Status (2026-12-18):** hardware-confirmed — all seven familiars (Bat, Ghost,
Faerie, Demon, Sword, Sprite/Pixie, Nose Devil) work; stable promoted to
`a17bd55fa7d1`.

**Status (2026-12-18):** stage/boss linking batch hardware-confirmed and
promoted to stable `f537b224f9fc` (65 SOTN patches, 19 psyz patches):
RNO3, RGDN, RPRS, RARE and boss overlays BO1/RBO0/RBO3/RBO4.

