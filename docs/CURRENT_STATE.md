# Current state — 2026-11-19 (night)

## Stable builds

- `dist/SOTN3DSGPU.3dsx` — **60 fps stable GPU build**.
  - Disabled the PC replay recorder on 3DS (it `fwrite`+`fflush`ed SD
    every frame: ~17 ms and continuous bus contention)
  - 60 Hz VBlank cap at present
  - NONBLOCK CPU/GPU overlap + double-buffered vertices (static BufInfo)
  - coalesced per-texture flush + dirty tile-range flush
  - partial palette tile redecode; per-frame budget instrumentation
  - all audio fixes (batching, SPU lock/voice release, XA loop -256,
    VSync clock, mode-2 guard, ring headroom)
  - HOME-close shutdown fix
- `dist/SOTN3DS.3dsx` — software renderer fallback (~19 fps), correct
  graphics. NOTE: the replay fix also helps it, but its CPU rasterizer
  remains the bottleneck; it is not expected to reach 60.

## Performance story (read `C3D_60FPS_ARCHITECTURE_RESEARCH.md`)

The 30 fps ceiling had two layers:

1. **Replay recorder**: `Replay_Init` defaulted to always-record; every
   frame wrote pad+drift to SD and `fflush`ed. That was ~17 ms/frame and
   kept the SD bus busy (explains moving dips + audio micro-stutters).
   Disabled on 3DS (explicit replay/demo still works).
2. **Serialized renderer**: fixed by NONBLOCK overlap + flush coalescing
   + dirty-range flush. With replay removed the build ran **120 fps
   uncapped**, proving the renderer work bought large headroom: the frame
   now comfortably fits 16.6 ms.

Optimizations were worth keeping: they turn a borderline 60 into a stable
60 with 2x headroom, and are prerequisites for stereoscopic 3D and the
bottom-screen map.

## Known issues

- **Rare micro-stutters remain** (likely SD/FS or FCRAM bus occasional
  contention; now that replay writes are gone, much rarer). Documented,
  not blocking.
- XA music loop: start point calibrated (-256); after 2–3 loops it can
  restart early at the correct loop start (clock/threshold; see
  `C3D_XA_LOOP_KNOWN_ISSUE.md`).
- HUD invisible direct boot (postponed); HUD 0x1F palette skip temporary.
- MP-recovery outline unimplemented; fractional 1.25 scale seams.
- `.cia` path broken; `.3dsx` is the dev path.

## Now unlocked / future

- **Stereoscopic 3D** is realistic: we have ~2x headroom at 60 fps
  (120 fps uncapped) and a single-pass C3D pipeline; need a second
  eye/projection pass or shifted geometry and a scene-depth strategy.
- Bottom-screen map: same C3D texture/VRAM path.
- Software renderer: replay fix improves it but CPU rasterizer still caps
  it below 60; not a route to 3D.

---

## 2026-12-15 — v1.5 stable promoted

**Stable:** `dist/SOTN3DSGPU.3dsx` md5 `21d6a5ec3619` (also
`dist/SOTN3DSGPU-v15-Audio-PauseFix2.3dsx`, `dist/sd/3ds/sotn/SOTN3DS.3dsx`).
Built from Ultimate tag **v1.5** (`5c5173b`) + 53 patches, parity green
(`tools/verify_patches.sh`), disc `output/SOTN Ultimate (PS1 Version) v1.5.bin`
(md5 `bff57a70f92e…`, builder knows it).

What is in it over the 1.4 stable:
- v1.5 sync (docs/STAGE_LINKS.md "v1.5 sync"), `include/lba_us.h` regenerated
  from the v1.5 disc (`tools/gen_lba_us.py`, patch `0056`) -> **music starts at
  the beginning, SFX/game-over sound back**; blocked-warp guard removed (area
  transitions work);
- native charmenu (`0053`/`0054` + magic restore in `ModCharMenuInit`);
- pause fixes: `MenuDrawImg` 0x200 sprite bound (`0055`, the pause-hang fix)
  and `LoadGfxAsync` terminator guard (`0057` -> pause resume in save rooms /
  objGfxId-0 rooms);
- perf-gated `STATE` / `STUCK6` traces (perf.txt only).

Verified on hardware: boot, music/SFX, area transitions, saves (old->new),
Alucard/Richter/Saturn Maria pause+resume (incl. save rooms), 60 fps, water
room, bottom map.

Known open issues (unchanged from 1.4 unless noted):
- **garbled text** (12x16 font; page 6/7 never uploaded) - docs/TEXT_RENDERING_RESEARCH.md;
- **black title/logo screens**: raw-VRAM presentation, zero OT primitives
  (`PERF cmds=0 verts=0` at the title); planned fix: full-screen VRAM quad in
  `c3d_rasterizer.c` when a frame had no primitives (see end of
  docs/PAUSE_MENU_RESEARCH.md / plan in session log);
- unlinked boss overlays (Cerberus `bo7`, Hippogryph `bo5`, ~18 total) - docs/STAGE_LINKS.md;
- do NOT raise `MAX_SPRT_COUNT` (white squares/cache thrash) - docs/WORKAROUNDS.md #10.

### 2026-12-17 — title screen at boot fixed (test build `ad11f8625972`)

Root cause of the black screen "before the main menu": the old 3DS dev hook in
`InitSel` (`src/st/sel/34048.c`, patches 0022/0025) skipped `Game_Title` and
called `SetGameState(Game_NowLoading)` with `g_GameStep = 0` -> `Play_Reset`
-> `Play_Init`, which is the **debug stage-select** (`FntPrint` text via the
stubbed 12x16 font = blank black screen, waits for START, default entry
`STAGE_MEMORYCARD` -> main menu). It predated the title screen working; the
proper `Game_Title` path (reached after death) already rendered fine, and
Azahar confirmed it renders at 60 fps (`cmds=14 verts=114 tex=18`).

Fix: removed that hook entirely from the patch series (deleted
`0022-3ds-direct-nz0-boot.patch` and `0025-3ds-direct-load-player.patch`,
trimmed the `34048.c` hunks out of `0026` and `0040`; `34048.c` is back to
v1.5). Normal boot now goes `InitSel` fade-in -> `Game_Title` -> title screen;
`boot.txt` (`stage=`/`player=`/`demo=`) remains the dev direct-boot hook and
still boots ARE at 60 fps. Parity: 51 patches reproduce `build/upstream`.

**Promoted to stable (2026-12-17):** `dist/SOTN3DSGPU.3dsx` =
`dist/SOTN3DSGPU-v15-TitleFix.3dsx` = `dist/sd/3ds/sotn/SOTN3DS.3dsx`, md5
`ad11f8625972` (verified on hardware). Supersedes `21d6a5ec3619`. Old test
artifacts (BossGuard/Charmenu/PauseMenu/...-Trace2) removed from `dist/`.
The Konami FMV is still a no-op stub (`func_801B9C80` in
`src/pc/stages/stage_sel.c`), so boot goes straight to the title screen with
no logo movie/sound — accepted.

### 2026-12-17 (later) — 8x8 text encoding fixed, promoted

**Stable now `dist/SOTN3DSGPU.3dsx` = `dist/SOTN3DSGPU-v15-TextEnc.3dsx` =
`dist/sd/3ds/sotn/SOTN3DS.3dsx`, md5 `994fa3365455`** (hardware-verified;
supersedes `ad11f8625972`).

`port/3ds/CMakeLists.txt` now runs upstream's `tools/sotn_str` compiler
launcher on `sotn3ds-game`, re-encoding `_S("...")` literals into the 8x8
glyph-table indices. Before this every 8x8 string was raw ASCII (+0x20):
`$1` drew as `DQ`, `$25` as `DRU`, uppercase as lowercase shapes, lowercase
as kana/punctuation, and strings without the encoded `0xFF` terminator ran
past their end (some "invisible" text). Hardware report: font is functional
everywhere 8x8 is drawn. Full details in `docs/TEXT_RENDERING_RESEARCH.md`.

### 2026-12-17 (later still) — 12x16 text fixed, promoted

**Stable now `dist/SOTN3DSGPU.3dsx` = `dist/SOTN3DSGPU-v15-Text12.3dsx` =
`dist/sd/3ds/sotn/SOTN3DS.3dsx`, md5 `d7071c8e79c1`** (hardware-verified;
supersedes `994fa3365455`).

The 12x16 renderers (item/equip descriptions, save/load & file-select
messages) are live: real `func_80106A28` compiled on SOTN3DS, plus
`port/3ds/source/text12.c` providing `Krom2RawAdd` (own 16x15 ASCII glyphs,
generated by `tools/gen_font12.py`) and a UTF-8/Shift-JIS/ASCII string
normalizer for the four renderers (patch `0058`). Details in
`docs/TEXT_RENDERING_RESEARCH.md`. Text is now functional on all paths tested
on hardware (8x8 pause/HUD/shop, 12x16 descriptions, SEL messages).

### 2026-12-17 (final) — popup text fix, promoted

**Stable now `dist/SOTN3DSGPU.3dsx` = `dist/SOTN3DSGPU-v15-PopupFix.3dsx` =
`dist/sd/3ds/sotn/SOTN3DS.3dsx`, md5 `c9d70c2b638e`** (hardware-verified;
supersedes `d7071c8e79c1`).

`BottomCornerText` (enemy name / item & gold pickup popups) no longer stops at
the first space: patch `0027` keeps the 64-byte bound but not the `ch == 0`
break (0x00 is the sotn_str space glyph). Text is now complete on every path
tested: 8x8 (sotn_str), 12x16 (own font, patch 0058), SEL messages, and
BottomCornerText popups.

### 2026-12-17 (palette fix) — stage palettes restored (test `de124e6de56c`)

The six stages whose wrappers had the dummy `cluts[]` now upload their real
palette banks: **NO1 (Outer Wall)**, **NZ1**, **RNO1**, **RNZ1**, **TOP
(Clock Tower)**, **RCAT**. Before, `func_800EA5E4()` hit `clut[0] == 0` and
returned immediately, so no enemy/candlestick palette was ever loaded (wrong
colours, and texel-0/zero-palette sprites invisible).

- TOP/RCAT: upstream palette_def.c/gen headers already existed; wired
  `palette_def.c` into the port source lists and restored RCAT's palette array
  definitions in `src/st/rcat/gfx_data.c` (they were commented out pending
  #2401).
- NO1/NZ1/RNO1/RNZ1: new `tools/gen_stage_palettes.py` parses each retail
  overlay's `cluts[]`/`pal_def_*` op lists and writes gitignored
  `src/st/<st>/gen/{palette_def.h,palette_data.h,<st>_pal_*.h}`; small tracked
  `palette_def.c` wrappers include them. Patch `0059-stage-palettes.patch`;
  parity 53 patches; stage palette names added to `stage_dup_syms.cmake`.
- Azahar smoke test: NO1 and TOP boot, run and render.
Test artifact `dist/SOTN3DSGPU-v15-PaletteFix.3dsx` md5 `de124e6de56c`.

### 2026-12-17 (final final) — palette fix promoted

**Stable now `dist/SOTN3DSGPU.3dsx` = `dist/SOTN3DSGPU-v15-PaletteFix.3dsx` =
`dist/sd/3ds/sotn/SOTN3DS.3dsx`, md5 `de124e6de56c`** (hardware-verified;
supersedes `c9d70c2b638e`).

Hardware confirm: Outer Wall (NO1), Clock Tower (TOP) and Inverted Clock Tower
(RTOP) colours corrected; the previously invisible Outer Wall enemies are back,
including after loading a save game in Outer Wall (the earlier "invisible until
room re-enter" report was the same zero-CLUT transparency, not a missing
gfx-bank load).

### 2026-12-17 (post-palette) — RNZ1 bomb-knight crash fixed (test `5f1d065eab94`)

`crash_dump_00000000.dmp` (parsed with LumaTeam's luma3ds_exception_dump_parser):
data abort write at `far=0x19`, `pc=0x49f8ec` `strb r1,[r1,#0x19]` in
`RNZ1 EntityThrownBomb`, the landing explosion (case 2, step_s 0). Source
`src/st/rnz1/e_bomb_knight.c` has an upstream `#ifdef VERSION_US` branch
`other->drawFlags = ENTITY_DEFAULT;` ("other doesn't even exist yet") that
writes through the uninitialised `other` pointer (NULL on 3DS). Patch
`0060-rnz1-bomb-knight-null-other.patch` uses the intended
`self->drawFlags = ENTITY_DEFAULT` path for SOTN3DS (like the non-US branch).
Parity 54 patches. Test build `dist/SOTN3DSGPU-v15-BombFix.3dsx` md5
`5f1d065eab94`.

Crash-dump helper: `tools/parse_crash_dump.sh <dump>` (clones/caches
https://github.com/LumaTeam/luma3ds_exception_dump_parser under
`~/.cache/sotn3ds/`; the parser source is not in this repo).

### 2026-12-17 (final?) — Clock Tower palette-animation perf fix promoted

**Stable now `dist/SOTN3DSGPU.3dsx` = `dist/SOTN3DSGPU-v15-PalettePerf2.3dsx` =
`dist/sd/3ds/sotn/SOTN3DS.3dsx`, md5 `a6b355b38cf8`** (hardware-verified;
supersedes `de124e6de56c`).

Inverted Clock Tower big room (RNZ1 room 10) was 27-30 fps on hardware: palette
rotation ops wrote CLUTs every frame -> whole pages re-decoded (70-80k tiles/s).
Fix (port `c3d_rasterizer.c`): `get_texture()` takes the primitive's UV bounds
and `decode_texture_needed()` decodes only the pending 8x8 tiles inside that
rectangle (+1-tile margin) at decode-on-use time; a CLUT-index + LUT cache
speeds palette-only updates. A first attempt decoded at present time and
reintroduced the player-sprite shake (`docs/C3D_TEMPORAL_SKEW_RESEARCH.md`);
that was corrected (0ad8a77 -> 0965e0c). Hardware: 60 fps in the room, sprites
stable.

### 2026-12-18 — issue register refresh (read this first for open work)

**Stable:** `dist/SOTN3DSGPU.3dsx` = `dist/SOTN3DSGPU-v15-PalettePerf2.3dsx`,
md5 **`a6b355b38cf8`** (62 patches? no - 55 patches; Clock Tower perf +
decode-on-use skew fix + bomb fix + palette fix + text/title/pause all
included).

**Fixed since v1.5 sync:** 8x8 text (`sotn_str`), 12x16 text (own font +
normalizer), popup strings cut at space, title screen black (removed old
InitSel direct-NZ0 hook), save-room / objGfxId-0 pause resume
(`LoadGfxAsync` short-enum guard), Roman/Maria charmenu magic restore, stage
palettes for NO1/NZ1/RNO1/RNZ1/TOP/RCAT, RNZ1 thrown-bomb NULL write, Clock
Tower palette-animation perf (lazy per-primitive tile decode + CLUT-index LUT
cache, decode-on-use preserved), player sprite shake regression corrected.
**MP-recovery outline** (old item 9): user confirms fixed by the candle/STP
semi-transparency work — no longer open.

**Open issues (2026-12-18):**
- **PSP Maria voices/HUD/Circle + garbled attack graphics** (fix built,
  awaiting hardware test: `dist/SOTN3DSGPU-v15-MariaPSP.3dsx`, md5
  `503a04c35d9e`, patch 0062):
  the 3DS static build compiled `src/maria` without the
  `mods/sotn-ultimate/src/maria_psp/mar2.c` glue and without
  `-DMARIA_SFX_MOD`, so `MARIA_PLAY_SFX` expanded to plain `PlaySfx()` with
  PSP voice ids `0x8E6..0x8F5` (PS1 sound table has no such ids -> voices
  silent). Missing glue also left her HUD icon table (`g_ModSubwpnIcons`)
  unset while `MarLoadGraphics()` loads PSP `hud_en`/`items_gfx` over the
  PS1 art -> her HUD subweapon icon sampled wrong coordinates (pieces of the
  real art = scrambled-looking icon); no `g_ModMar2HudIcons` second-slot
  sprite/swap animation; no item-drop frames; no two-subweapon slot state;
  `pl_maria.c` stubs made Circle a no-op. Ported the glue into
  `port/3ds/source/maria_psp_glue.c`, enabled `MARIA_SFX_MOD=1`, and pointed
  `MARIA_player` at `MarPsxInit/Main/Update` (patch 0062). See
  docs/MARIA_RESEARCH.md. Also `verify_patches.sh` caught two patch-0040
  hunks missing from `build/upstream/src/dra/game_handlers.c` (InitStatsAndGear
  + SD_MAR vab2 load for Maria); restored to match the series (parity 56).
- **New-game crash on first c4eb00dce656 test build**
  (`dumps/crash_dump_00000002.dmp`): `pc=0x14b5c8` in `RunMainEngine`
  (`func_800F14CC` inlined) read `g_api.o.rooms` == NULL; stage NO3 never
  loaded because `build/upstream/tools/psyz/psyz/src/platform/3ds/3ds_module.c`
  was missing `patches/psyz/0015-module-registry.patch` (registry only had
  sel/nz0/weapons). Re-applied 0015; test build rebuilt as md5
  `7e7301a95ac3` (NO3_ModuleStart etc. now linked). The c4eb00dce656 file is
  superseded.
- **PSP Maria world attack graphics garbled** (Owls/subweapons/crashes;
  user confirmed HUD icons/voices/Circle now work on `7e7301a95ac3`):
  root cause was load ordering. `InitPlayerMaria()` calls `MARIA_Load()`
  during player-overlay load, queueing the six `wpn_*_img` gfx banks; the
  new-game `BIN/F_GAME2.BIN` tileset load (`SIM_1`, `LoadStageTileset(..., y=0x100)`)
  then writes blocks at VRAM x=0x240..0x2E0, y=0x100/0x180, exactly the
  weapon pages, overwriting them. Upstream `mar2.c` reloads `MARIA_Load()`
  in the overlay's first init at `Engine_Init` (after stage/tileset loads);
  the static glue skipped that reload. Added `Mar2MarkFresh()` +
  `MARIA_Load()` on the first `MarPsxInit` (patch 0062), rebuilt as md5
  `503a04c35d9e`. If any weapon sprite is still wrong after this, the
  remaining suspect is the sprite-part/VRAM render path (documented in
  docs/MARIA_RESEARCH.md).
- **Red door glow animation not rendered** (user report, not yet diagnosed):
  doors transition/open correctly but the glow/sparkle animation does not
  draw. Likely a missing prim/animation path (e.g. `DRAW_*`/blend or entity
  update) - not investigated yet.
- **Wolf transformation HUD duplicates** (user report, not yet diagnosed):
  transforming into wolf shows the wolf transformation/HUD element twice
  (duplicate HUD primitive or HUD re-init on transform).
- **Anti-chapel (RDAI) crash** (`crash_dump_00000001`): RDAI is unlinked in
  v1.5 and the failed overlay load leaves RTOP's rooms/tileLayers under the
  new stage id; the RDAI teleport room offset reads `ring_vertices` as a
  `RoomLoadDef` (tileLayoutId 48) and `LoadRoomLayer(48)` dereferences NULL.
  Decision: **link RDAI from upstream master** (master has 0 `INCLUDE_ASM`
  and full asset extraction config), not a transition guard (guard experiment
  was reverted). See docs/STAGE_LINKS.md.
- **Menu slightly darker than software** (candidates: menu backdrop/blend or
  colour modulation; needs GPU-vs-SW frame diff).
- **Candle jitter** (likely vertex subpixel rounding/transform difference vs
  PS1 fixed-point; compare static candle frame with SW).
- **Unlinked stage/data gaps**: RLIB (extract assets like NO1), RNO3/RNO4
  (palette/sprite type wiring), RARE/TEK (missing gen data), boss overlays
  (bo0-bo7/rbo*/mar; master has more decompiled, e.g. bo5/bo3).
- Long-standing cosmetic: Konami FMV stub (accepted), `.cia` packaging broken.
