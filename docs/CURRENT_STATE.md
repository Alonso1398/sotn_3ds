# Current state — 2026-11-19 (night)

> **0.0.1 beta release (2026-12-23):** `dist/SOTN3DS.3dsx` (md5
> `7d2d86c949925aae6bc1a558dae477e4`) = `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`;
> release archive `dist/SOTN3DS-v0.0.1-beta.zip` (md5
> `42e64b6e22f7bd3cb5dc964d342a0947`, size 6,427,717; extracts to SD root:
> `3ds/SOTN3DS/SOTN3DS.3dsx` + `.smdh` + README/LICENSE/NOTICE; no game
> data). It moves the install to `/3ds/SOTN3DS/SOTN3DS.3dsx`, makes
> `game.cue` optional (raw single-track `.bin` fallback), defaults to the C3D
> GPU renderer, rejects Ultimate v1.4 in the builder, removes stale
> `saves/`/`logs/` placeholders (real saves are `bu00`/`bu10`), and fixes
> Saturn Maria's Seiryuu dragon loop persisting after the dragon disappears.
> 82 SOTN / 22 psyz patches. CIA remains deferred. Hardware confirmed:
> `/3ds/SOTN3DS/` bundle layout, optional `game.cue`/raw `game.bin` fallback,
> Saturn Maria loaded correctly from an existing save, and the Seiryuu dragon
> sound now stops with the dragon. Release notes:
> `docs/RELEASE_NOTES_0.0.1.md`; packaging:
> `python3 tools/make_release_zip.py 0.0.1-beta`. Tag `v0.0.1-beta` / push
> pending repository transfer to `Alonso1398`.

### Seiryuu dragon sound fix (2026-12-23)

Saturn Maria's Seiryuu sound (`MAR_SFX_SEIRYU`, 0x889) is meant to be a loop
on SPU channels 22/23, released by `SFX_UNUSED_79C` (mode
`SFX_MODE_RELEASE_22_23`) when her dragon finishes. On the 3DS static build
`src/dra/cd.c` is not compiled, so its `ModMarSfxPrio()` call never ran:
`g_SfxData[0x889 - SFX_START].mode` stayed at the retail default (channels
12-19), while `MarSeiryuStop()` released channels 22/23. The loop therefore
only ended when another SFX happened to reuse/steal its channel pair, which is
why the sound sometimes stayed after the dragon vanished. Fix: expose
`ModMarSfxPrio()` from `port/3ds/source/lba_char_sd.c` (the TU that includes
`cd_mod_files.h`) and call it when the sim player overlay loads
(`src/pc/sim_pc.c`, patch `0088-pc-sim-mar-sfx-prio.patch`), matching cd.c's
character selection. This also restores Maria's sound priorities on 3DS.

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
- HUD invisible direct boot fix + HUD 0x1F palette skip removal: DONE (2026-12-22; see `docs/RED_DOOR_GLOW_RESEARCH.md`).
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
`dist/SOTN3DSGPU-v15-Audio-PauseFix2.3dsx`, `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`).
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
- unlinked boss overlays (remaining ones tracked in docs/STAGE_LINKS.md; later linked: Hippogryph `bo5`, Cerberus `bo7` — see latest sections);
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
`dist/SOTN3DSGPU-v15-TitleFix.3dsx` = `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5
`ad11f8625972` (verified on hardware). Supersedes `21d6a5ec3619`. Old test
artifacts (BossGuard/Charmenu/PauseMenu/...-Trace2) removed from `dist/`.
The Konami FMV is still a no-op stub (`func_801B9C80` in
`src/pc/stages/stage_sel.c`), so boot goes straight to the title screen with
no logo movie/sound — accepted.

### 2026-12-17 (later) — 8x8 text encoding fixed, promoted

**Stable now `dist/SOTN3DSGPU.3dsx` = `dist/SOTN3DSGPU-v15-TextEnc.3dsx` =
`dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5 `994fa3365455`** (hardware-verified;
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
`dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5 `d7071c8e79c1`** (hardware-verified;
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
`dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5 `c9d70c2b638e`** (hardware-verified;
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
`dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5 `de124e6de56c`** (hardware-verified;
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
`dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5 `a6b355b38cf8`** (hardware-verified;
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

**Stable (2026-12-23):** `dist/SOTN3DSGPU.3dsx` =
`dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5 **`a095d493cbff`** (81 sotn patches,
21 psyz patches; promoted from `SOTN3DSGPU-v15-RNO0RCENFix.3dsx`);
hardware-confirmed inverted Black Marble Gallery (`RNO0`) <-> Reverse Castle
Center (`RCEN`) direct transition freeze fixed (XA loop livelock holding the
audio lock; psyz patch `0022`, plus boot spawn hook `D_8003C730` clear patch
`0087`); includes all earlier presentation/weapon/ending/map fixes below;
Homebrew Launcher presentation hardware-confirmed (flipped original
castle/moon/lightning pixel icon, original text-only purple title banner,
name `Castlevania: SotN 3DS`, description `Symphony of the Night on New 3DS`,
author `Lualcala`); includes hardware-confirmed all 59 retail weapon overlays
plus Saturn weapons 60-63 (food/throwables/potions, Monster Vial 3, Karma Coin,
Toadstool, Saturn items & Holder L2); see the 2026-12-23 fixes below.
Includes hardware-confirmed prologue Dracula second-form stage
dematerialize/shatter tiles now show the clean arena snapshot (offscreen
`(0x300,0)` X-disjoint detection + framebuffer-source offscreen capture
queue); includes hardware-confirmed post-Dracula prologue scroll showing
correct white/gray
rolling text (patches `0082`/`0083`: ASCII glyph mapping in `func_801B11E8`,
and F_PROLO0/SIM_11 loading the real file buffer+palette instead of the
zeroed SIM_CHR0 stub) + hardware-confirmed Maria/non-Alucard post-Shaft
ending completes from the cliff scene through the credits with real credit
text (patches `0076`-`0081`:
F_END.BIN sim files 14..17, SEL cutscene prim count/crash, local RECT crash
`crash_dump_00000010`, SEL ending PS1 pointer/portrait mapping, credits ASCII
glyph mapping; also fixes Alucard endings) + inverted-castle bottom minimap
fixed to match the 1:1 in-game map (patch `0039`: restore `-1,-1`
reveal-window overhang for the inverted castle, sample blueprint at
destination texel `0xFF-vx/vy`, and make the 4->5 border-aware scaler check
the whole last column/row so isolated corner border pixels stay 1px) +
hardware-confirmed red-door glow animation restored by removing the old
temporary `tpage == 0x1F` palette-skip in `mark_textures_dirty()` (the
color-cycling `PAL_CC_RED_EFFECT_B`/`0x16D` palette now updates the closed
door's `animSet=7` parts; software reference matched visually) + Frozen Shade ice
attack fixed from white by correcting GTE `NormalColorCol`/`NormalColorDpq`
command constants (psyz patch `0021`; color still slightly lighter than
expected — logged for later comparison) + further Cthulhu death offscreen
optimizations (CLUT cache, SWAR black fill, divide-free UV; ~50 -> ~55 fps, no
visual regressions) +
blue-flame candle jitter fix (narrow flip-frame pivot correction; restores
other sprites) + offscreen VRAM render-to-texture rasterization (wolf
transformation/Wolf Rush, RNO2 big room 60 fps, Cthulhu death flame target) +
Summon Spirit background warp + death/game-over transition capture via
framebuffer-source `MoveImage` (PS1 framebuffer -> PS1 VRAM copy, reading the
PICA200 top target as 8x8 Morton-tiled RGBA8) + blue-flame candle jitter fix
(narrow flipped-frame pivot correction) + glass-candle flickering
vertical-line fix (tiny entity-quad UV inset) + fit-mode vertical tile-seam fix
(tiny SPRT_16 UV inset), bottom-right `1:1/FIT` aspect debug toggle, tilemap
layer stereo-depth registration + Hellfire/Cross white effects + rebound-stone
trail + inventory equip cursor + inverted-castle Lesser Demon fireball crash
fix + PS1 texture-modulation 2x gain fix for title/main-menu brightness +
bottom-map teleport amber/opened-secret passages + LIB Lesser Demon projectile
crash fix + Alucard walking black-square/warg-death/Olrox-NO2 + white-squares
fix without performance loss + RNO3/GDN/RGDN/PRS/RPRS/RARE and boss overlays
BO1/RBO0/RBO3/RBO4; includes all previous stable lineage through JP familiars
and PSP Maria). Supersedes `dfbd51f8d4a5` (75 patches/20 psyz),
`40e2bfc644f6` (69 patches/20 psyz),
`3c673e1fd8b1` (69 patches/20 psyz),
`1bdbe5d2d486` (69 patches/20 psyz),
`8f630b3466e2` (69 patches/19 psyz),
`6320327f55db` (69 patches),
`ff819984a3e8` (69 patches), `57a4fb97415e` (69 patches), `ee372dac7641`
(68 patches), `7f794943469a` (69 patches), `15e5c9d8e8d7`
(68 patches), `7a3a3d787dd8` (67 patches), `4ab60bf834c9` (67 patches),
`76f9833cd41e` (66 patches), `282d7638b553` (66 patches), `e438b6565321`
(65 patches), `8746345661c8` (65 patches), `f537b224f9fc` (65 patches),
`a17bd55fa7d1` (60 patches), `e7249e1fa2e4` (58 patches), `31325da5eb14`
(57) and `503a04c35d9e` (56).

**Fixed & hardware-verified in the 2026-12-18/23 arc:**
- **Inverted Black Marble Gallery (RNO0) <-> Reverse Castle Center (RCEN)
  freeze** (psyz patch `0022`, boot spawn fix `0087`; promoted to
  `a095d493cbff`): direct center transition without the usual CD loading-room
  mute left the old RNO0 XA stream active in PsyZ libcd; changing to RCEN's
  XA filter made the audio thread scan/rewind the old stream forever while
  holding the audio lock, deadlocking `Psyz_CdSetXaLoop()` on the main thread.
  The fix stops XA after one failed loop rewind instead of spinning; hardware
  retested repeatedly with no freeze. Also fixed the boot spawn hook leaving
  `D_8003C730=1`, which made forced-spawn transitions keep the current stage.
  Details: `docs/RNO0_RCEN_FREEZE_RESEARCH.md`.
- **All weapon overlays + Saturn weapons + Toadstool + Saturn third-hand
  Holder** (patches `0084`-`0086`; promoted from `AllWeapons3` to
  `5bc11e06e5d4`): all 59 retail weapon IDs and the 4 Saturn mod weapons
  (60-63) are linked for both hands, with missing retail data converted from
  `asm/us/weapon/data/w_XXX.data.s`, BSS/global shims, and Saturn art loaded
  from `WEAPON2.BIN`; Toadstool's null-attacker crash in `func_80113F7C` is
  guarded; the Holder (L2) calls the linked `holder_code.c` directly instead
  of reading the PS1 `MOD_HOLDER_TBL` at `0x8016FFF0`. User hardware-confirmed
  all tested weapons/objects, Toadstool (12-frame retail timing is expected),
  Saturn weapons, and the Holder L2 work; test artifact removed. Details:
  `docs/ALL_WEAPONS_LINK_RESEARCH.md`.
- **Prologue Dracula second-form background shatter tiles**
  (renderer-only; promoted from `DematerializeBgFix` to
  `04b6a0f75e3b`): `EntityDematerializeStageBg` (`st0/3D8F0.c`) captured the
  PS1 framebuffer into offscreen VRAM `(0x300,0)` through a temporary draw
  area whose X range was outside the stage but whose Y overlapped; C3D's
  offscreen check was Y-only and its CPU offscreen rasterizer sampled stale
  `vram[]` for framebuffer pages `0x100/0x104`. Added base-frame X/Y
  offscreen detection and routed axis-aligned 1:1 framebuffer-source
  offscreen captures through the previous-presented-frame capture queue.
  User hardware-confirmed the prologue fight now looks fully correct; test
  artifact removed. Details: `docs/DEMATERIALIZE_BG_RESEARCH.md`.
- **Post-Dracula prologue scroll text/colors** (patches `0082`/`0083`,
  promoted to `5893861dcf75`): `func_801B11E8`'s PC stub forced every glyph
  to `'A'` (`?` via text12); now maps raw ASCII to `0x8700|ch`. And
  `LoadFilePc` had no `SIM_11` case, so F_PROLO0.BIN read the zeroed SIM_CHR0
  buffer and lost the prologue palette (dark-red wrong colors); SIM_11 now
  loads the actual file tileset/palette. User hardware-confirmed the scroll
  looks perfect. Details: `docs/PROLOGUE_SCROLL_RESEARCH.md`.
- **Maria/non-Alucard ending flow + credits text** (patches `0076`-`0081`;
  promoted to `dfbd51f8d4a5`): fixed dark screen after Shaft (missing
  F_END.BIN sim files 14..17), hardware crash `crash_dump_00000009` (SEL
  `SetCutsceneScript` allocated 7 prims but needs 8), `crash_dump_00000010`
  (uninitialised `RECT*` in `SEL_EntityCutscene`), SEL ending script/portrait
  PS1 address mapping (`CutscenePcAlloc`), and credits `?` glyphs. User
  hardware-confirmed ending runs from cliff scene through credits with real
  text. Details: `docs/ENDING_SIM_LOADER_RESEARCH.md`.
- **Inverted-castle bottom minimap 1-texel offset + corner squares**
  (patch `0039` updated; promoted to `40e2bfc644f6`): user screenshots of the
  1:1 in-game map vs custom map showed the custom reveal page missing top/left
  borders and spilling bottom/right borders. Restored the inverted reveal
  window `-1,-1` overhang with negative-coordinate guards, and changed
  blueprint sampling to use the destination texel (`0xFF - vx/vy`) — shifting
  only the window while sampling old `x*4+px` amplified the split. Also fixed
  the remaining 2x2 corner squares by making the 4->5 border-aware scaler scan
  the whole last column/row for border texels instead of only one corner.
  Azahar-confirmed by user: map looks perfect against the in-game map.
  Details: `docs/BOTTOM_SCREEN_MAP.md` (2026-12-22 section).
- **Red-door glow animation** (renderer-only; no SOTN/psyz patch change):
  the closed door's `animSet=7` glow parts use `tpage=0x1F`, and the old
  temporary HUD palette-skip in `mark_textures_dirty()` (`if (t->tpage ==
  0x1F) continue;`) stopped the `PAL_CC_RED_EFFECT_B` (`0x16D`) color cycle
  from invalidating the cached texture. Removed the skip now that `Play_Init`
  loads the HUD gfx banks. Azahar-confirmed pulsing red border at 60 fps with
  unchanged decode counters; software-renderer reference confirmed visually
  the same in Marble Gallery; hardware-confirmed on stable `3c673e1fd8b1`.
  Also added `sw_perf_stubs.c` so GPU-OFF software builds link again (zeroed
  C3D timing counters referenced by shared MainGame code). Details:
  `docs/RED_DOOR_GLOW_RESEARCH.md`; old-workaround audit:
  `docs/WORKAROUND_AUDIT_2026-12-22.md`.
- **Frozen Shade ice/crystal attack (white -> blue)** (psyz patch `0021`,
  `psyz/src/psyz/libgte.c`): `NormalColorCol`/`NormalColorDpq` were passing
  byte-swapped COP2 words (`0x1B04084B`/`0x1304E84A`) instead of `NCCS
  0x0108041B`/`NCDS 0x00E80413`; sf/lm decoded as 0 and saturated colors to
  0/255. Hardware-confirmed no longer white. Color still feels slightly
  lighter than expected — logged for later comparison, possibly display/GTE
  color nuance. Promoted to `1bdbe5d2d486`. Details:
  `docs/FROZEN_SHADE_RESEARCH.md`.
- **Cthulhu death further offscreen performance** (promoted from
  `CthulhuPerf` to `8f630b3466e2`): SWAR constant black fill for the 128x128
  `PRIM_TILE`, cached shaded CLUT across flame quads, and divide-free 1:1 UV
  stepping. Hardware-confirmed ~55 fps with no visual regressions; RNO2 60 fps
  and wolf/Summon Spirit/game-over captures remain correct. Details:
  `docs/WOLF_TRANSFORM_RESEARCH.md`.
- **Blue-flame wall candle jitter fix narrowed** (patch `0075` corrected):
  restored retail UV-only geometry for all single-part flip frames, keeping
  the +1 `xPivot` correction only for `animSet==3 && pose==2 && spriteSheetIdx
  ==1 && flags&2`. Hardware-confirmed: blue-flame candles flicker cleanly and
  large 5-heart pickup, inverted candelabra, explosions, gold sparkle, small
  rising heart, and CHI/RCHI tall candles look fine; promoted to
  `6320327f55db`. Details: `docs/CANDLE_JITTER_RESEARCH.md`.
- **Wolf transformation / Wolf Rush + offscreen VRAM draw targets**
  (renderer-only, patch series unchanged): C3D now CPU-rasterizes temporary
  offscreen PS1 draw areas into `vram[]` (63x63 wolf scratch at
  `(0x200,0x1C0)`, Cthulhu death 128x128 flame target, RNO2 Death Wing's Lair
  80x192 house-shader target) and marks destination dirty without drawing them
  on the visible screen. Optimized with Z-order axis-quad fast path,
  palette/15bpp flat-colour LUTs, inline blend stores, deferred dirty flush,
  and fast clear fill; fixed axis-quad test to accept PS1/Ot Z-order vertices.
  Hardware-confirmed: wolf transformation/Wolf Rush fixed and much faster;
  RNO2 big room 60 fps (Azahar 20->60 fps repro); Cthulhu death improved from
  ~30 to ~55 fps. Promoted to `ff819984a3e8`. Details:
  `docs/WOLF_TRANSFORM_RESEARCH.md`.
- **Summon Spirit background warp + death/game-over transition capture**
  (renderer-only, patch series unchanged): implemented PS1 framebuffer-source
  `MoveImage` capture (queued during update, executed at next present after GPU
  sync before the target clear, reading the top target's portrait RGBA8 8x8
  Morton-tiled layout into PS1 15bpp VRAM). Fixed the Summon Spirit black
  square and its garbled-capture iterations; hardware-confirmed Summon Spirit
  and death/game-over animations fully working; promoted to `7f794943469a`.
  Details: `docs/C3D_FRAMEBUFFER_MOVEIMAGE_RESEARCH.md`.
- **Glass-candle flickering vertical line** (renderer-only, patch series
  unchanged): entity `POLY_GT4` sprites now get the same tiny 0.01-texel UV
  inset on varying U/V axes as tilemap `SPRT_16`s; fixed the flickering 1px
  line beside the glass candles in Marble Gallery. Hardware-confirmed;
  promoted to `ee372dac7641`.
- **Fit-mode vertical tile seams + aspect debug toggle** (patch `0074` +
  renderer): a tiny **0.01-texel horizontal UV inset on `SPRT_16` tilemap
  sprites** keeps nearest sampling inside each tile at the 1.25× horizontal
  fit scale: vertical tile lines are gone in both eyes at every 3D slider level
  and for every player sub-tile position, with tile detail columns intact
  (unlike the earlier 0.5-texel inset). Added a small tappable bottom-right
  bottom-screen button: green `1:1` = pixel-perfect 1:1 stage rendering, amber
  `FIT` = stretched fit. Patch `0074` also registers tilemap layer OT ranges
  for consistent stereo depth. Hardware-confirmed; promoted to
  `15e5c9d8e8d7`. Stereo double-column parity between depth layers remains
  inherently layer-dependent (reverted the integer-parallax experiment).
- **Missing white effect primitives + inventory equip cursor** (renderer-only,
  patch series unchanged): implemented C3D `LINE_G2/F2` rasterization (same
  1px screen-space parallelogram as software DrawLine; fixes rebound-stone
  trail, Agunea lightning, etc.) and a constant-axis half-texel UV bias so
  1-row/1-column textures (Hellfire glow, Crash Cross flash, inventory equip
  cursor) no longer sample the adjacent empty row at a texel boundary. Normal
  varying-U/V textures unchanged. Hardware-confirmed on `WhiteFx`; promoted to
  `7a3a3d787dd8`. Details: `docs/C3D_WHITE_EFFECTS_RESEARCH.md`.
- **Inverted-castle Lesser Demon fireball crash** (`crash_dump_00000008`,
  patch `0073`): the RNZ0 counterpart `EntityLesserDemonFireball`
  (`src/st/rnz0/e_lesser_demon.c:632`) had the same uninitialized
  `uninitializedPrim->x0` null dereference as patch `0072`; fixed to
  `prim->x3 = prim->x0`; hardware-confirmed and promoted to
  `4ab60bf834c9`.
- **Title screen / main menu darkness** (renderer-only, patch series
  unchanged): PS1 textured modulation has a 2x gain (`texel * color / 128`,
  so `0x80` is neutral); the C3D shader multiplied by `color / 255`, rendering
  SOTN's `SetPrimGrey(0x80)` title/menu prims at ~50% brightness. Fixed by
  pre-scaling textured non-raw vertex RGB by 2x (saturating), leaving
  untextured/raw/alpha unchanged. Azahar GPU-vs-software ratios went 0.53 ->
  1.06 (title) and 0.62 -> 1.06 (menu); hardware-confirmed and promoted to
  `76f9833cd41e`. Details: `docs/C3D_COLOR_MODULATION_RESEARCH.md`.
- **Lesser Demon projectile crash** (`crash_dump_00000007`, patch `0072`):
  `func_us_801BCC10` (`src/st/lib/e_lesser_demon.c`, the Lesser Demon
  projectile/effect entity) initialised `prim->x3` from the uninitialized local
  `uninitializedPrim->x0`. The 3DS LTO build materialised it as NULL -> data
  abort reading `0x0c` (PC `0x2ae2f4`, line 636). Fixed to
  `prim->x3 = prim->x0` (the same assignment the PSP branch already had);
  hardware-confirmed after `MapPolish3`.
- **Bottom-screen map polish** (patch `0039` updated + rasterizer cache key):
  teleport rooms (`F_MAP.BIN` index 5) now render dark amber/orange
  `#C88410` instead of white (upper-screen retail tone sampled from the user's
  screenshot is `#FF8400`; bottom map uses the darker matching tone). Opened
  secret passages now remove the wall texel by simulating
  `DrawSecretPassageOnMap()` from `D_800A2BC0` + `g_CastleFlags`, including the
  180-degree mapping for the inverted castle. The map cache is additionally
  keyed on `Sotn3dsMapSecretState()` so opening a secret rebuilds immediately.
  Hardware-confirmed on `MapPolish3` (maps look fine; amber tone approved).
- **Olrox's Quarters NO2 big room black** (hardware-confirmed fixed by the
  same OffscreenClip change, user tested on stable `e438b6565321`): the room
  previously rendered fully black with only a small strip visible in stereo
  3D; cleared with the offscreen-draw-area fix (almost certainly the same
  class of offscreen temporary draw area / background fill being mapped as
  the viewport; exact primitive not separately traced).
- **Alucard walking black square + giant warg in Entrance during warg death**
  (renderer-only, patch series unchanged): the C3D backend treated temporary
  offscreen PS1 draw areas as the screen viewport. Alucard/wolf afterimage
  `DR_ENV` at `(512,448) 64x64` with `isbg` became a black square top-left;
  warg death's offscreen `(0,256) 128x128` area became a giant warg background.
  Fix captures the frame base draw-area Y range from `PutDrawEnv` and rejects
  primitives while the temporary draw area is vertically disjoint from it.
  Azahar direct NO3 before/after confirmed the black square gone; hardware
  confirmed walking Alucard and warg death; promoted to stable
  `e438b6565321`. Details: `docs/C3D_OFFSCREEN_DRAW_AREA_RESEARCH.md`.
- **Persistent white squares after the Alucard prologue** (renderer-only,
  patch series unchanged): prologue filled the 200-entry texture cache
  (`free=1156K`), NO3 transition caused `C3D_TexInit` failures (`texfail=191`)
  and left dead `used=0` slots that `get_texture()` never reused; every later
  miss returned the white fallback (`novictim~7400/s`, `evict=0`). Fix adds
  unused-slot reuse, synchronous parked-delete drain on ring overflow/
  allocation failure, and a one-entry synchronous eviction retry on
  `C3D_TexInit` failure. Azahar direct-boot and simulated-full-cache tests
  passed (`novictim=0`, `texfail=0`, 60 fps); hardware-confirmed with no
  performance loss and promoted to stable. Details:
  `docs/WHITE_SQUARES_PROLOGUE_RESEARCH.md`.
Linked **RNO3** (Reverse Entrance), **RGDN** (Hell Garden), **RPRS** (Soul
Prison), **RARE** (Reverse Colosseum) and boss overlays **BO1**
(Granfaloon/Legion), **RBO0** (Fake Trevor/Grant/Sypha), **RBO3** (Medusa),
**RBO4** (The Creature); RARE assets are generated from the user's disc via
its `config/assets.us.yaml` segments.
- **RGDN/RPRS black screen at ~1 fps** (user report on first `NoPickLinks`
  test; reproduced in Azahar): three separate bugs in the new links:
  1. `stage_rgdn.c`/`stage_rprs.c` wrappers copied the overlay but never
     published `PfnEntityUpdates = EntityUpdates` or nulled the two
     `g_pStObjLayout*` pointers (GDN/PRS wrappers do) — patch `0070`.
  2. `3ds_module.c` registered `rgdn`/`rprs` but the disc's `ovlName` for the
     inverted twins is **`TE3`/`TE4`**, so the overlay never opened — psyz
     patch `0020` adds the aliases.
  3. `sim_pc.c` selected `ST/TE3/SD_ZTE3.VH` / `ST/TE4/SD_ZTE4.VH` because the
     stage has the inverted flag, but those mod banks are built as the normal
     `SD_ZKTE3`/`SD_ZKTE4` files. `/Play_LoadStageSfx` retried the missing file
     forever (black screen, ~1 fps hardware). Patch `0071` special-cases TE3/TE4.
  Azahar direct boot of `stage=0x31` (RGDN) and `stage=0x30` (RPRS) now opens
  `te3`/`te4`, loads weapons, reaches `gstate=2` (Game_Play) and holds 60
  emulated fps with ~90 cmds / ~19k hit pixels.

**Fixed since v1.5 sync:** 8x8 text (`sotn_str`), 12x16 text (own font +
normalizer), popup strings cut at space, title screen black (removed old
InitSel direct-NZ0 hook), save-room / objGfxId-0 pause resume
(`LoadGfxAsync` short-enum guard), Roman/Maria charmenu magic restore, stage
palettes for NO1/NZ1/RNO1/RNZ1/TOP/RCAT, RNZ1 thrown-bomb NULL write, Clock
Tower palette-animation perf (lazy per-primitive tile decode + CLUT-index LUT
cache, decode-on-use preserved), player sprite shake regression corrected,
**PSP Maria fully fixed (voices/HUD/Circle/world weapon sprites)**. The
audit also restored two patch-0040 hunks missing from
`build/upstream/src/dra/game_handlers.c` (new-game `InitStatsAndGear` + SD_MAR
vab2 load for Maria) and `patches/psyz/0015-module-registry.patch` in
`build/upstream/tools/psyz` (static stage registry; missing it made new-game
NO3 load fail with `g_api.o.rooms == NULL`, crash_dump_00000002).
**MP-recovery outline** (old item 9): user confirms fixed by the candle/STP
semi-transparency work — no longer open.

**Fixed & hardware-verified in the 2026-12-18 arc:**
- **PSP Maria** voices, HUD icons, item drops, Circle two-subweapon swap and
  owl/subweapon/item-crash world sprites (patch `0062`); plus the psyz `0015`
  static stage registry restore and missing patch-0040 `game_handlers` hunks.
- **Black Marble Gallery (RNO0) non-Alucard crash** (`crash_dump_00000003`):
  `rno0/rno4/header.c` now point `.tileLayers` at `g_ModRoomsLayersNative`
  instead of the PS1 byte-offset table (patch `0063`).
- **RNO0 Nova Skeleton crash** (`crash_dump_00000004`): `e_nova_skeleton.h`
  allocates 2 primitives under `FIX_UB` so `UnkPolyFunc2`'s `prim->next` is
  valid (patch `0064`).
- **Alucard familiar pause-resume crash/freeze** (`crash_dump_00000005`): all
  seven servant modules `tt_000..tt_006` are statically linked and registered
  (patches `0065`/`0066` + psyz `0018`); `D_800A036C` has all seven familiar
  bank pairs with correct SD_* lengths; `InitializeServant` guards against a
  missing overlay; `CompMatrix`/`gte_stdp` implemented for Sword.
- **JP-exclusive familiars** (Sprite/Pixie `tt_005`, Nose Devil `tt_006`):
  cherry-picked completed C decomp from upstream `origin/master`, added their
  `include/sfx.h` voice enums; no longer duplicate the previous familiar.
- **MP-recovery outline** fixed by the earlier candle/STP semi-transparency
  work (confirmed by user).

**Open issues (next work):**
- **PSP Maria <-> Saturn Maria voice/sound corruption** (user reports
  2026-12-18, not diagnosed): after playing PSP Maria then switching to
  Saturn Maria, some voices sound weird; the **opposite direction also
  happens** — dying as Saturn Maria then playing as PSP Maria carries over
  some Saturn Maria SFX to PSP Maria. Suspects: VAB slots 1/2 loaded from
  `MARIA2_SD.BIN` vs `MARIA_SD*` (`aPbav_0/1`, stale `g_SimVabId`, or partial
  `SsVabTransBodyPartly` state across character death/switches). Next: trace
  VH/VB loads + PlaySfx ids in both directions.
- **PSP Maria JP dub clips** (`JP_SD.BIN` only; PSP Maria JP falls back to
  the Saturn bank).
- **CD-room / area transition image corruption — FIXED (user reports fixed
  on current stable `1bdbe5d2d486`)** (2026-12-22): `Play_LoadStageChr`
  (`game_handlers.c:664`) calls `MoveImage(&D_800ACD80,0,0x100)`
  (`{0,0,256,256}`) copying the previous framebuffer into VRAM page `0x110`,
  then draws 16 transition wedge primitives (`tpage 0x110`, `D_800A01C0`).
  The framebuffer-source `MoveImage` capture path fixed in stable
  `7f794943469a` for Summon Spirit/death covers it; see
  `docs/WOLF_TRANSFORM_RESEARCH.md`.
- **Richter arms invisible while standing on stairs** (preexisting hardware
  report 2026-12-18 on stable `e438b6565321`, logged for later, not
  diagnosed): when Richter stands on any stair his arms disappear (rest of
  the sprite visible; "not terrible, just funny"). Not yet tested in the
  inverted castle or with Saturn Richter sprites.
- **Red door glow animation — FIXED (hardware-confirmed on stable
  `3c673e1fd8b1`)**: removed the old temporary `tpage == 0x1F` palette-skip
  workaround so `PAL_CC_RED_EFFECT_B` (`0x16D`) updates the glow parts. See
  `docs/RED_DOOR_GLOW_RESEARCH.md`.
- **Old-workaround audit follow-ups** (`docs/WORKAROUND_AUDIT_2026-12-22.md`):
  - `ModApplyDubText()` early-return still skips live dub string updates
    (`WORKAROUNDS.md #1`) — needs writable string mirror if Dub menu switching
    matters;
  - red-door shaft marker clamp (`0049` params `0x90 -> 0`) draws default
    door tiles instead of intended shaft door tiles (cosmetic, no crash);
  - NO1 `UpdateAnim` NULL guard (`0048`) still masks missing sprite-bank slots
    16..23 (entities render missing/static until banks extracted);
  - bottom-map custom painter (`WORKAROUNDS.md #8`) still duplicates retail
    map reveal/palette logic;
  - stale/unused `cluts_safe.c` and old `cdtrace.c` diagnostic traces remain;
    consider cleanup/no-op removal later.
- **Wolf transformation HUD duplicates — FIXED (hardware-confirmed)**: wolf
  form used the same afterimage `DR_ENV` `isbg=1` offscreen area as the
  Alucard walking black square; confirmed fixed by the OffscreenClip change on
  stable `e438b6565321`.
- **Anti-Chapel (RDAI) unlinked / crash** (`crash_dump_00000001`): RDAI is
  unlinked in v1.5; entering from RTOP leaves RTOP's rooms/tileLayers active
  and `LoadRoomLayer` reads a bogus tileLayoutId 48. Decision: port RDAI from
  upstream `origin/master` (fully decompiled, 0 `INCLUDE_ASM`) + extract its
  assets; no transition guard.
- **Other unlinked stages / data gaps** (tree audit 2026-12-18; split by
  whether upstream master code is needed):
  - **Linked in the 2026-12-18 no-cherry-pick batch (test build above):**
    - **RNO3 (Reverse Entrance)** — complete v1.5 C (46 files, 0 ASM), type
      wiring + `gen/us` fixed (patch `0067`).
    - **RGDN (Hell Garden) / RPRS (Soul Prison)** — mod inverted twins;
      fixed the two 3-arg `AnimateEntity` decomp leftovers in
      `e_cave_troll.h` (patch `0068`) + added their duplicate-symbol renames.
    - **RARE (Reverse Colosseum)** — 29 C files, 0 ASM; added its asset
      extraction segments to `config/assets.us.yaml`, generated the `gen/`
      headers from the retail disc, and added the standard wrappers plus
      `e_red_door_tiles.c` / `background_block_init.c` data (patch `0069`).
    - **Boss overlays BO1, RBO0, RBO3, RBO4** — complete v1.5 C (0 ASM) +
      gen data + existing PC wrappers; wired into the static module registry
      (`patches/psyz/0019`).
  - **No master cherry-pick needed, still open:**
    - **MAR** — was incorrectly listed as a boss; it is the **Marble Gallery
      Clock Room** special overlay, not Maria. v1.5 is not actually complete:
      `CA94.c`/`cutscene.c` reference missing animation/portrait data and the
      two portrait rawgfx segments (`0x15F0`, `0x2370`) are skipped in
      v1.5's asset config, so it needs a small master data/config pick.
  - **Needs master cherry-pick (or replacing remaining ASM manually):**
    - **RNO4 (Reverse Caverns)**: v1.5 has 5 `INCLUDE_ASM` files
      (`e_blue_venus_weed`, `unk_44B0C`, `unk_52ED0`, `unk_58A30`,
      `unk_55D5C`), missing `gen/us/`, and type wiring; master has expanded
      decomp (39 C files, 8 ASM) but not zero-ASM.
    - **RLIB (Forbidden Library)**: v1.5 has 3 ASM files and missing
      `D_us_8018xxxx` tables; master has 0 ASM, extra C sources and asset
      config.
    - **RDAI (Anti-Chapel)**: v1.5 has 9 ASM files and no gen data; master
      has 0 ASM + asset config.
    - **Boss overlays** **BO3, BO5, RBO7**: master has 0 ASM while v1.5 still
      has ASM (BO3 5, BO5 9, RBO7 1). **BO0/BO2/BO4/BO6/BO7/RBO1/RBO2/RBO5/
      RBO6/RBO8** still contain ASM in master (BO0 1, BO2 5, BO4 2, BO6 4,
      BO7 6, RBO1 2, RBO2 5, RBO5 3, RBO6 7, RBO8 2).
  - **TEK**: debug/test stage, ignore.
- **Frozen Shade ice attack color still slightly light (follow-up check)**
  (hardware report 2026-12-21 on stable `1bdbe5d2d486`): fixed from pure
  white via psyz patch `0021` (`NormalColorCol`/`NormalColorDpq` GTE command
  constants); Azahar looked right, but on real hardware it still feels a bit
  lighter than expected. Low-priority verification: compare against PS1/
  side-by-side hardware reference and check other `NormalColorCol` users
  (stage-name 3D, castle-door silhouettes, armor lord) before changing shared
  GTE color math further. See `docs/FROZEN_SHADE_RESEARCH.md`.
- **Hell Garden (mod stage) 3D tile movement inconsistency** (hardware
  report 2026-12-20 on `15e5c9d8e8d7`): in the mod-added Hell Garden, some
  background tiles still move at different 3D-slider rates within what looks
  like one layer; standard stages are consistent. Probably a mod layer/order
  or separate tile source; 2D looks fine. Logged for later.
- **Cthulhu death residual performance (~55 fps) — accepted low priority**
  (hardware report 2026-12-21 on stable `8f630b3466e2`): improved from ~30 fps
  to ~55 fps with the offscreen raster optimizations. PERF8 hardware log
  showed the residual is mostly palette flame blending (~2.7 ms/frame peak) +
  scratch decode/flush (~1.0-1.3 ms/frame), not GPU or setup. A further
  blend-loop specialization (`CthulhuPerf2`) gave no clear gain and was
  reverted (`51aed03`); test artifact removed. Remaining gap is small during
  a brief death effect and not worth riskier changes; revisit only if it
  becomes a priority.
- **Minor inherited issues**: rare XA music micro-stutters / occasional early
  loop after 2-3 passes (`docs/C3D_XA_LOOP_KNOWN_ISSUE.md`); free memory low
  (~1.5 MB).
- **Packaging**: `.cia` broken (`.3dsx` is the working dev path); Konami FMV
  stub accepted.


---

## v1.6 branch update (2026-12-25)

The `v1.6` migration branch is now feature-complete for playtesting on New
3DS. Hardware-confirmed on the latest test builds:
- v1.5 saves load; prologue, HOME close/sleep-resume, 3D, minimap, music
  options and new areas Scylla/Hippogryph/Anti-Chapel/Medusa/Forbidden
  Library work.
- Alucard/Richter/Maria System menus now have the native Extra settings,
  Voices, Minimap and Music options; Alucard's cursor alignment is fixed.
- Dub menu text mirrors and Relics menu / N Demon Card / N Demon familiar /
  relic descriptions are fixed (`ebcf8a9`, `4c19734`, `15d57a9`).

Still open on this branch (snapshot from 2026-12-25; since then the CIA, wide
work, RBO6, movement-edge fix and BO7 have been completed — see later
sections): voice-bank Dub switching on 3DS (always retail
PS1 English; menu/cutscene text does switch), Shaft RCEN fight start (RCEN
cutscene script flag corruption fixed; retest needed, otherwise diagnose
`EntityShaft` waiting on `func_80131F68`), PSP<->Saturn Maria voice
carryover, unlinked RNO4/boss overlays (BO6 and others; RBO6/BO7 since
linked). Full details in `docs/V1_6_MIGRATION.md`.


## Renderer DRAWENV background fill fix (2026-12-27)

Old, non-wide issue: in the Royal Chapel (DAI) high rooms with the GTE cloud
entities, the sky was black instead of the game's blue/indigo background
colour. Root cause: `EntityClouds` (`src/st/e_clouds.h`) sets the PS1 draw-env
background colour (`g_GpuBuffers[].draw.r0/g0/b0`), which `SetDrawEnv` emits
as the GP0 `0x02` (or `0x60`) fill rectangle for the whole draw area. The C3D
renderer cleared the top target black and `C3D_ClearImage` only wrote the fill
into `vram[]`, so the visible canvas never received the background fill.

Fix in `port/3ds/source/c3d_rasterizer.c`: `C3D_ClearImage` detects the full
base draw-area background fill and records an opaque content quad at the
start of the frame (using the draw-env RGB), expanding across the wide margins
when wide view is active while preserving 4:3/no-stretch pillars, 384-wide
menus and the title fallback. This also restores other draw-env background
colours (RDAI/BO5 clouds, Outer Wall weather sky, Caverns background, debug
fills). Azahar verified in the Royal Chapel high rooms; the result was
reviewed and approved. `dist/SOTN3DS.3dsx` md5
`5608343ffc1aeadcc84f4cbec57a91cb`; `dist/SOTN3DS.cia` md5
`f86740ba6e5507b370ceb13096fe5e65`.

## Wide-view movement edge fix (2026-12-29)

Wide mode exposes 72 extra px each side; the stock slide gates and slide/dash
edge checks compared screen-space `PLAYER.posX` against the original 0/256
frame, so Down+X jumped instead of sliding (Richter/Saturn Maria/PSP Maria)
and PSP Maria's L1/R1 dash slowed in the extended strip. Patch `0034`
(`src/ric/pl_collision.c`, `src/ric/pl_steps.c`, `src/maria/pl_collision.c`,
`src/maria/pl_steps.c`) routes the thresholds through
`Sotn3dsWideEdgeShift()` (`port/3ds/source/wide_3ds.c` + declaration in
`include/game.h`, `0` fallback on non-3DS), mirroring the `5087C.c` camera
clamp: 0 in 1-screen/centered rooms (save rooms keep exact stock edge
behavior), half the room margin for intermediate widths, `g_WideX` for wide
rooms. Hardware-confirmed by the user for all characters.
`dist/SOTN3DS.3dsx` md5 `34efd2aca08f656a537268b7806aebc1`;
`dist/SOTN3DS.cia` md5 `bf3ccb85cf3ba7909d24880fdf4984b2`.

## BO7 / Cerberus boss overlay linked (2026-12-29)

BO7 (the normal-castle Abandoned Mine boss overlay, `STAGE_BO7 = 0x16`) had
21 `INCLUDE_ASM` functions in v1.6. The reference (`sotn-native`) contains
native C implementations behind `VERSION_PC` for all of them; they were
ported under `SOTN3DS` in patch `0035` (`src/boss/bo7/unk_14CE0.c` Cerberus
manager/heads/fire attacks, `e_breakable_wall.c`, `e_demon_switch_wall.c`,
`e_debug_cerberus_gate.c`, `unk_13258.c` braziers via
`e_breakable_with_lighting.h`, `e_misc.c` via shared `src/st/e_misc.h`;
the PC-only stereo-pan include is skipped). The missing tracked data/wrapper
sources were added (`background_block_init.c`, `graphics_banks.c`,
`layers.c`, `palette_def.c`, `sprite_banks.c`, `stage_data.c`,
`src/pc/bosses/boss_bo7.c`), along with BO7 asset segments in
`config/assets.us.yaml` (local `src/boss/bo7/gen/*` are disc-derived and not
committed), `SOURCE_FILES_BOSS_BO7`/`add_overlay(bo7)` in `CMakeLists.txt`,
`BO7` in `SOTN3DS_LINKED_BOSSES`, regenerated `port/3ds/game_sources.cmake`,
`EntityCerberusGateDebug` in `STAGE_DUP_SYMS` (collides with CHI), and a
new psyz patch `0032-v16-register-bo7-overlay.patch` registering the static
`bo7` module. Parity: 33 SOTN patches and 29 psyz patches. No ASM stubs
remain for BO7. Hardware-confirmed by the user (arena gates, boss music,
attacks, death/reward). `dist/SOTN3DS.3dsx` md5
`db793da174378d7e8853371a83b14a51`; `dist/SOTN3DS.elf` md5
`4786312b459d06f78f9b6bb2205e2bdb`; `dist/SOTN3DS.cia` md5
`efc6573f47f78eb5e69cc8827d3c6b3d`.

## BO4 / Doppelganger boss overlay linked (2026-12-30)

BO4 (normal-castle Doppelganger, `STAGE_BO4 = 0x1A`) is linked, while RBO5
is intentionally left unlinked because the reverse Caverns path is not
linked yet. The BO4 `INCLUDE_ASM` lines are PSP-only; the non-PSP branch is
already native C. The missing piece was its raw PSX sprite/animation data:
added `tools/pcdata/pcdata.py` (AGPL, adapted from `sotn-vita` via the
rashevskyv/sotn-native reference) and
`tools/pcdata/src/boss/bo4/d_pc_sprites.c.in`; `tools/v16_3ds_headers.sh`
now expands the template from the user's `BO4.BIN` into untracked
`src/boss/bo4/d_pc_sprites.c` (~496 symbols: sprite frame tables and
unarmed animations, replacing the six placeholder stubs in v1.6's
`boss_bo4.c`). Patch `0036` adds `SOURCE_FILES_BOSS_BO4` and
`add_overlay(bo4)` to `CMakeLists.txt`, removes the wrapper stubs, and ports
the `PLATFORM_PSYZ` primIndex guards plus the GCC `UNUSED` placement fix
from the reference. `port/3ds` adds `BO4` to `SOTN3DS_LINKED_BOSSES`,
regenerates `game_sources.cmake`, and dedupes 32 shared Alucard/DRA symbols
in `STAGE_DUP_SYMS`; psyz `0033-v16-register-bo4-overlay.patch` registers
the static `bo4` module. Parity: 34 SOTN patches and 30 psyz patches.
Hardware test by the user: the fight works (arena doors, forms/attacks,
death/reward) and normal Alucard afterimages are unaffected.

Known cosmetic follow-up: a black vertical pixel line appears next to the
Doppelganger sprite (not present on normal Alucard; user has not yet
obtained transformations to test them); deferred for later investigation.

Current artifacts: `dist/SOTN3DS.3dsx` md5
`ec28ae5e13cbca5a1e6401ff6f404d08`; `dist/SOTN3DS.elf` md5
`add9f3039e455194bbab577d2b50481c`; `dist/SOTN3DS.cia` md5
`092bd7dbf10e61eeba5dc22a70df75c4`.

## BO2 / Minotaur & Werewolf boss overlay linked (2026-12-30)

BO2 (normal-castle Colosseum boss, `STAGE_BO2 = 0x1C`) is linked. Ported the
reference native implementations for the 7 unmatched functions
(`unk_26EF8.c` intro cutscene controller; `unk_224DC.c` fight controller,
keeping the Ultimate non-Alucard dialogue-skip mod block; `unk_337D0.c`
energy wave, fire pillars and `EntityWerewolfDeathFlames`, applying the
`gte_stszotz(&otz)` crash fix; and native `EntityCutsceneDialogue` adapted
to v1.6's existing cutscene helpers — `MoveImage`, plain reveal/timer
behavior, `primPortrait` — without pulling in the newer PC voice/language
subsystem). Added the tracked data/wrapper sources
(`background_block_init.c`, `graphics_banks.c`, `layers.c`, `palette_def.c`,
`sprite_banks.c`, `stage_data.c`, `src/pc/bosses/boss_bo2.c`), BO2 `pcdata`
template `tools/pcdata/src/boss/bo2/d_pc_data.c.in` (expanded locally by
`tools/v16_3ds_headers.sh` into untracked `src/boss/bo2/d_pc_data.c`), BO2
assets segments/generated `gen/*`, patch `0037` CMake source
set/`add_overlay(bo2)`, `BO2` in `SOTN3DS_LINKED_BOSSES`, regenerated
`game_sources.cmake`, 19 shared Minotaur/Werewolf symbols in
`STAGE_DUP_SYMS`, and psyz `0034-v16-register-bo2-overlay.patch`. Parity:
35 SOTN patches and 31 psyz patches.

Hardware test by the user: fight works with Maria (doors, attacks,
death/reward). **Pending hardware test:** BO2 intro/outro cutscene path
with Alucard (user has not reached the Colosseum with Alucard yet).
Observation: the boss-spawn flames appear anchored to the screen while
moving; the spawn-flame entity/draw-env code is unchanged stock v1.6 code,
so this is believed stock behavior and left as-is.

Current artifacts: `dist/SOTN3DS.3dsx` md5
`504757fa466acff0e948f3b198d81fa4`; `dist/SOTN3DS.elf` md5
`ff20ae6f7bd2eecd427c658b57e23944`; `dist/SOTN3DS.cia` md5
`45ecb95076036b5cb1316d26125516d3`.

## BO0 / Olrox boss overlay linked (2026-12-30)

BO0 (normal-castle Olrox boss, `STAGE_BO0 = 0x1E`) is linked. Ported the
reference native `e_true_form.c` implementation for all 36 `INCLUDE_ASM`
functions (normal/true form, head/tail/hands, lasers, fireballs, etc.),
added the tracked `bss.c` and `src/pc/bosses/boss_bo0.c` wrapper, named the
`ET_OlroxLaser` `unkA8`/`unkAC` fields in `include/entity.h`, and ported the
`e_normal_form.c` signed-literal and `e_olrox_drool.c` `UNUSED` placement
fixes. No `pcdata` was needed (BO0 assets/config/generated `gen/*` were
already present). Patch `0038` adds `SOURCE_FILES_BOSS_BO0` and
`add_overlay(bo0)` to `CMakeLists.txt`; `port/3ds` adds `BO0` to
`SOTN3DS_LINKED_BOSSES`, regenerates `game_sources.cmake`, and dedupes 12
shared Olrox/marionette symbols in `STAGE_DUP_SYMS`; psyz
`0035-v16-register-bo0-overlay.patch` registers the static `bo0` module.
Parity: 36 SOTN patches and 32 psyz patches.

Hardware-confirmed by the user: the full fight works start to finish. Small
issues were noticed and will be reported later.

Current artifacts: `dist/SOTN3DS.3dsx` md5
`4b78ab7e2e9a17e9781ec60e4f0751a6`; `dist/SOTN3DS.elf` md5
`fa27477a6a59871f0757bdc994474b3e`; `dist/SOTN3DS.cia` md5
`ccbd048252315c95e93b74db0c3f94c7`.

## Confessional-room SEQ crash fixed (2026-12-30)

The Royal Chapel confessional room (and the Master Librarian room) crashed
on entry with a data abort: `PlaySeq` dereferenced a NULL `g_SeqPointers`
entry because the SEQ table is never populated on 3DS. Patch `0039` adds a
NULL guard (`if (g_SeqPointers[index] == 0) return;`) so those rooms load
silently instead of crashing. Root-caused from hardware crash dump
`dumps/crash_dump_00000006.dmp` (Arm11 core 0, translation-section read
fault, FAR `00000000`).

## Confessional bells SEQ implemented (2026-12-31)

The confessional bells (Royal Chapel, `MU_SEQ_CONFESSIONAL_BELLS`) now play
on 3DS. The 3DS backend exposes no SEQ API (`_SsSeqPlay` is not
implemented), so patch `0040` adds a self-contained native chime player in
`src/dra/sound.c` (`PLATFORM_PSYZ` only): it reads the 376-byte `pQES`
header from `ST/DAI/SEQ_DAI.SEQ` and drives the software SPU through
`SsUtKeyOn`/`SsUtKeyOffV` on VAB 3, program 0, ticked per frame. The bells
play and stop correctly on leaving the room (hardware-confirmed). The
Master Librarian room music is SDL/PC-only and stays silent (pending a
later test/fix).

Current artifacts: `dist/SOTN3DS.3dsx` md5
`bfb33f93fce5a2d787716060fc47e6b3`; `dist/SOTN3DS.elf` md5
`ebd07ca002b9ce9570fd07e98cebe5cd`; `dist/SOTN3DS.cia` md5
`9228719481abcd1d3dd9c0c67514e70d`.

## Story dialogue hang fixed (2026-12-31)

All story/history dialogues hung after the first voiced line when playing as
Alucard with the PS1 (retail) dub: the first text box and its voice played,
but the next line never appeared (the prologue included). This was a systemic
XA one-shot (mode-2) teardown deadlock, not a scene-script bug. The XA
end-of-stream detector `func_80133FCC()` has a `MOD_ULTIMATE`-only gate
`if (g_CdStep != CdStep_None) return;` that defers teardown while the CD state
machine is loading a file. On 3DS the mod's PS1 CD descriptor chains (dub /
voice banks, `ModCdBorrow`) arm `g_CdStep = CdStep_LoadInit`, but this target
has no `UpdateCd` driver to complete them, so `g_CdStep` parks at `LoadInit`
and the gate blocks the voice's `CdFadeOut2` teardown forever:
`g_PlayingXaBgmId` is never cleared, and every cutscene `WAIT_FOR_SOUND` /
`SCRIPT_UNKNOWN_11` op waits on it. A hardware `perf.txt` trace confirmed it
(the voice reached `tdone=1` with `cdstep=1`, and no `XAFade` was ever
queued). Patch `0041` scopes the gate to non-3DS
(`#if defined(MOD_ULTIMATE) && !defined(SOTN3DS)`), mirroring the existing
`CharBanks()` guard in `pause_menu/charmenu.c`. Hardware-confirmed by the
user: three story dialogues including the prologue now play end-to-end.

Current artifacts: `dist/SOTN3DS.3dsx` md5
`c2916e6d82102a861358c954cfebb14a`; `dist/SOTN3DS.elf` md5
`16f023827aa5ef5d1fe53c08af1f73ae`; `dist/SOTN3DS.cia` md5
`180b581c9c50f1aa4b49553e668f817a`.
