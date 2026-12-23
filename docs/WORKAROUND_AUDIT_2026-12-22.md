# Old-workaround audit (2026-12-22)

Prompted by the red-door glow bug: a temporary HUD palette-skip in
`port/3ds/source/c3d_rasterizer.c` (`if (t->tpage == 0x1F) continue;`) was
left active long after `Play_Init` started loading the HUD gfx banks. Because
the red-door glow also uses `tpage=0x1F`, the skip silently froze its
color-cycling palette (`PAL_CC_RED_EFFECT_B = 0x16D`). Removing it fixed the
door at 60 fps with no decode-cost increase (see
`docs/RED_DOOR_GLOW_RESEARCH.md`).

This audit scans the port tree, patch series, psyz 3DS platform and
`docs/WORKAROUNDS.md` for other old workarounds with the same failure mode:
narrow condition or early return that fixes one symptom but silently blocks
correct behavior later.

## Already removed / resolved from this class

- **`tpage == 0x1F` palette-skip** — removed 2026-12-22 (this fix). Was
  intended as a temporary HUD decode-workaround before HUD loading existed;
  it blocked palette animation for every other page-0x1F sprite (red door
  glow). Hardware-confirmed on stable `3c673e1fd8b1`.
- **Direct-boot `Play_Init` skip** — removed 2026-12-17 (title-screen fix);
  now runs `LoadGfxAsync(ANIMSET_DRA(1))` etc. `Play_Init` also still has the
  `InitStatsAndGear` fallback for character-select `Play_Reset` (benign,
  `WORKAROUNDS.md #2`).
- **Blocked-warp transition guard** — removed by user request; replaced by
  actually linking stages (`0036`+) rather than suppressing transitions.
- **White-squares `MAX_SPRT_COUNT` bump** — reverted; pool now stays 0x200.
- **Offscreen draw-area rejection** — superseded for known targets by CPU
  software rasterization into `vram[]` (`offscreen_area_active()` checked
  before `bounds_intersects_area()` for polygons, lines, sprites). The old
  vertical-disjoint rejection remains as a fallback only for unrecognized
  temporary areas; it could still drop a future offscreen target if it is not
  vertically disjoint from the visible frame, so any new render-to-VRAM effect
  should be verified against this path.

## Still-active workarounds worth knowing about (reported, not changed)

Priority reflects user-visible impact/risk, not effort.

### 1. NO1 `UpdateAnim` NULL-anim guard hides missing sprite-bank entities
- **Where:** `src/dra/alu_anim.c` (`0048`), `src/st/no1/gen/sprite_banks.h`.
- **Workaround:** `if (!g_CurrentEntity->anim) return -1;` for SOTN3DS
  (same as PSP), preventing crash_dump_00000009/10.
- **Current issue:** NO1 `spriteBanks[]` slots **16..23 are still NULL**
  (generated table has 0s there), so entities using those slots simply have
  no animation (missing/static sprites) in the Outer Wall bottom room and
  room before Doppelganger. The guard is correct as safety, but the data gap
  is still open; don't mistake missing sprites for a renderer bug.
- **Proper fix:** extract/bind NO1 sprite banks 16..23 (or upstream config
  segments), then the guard should never trigger.

### 2. Red-door shaft marker clamp draws default tiles
- **Where:** `src/st/e_red_door.h` (`0049`), mod `no3/mod_layout2.h`,
  `np3/mod_layout*.h` (E_RED_DOOR params `0x90`).
- **Workaround:** `params >= 6` is clamped to row 0 because retail
  `g_RedDoorTiles` tables have at most 6 rows; this stopped an OOB crash on
  the Entrance -> Underground Garden shaft door.
- **Current issue:** the shaft door paints the default row-0 closed/open
  tile set instead of the mod's intended shaft door tiles (`REDDOOR params=...`
  trace once). Cosmetic only; no crash. Low priority unless shaft door visuals
  look wrong on hardware.
- **Proper fix:** give the mod shaft doors an actual tile row in the stage's
  `g_RedDoorTiles` (or make 0x90 marker explicitly mean "no tile paint") and
  drop the clamp.

### 3. `ModApplyDubText()` is a complete no-op on 3DS
- **Where:** `mods/sotn-ultimate/src/menu/game_handlers_mod_balance.h`
  (`0032`), `docs/WORKAROUNDS.md #1`.
- **Workaround:** returns early every frame to avoid writes to `.rodata`
  string literals.
- **Current issue:** changing the Dub row cannot live-update menu strings;
  menus remain whatever variant they loaded with. Gameplay voices are
  unaffected. Could surprise in language/dub testing, but not a rendering
  regression.
- **Proper fix:** writable boot-time string mirror (WORKAROUNDS #1 option B).

### 4. Save-data clamps/migrations still live in gameplay code
- **Where:** `DrawHudSubweapon` subweapon index clamp (`0047`),
  `Play_Reset` `ST BAD-SAVE` handling, save layout conversion (`0037`).
  `docs/WORKAROUNDS.md #2-#4`.
- **Current issue:** old poisoned/early saves are tolerated rather than
  migrated (`subWeapon >= 11 -> 0`; zero-stat saves log but play as-is).
  Normal saves unaffected. Proper fix is save-version validation/migration
  in the save layer.

### 5. Bottom-screen map uses its own painter/palette
- **Where:** `src/dra/5087C.c` map hooks (`0039`) +
  `port/3ds/source/c3d_rasterizer.c` bottom map pass; `WORKAROUNDS.md #8`.
- **Current issue:** second implementation of reveal/flags/secret-passage
  logic and custom amber teleport color; can drift from retail map data.
  User-approved and hardware-tested (teleports/secrets/outlines), so keep.
- **Proper fix:** restore retail map palette (`clut 0x1C0` loader missing) or
  move painter into mod as canonical.

### 6. Stale diagnostic/dead files (no runtime behavior, cleanup candidates)
- `port/3ds/source/cluts_safe.c` is compiled but has **no callers** since
  real stage palettes landed (its own comment says unused).
- `port/3ds/source/cdtrace.c` is still called by `Sotn3dsTrace()`; boot lines
  and rare clamp/FG/module traces write `sdmc:/3ds/SOTN3DS/trace.log`
  unconditionally (one line per boot/event; not the old per-frame spam).
  Keep or gate behind `perf.txt` if zero SD writes are desired.
- `build/upstream/port/3ds/source/gpu_prim_guard.c` and `krom2.c` exist in
  the bootstrapped tree but are not in the `port/3ds` overlay or CMake; stale
  artifacts from earlier experiments.
- Diagnostic hooks `g_prim_skip` (`primskip.txt`), `PERF*` traces and
  `SOTN3DS_GPU_PERF`/`NO_DIRTY` CMake options are opt-in/default-off; safe.

### 7. Shared-GTE color math caveat (from Frozen Shade)
- `NormalColorCol`/`NormalColorDpq` command constants fixed in psyz `0021`
  (white -> correct dark blue). Hardware still looks slightly lighter than
  expected; left as low-priority follow-up, and changing shared GTE color math
  globally would affect stage-name 3D/castle-door/armor-lord effects too.
  Compare against PS1 reference before touching.

## Things checked and *not* found to be old workarounds

- C3D `SOTN3DS_HUD_SLOT_MIN` fixed HUD depth: intentional stereo-depth
  classification, not a rendering skip.
- UV bias/inset, 2× PS1 color modulation, CLUT STP mask classes, offscreen
  software rasterization: targeted correctness fixes (all hardware-tested).
- `SOTN3DS_GPU_NO_DIRTY`, `SOTN3DS_GPU_PERF`, `primskip.txt`,
  `perf.txt`: compile/file-gated diagnostics; absent/off in normal builds.
- `fatal` ready-wait / module guards in psyz: crash-safety guards, not visual
  skips (unlinked stage crashes are tracked separately in `docs/CURRENT_STATE.md`).
