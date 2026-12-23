# SESSION STATE - READ THIS FIRST after compaction

> **Last updated 2026-11-22 (supersedes the 2026-11-18 header below, which is
> kept as history).** If you are resuming: read this, then
> `docs/WORKAROUNDS.md` (tech debt), then the doc for whatever you touch
> (`docs/MARIA_RESEARCH.md`, `docs/BOTTOM_SCREEN_MAP.md`,
> `docs/NO3_BOOT_CRASH_RESEARCH.md`, `docs/CURRENT_STATE.md`).

## Stable build (2026-11-22)

`dist/SOTN3DSGPU.3dsx` (and the SD copy `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`,
same md5 `03dd7ee7c8d3`, promoted 2026-12) contains, verified on hardware:

- **60 fps** GPU renderer (C3D, NONBLOCK, flush coalescing/range), audio
  (XA batching, loops, voices), HOME close/exit.
- **31 stage modules** linked: SEL NZ0 **NZ1** NO3 NP3 NO0 LIB CAT NO2 CHI
  NO4 ARE WRP DRE **MAD** ST0 RNO0 **RNO1** RNO2 RCHI RCEN RTOP RNZ0 RNZ1
  DAI **TOP** **RCAT** RWRP CEN, plus the mod's own areas **GDN** (Underground
  Garden) and **PRS** (Cursed Prison), registered under both their directory
  names and the disc table's `ovlName` (`te1`/`te2`). Warp-room marker fix
  (retail tables use `tilesetId 1`), native room-def tables for the mod's
  NO0/NO4/RNO0/RNO4, NP3 native gfx tables. Full audit, progress and remaining
  blockers in `docs/STAGE_LINKS.md`.
- **Save/load** with the mod's layout conversion (SAT4 + retail fallback);
  no silent save repair - a poisoned save is logged as `ST BAD-SAVE`.
- **PS1 semi-transparency** modes 0-3 and **per-texel STP blending**
  (opaque candles, correct map dimming, menu approximation).
- **F_MAP.BIN** loaded at init (the map screen shows the real castle).
- **Bottom-screen minimap** (3DS exclusive): always on, 5 px per map tile
  pre-rendered at 320x320 (512x512 pow2 texture), faithful port of the
  retail reveal painter (`func_800F1B08`: 5x5 window, 2->1, index 14
  borders, partial 13/3), red save rooms, 1 px outlines, player marker,
  FPS digits. Own renderer - it does NOT sample the game's map page.
- **Stereoscopic 3D** (New 3DS): per-primitive depth from the ordering table
  slot, CPU parallax into a double-buffered right eye, driven by the 3D slider
  (0 = single pass, zero cost), HUD on one fixed front-most plane. 60 fps with
  the slider up. Full design + the GPU lessons + the parked polish list in
  `docs/STEREO3D_RESEARCH.md`.
- **Playable Maria, both variants**: Saturn (second compile of `src/ric`
  with `MOD_MARIA_SAT`, option `SOTN3DS_MARIA_SAT`) and PSP (`src/maria`),
  chosen by the select's Version row (`MOD_MARIA_PSP`). Correct sprites
  (346-entry sheet indirection), attacks/specials, voices per dub (JP /
  PSP-English / PS1 copy), enemies with their own sounds, saves.

## Fixed since the last promotion: the water-room slowdown (2026-12)

`docs/PERFORMANCE_ROOMS.md` has the whole investigation. Short version: the
Underground Caverns room with **falling water** (foreground and background, the
same small sprite with many palettes) ran at 10-11 fps and now runs at **55-60**.
Three separate causes, found by measurement:

1. **`C3D_FrameSync()` on every texture-cache eviction** - a full GPU pipeline
   stall, ~4 times per frame in that room. Evicted textures are now parked for
   three frames and freed after `C3D_FrameEnd` (`queue_texture_delete` /
   `process_pending_deletes`). 10 -> 20 fps.
2. **Full 1024-tile page re-decodes triggered by any page write**: the bulk
   `C3D_LoadImage` path passed `changed_cols == NULL`, so a palette write that
   overlapped a CLUT row promoted every intersecting entry to a full re-decode
   plus a 256 KB upload. It now reports the changed columns, decodes write
   straight into the texture, and cache maintenance is one flush per written
   span instead of one syscall per 8x8 tile. `pushus` 84 -> 8 us.
3. **Cache size vs a drifting key set**: the room uses ~100 distinct texture
   keys per frame but **827** distinct keys over a session (palette rotation),
   so an LRU with no slack thrashes. `MAX_VTX` was 65536 (10 MB across four
   vertex buffers) for a measured peak of ~2300 vertices; dropping it to 16384
   returned 13 MB, which paid for `MAX_TEX` 160 -> 200 (101 slots of slack).
   Evictions then stop entirely: `miss=0 evict=0 fulls=0`... except on
   **re-entry** into the room, where LRU is pathological for a *cyclic* working
   set (it evicts exactly the entry needed next). Eviction is now **CLOCK /
   second-chance** (`referenced` bit + moving hand), which fixed the re-entry
   thrash: `evict=0 fulls=0` there.
   **Finally fixed** by halving the cache entry size: page textures are now
   `GPU_RGBA5551` (128 KB instead of 256 KB), so the 200-entry cache covers twice
   the cyclic page/CLUT set. Hardware log: **`evict=0` in 106/106 samples**, mean
   48.7 fps, 74/106 at >=50 fps, `free` 5.4 MB, across repeated entries into the
   room. Remaining: the first-use warm-up and palette-animation dips to ~40 fps.

Do **not** change the decode timing: `docs/C3D_TEMPORAL_SKEW_RESEARCH.md` records
that decode-on-use inside `get_texture()` is what keeps the player/weapon pages
in step with the queued primitives; decoding at the frame flush reintroduces the
Maria/Alucard "shake", and deferring marked tiles caused black geometry.

### Diagnostics are now opt-in

Per-second performance lines (`PERF`, `PERF2`, `PERF3`, `PERF4`, `PERF5`,
`PERF6`) are only emitted when **`sdmc:/3ds/SOTN3DS/perf.txt` exists**. The stable
build writes nothing during play; the same build becomes a measurement build by
touching that file (and `sdmc:/3ds/SOTN3DS/primskip.txt` still selects the
0-3 primitive bisect modes). Boot/crash/transition traces (`MODULE open=…`,
`GPU ot last_slot=…`) remain unconditional because they are event-driven and
cheap.

## Fixed since the last promotion (2026-11-23)

- **Red doors / any fg-layer write crashed** on native builds: the foreground
  layer is generated `const` data (`.rodata`) while the game *writes* it at
  runtime (doors paint tiles, breakables erase them, boss doors and secret
  walls too - 74 sites). Now copied to a RAM buffer per room load
  (`port/3ds/source/fg_layer_ram.c`).
- **Statically linked stages needed more than their overlay copied**: the
  engine globals the stage's own code writes (`PfnEntityUpdates`,
  `g_pStObjLayout*`) must be assigned in the wrapper, and the registry key must
  be the disc table's `ovlName` (`te1`/`te2` for the mod areas).
- `SetMulMatrix` implemented (libgte stub the stages call), `cluts[]` stubs for
  stages without `gen/palette_def.h`, TOP's `g_CutsceneFlags` exported.

## NEXT SESSION: performance / graphics pass

Agenda agreed with the user:

1. **Performance / graphics** (the main topic):
   - text rendering is garbled everywhere (menus, HUD, save slot names) - a
     rendering-path bug, most likely 4bpp glyph CLUT decode;
   - main menu slightly darker than the software renderer (needs a frame diff);
   - candle jitter (sub-pixel rasterisation in `add_vertex`);
   - Konami logo / raw-VRAM screens are black (no OT primitives: they are VRAM
     images, need a presentation path);
   - MP-recovery blend equations unimplemented;
   - optional: 1:1 (4px/tile) or 5px/tile minimap decision - see the summary at
     the top of `docs/BOTTOM_SCREEN_MAP.md`.
2. **PSP Maria** (graphics + voices):
   - her subweapon graphics variants do not load (regular icons show); the mod
     selects them in `mods/sotn-ultimate/src/maria_psp/mar2.c` via
     `g_ModSubwpnIcons`/`g_ModMar2HudIcons`, CD path only;
   - **Circle** should toggle her second subweapon (`MOD_FLAG_MARIA_SUB2`);
   - her JP clips live inside `JP_SD.BIN`, which this port has no separate file
     for, so JP falls back to the Saturn bank.
3. **Boss rooms / connections**:
   - the ~18 boss overlays (`bo0-bo7`, `mar`, `rbo0-rbo8`) have no PC wrappers,
     so every boss door teleport that targets them fails silently;
   - RGDN/RPRS (inverted mod areas) are blocked on the mod enemies' 3-argument
     `AnimateEntity`;
   - RLIB is blocked on missing `D_us_8018xxxx` data tables (the asset pipeline
     can regenerate them - see `docs/STAGE_LINKS.md`);
   - RNO3/RNO4 need the `s16**` vs `SpriteParts*` sprite/palette wiring.

## DONE since the last handoff: minimap (both castles)

The inverted-castle minimap now renders the right rooms with the marker on the
player: retail's own painted page was used as the reference and the builder
matches it at 2559/2560 texels. One ~1px placement question was documented as
open at the time (see the summary at the top of `docs/BOTTOM_SCREEN_MAP.md`);
**RESOLVED 2026-12-22** in stable `40e2bfc644f6` (inverted reveal window
`-1,-1` + destination-relative blueprint sampling + whole-edge border scaler).
All diagnostic dumps have been removed from the build.

`dist/SOTN3DSGPU-Candidate.3dsx` (md5 `f73ea596c769`) is the build to promote:
it is the promoted stable plus NO1/NZ1/TOP/RCAT/RNO1/RNZ1/GDN/PRS stage links,
the safe `cluts[]` tables, the fg-layer RAM copy and the current minimap.

## HISTORICAL: stereo 3D plan (shipped)

Stereoscopic 3D shipped: per-primitive depth from the OT slot, CPU parallax,
slider driven, HUD pinned, 60 fps with the slider up. Future stereo polish
(normalisation, entity bias, per-room tuning) is parked and documented in
`docs/STEREO3D_RESEARCH.md`.

Next targets, in the user's order: **room connections** (Cursed Prison `prs`,
Underground Garden `gdn`, boss overlays, decomp-gap stages) and the **PSP Maria
items** (her subweapon graphics variants, Circle second-subweapon toggle).

## HISTORY: stereoscopic 3D (the plan that shipped)

Plan agreed with the user, researched sufficiently to start:

- **Two render targets** (`GFX_LEFT`/`GFX_RIGHT`) and the scene drawn twice
  with a horizontal offset; today `gfxSet3D(false)` everywhere and a single
  target in `port/3ds/source/c3d_rasterizer.c`.
- **Depth model: per-layer parallax**, not per-object (SOTN is 2D layers):
  backgrounds far, play plane at the screen, foreground near; **HUD pinned
  at zero** to avoid eye strain. Vertex Z is currently 0 for everything; the
  layer/priority information is available where prims are pushed
  (`C3D_PushPrim`, the primitive's tpage/priority/OT slot).
- **Honour the 3D slider**: `osGet3DSliderState()`; 0 = off (skip the
  second pass entirely, no cost).
- **Measure before choosing the fallback**: doubling the draws may or may
  not hold 60 fps (there is ~2x headroom at 60 today). Instrument the
  frame budget (`gpu_fps`, the `bud_*` counters already in the renderer)
  *before* deciding between "30 fps with 3D" and "60 fps, 3D disabled".
- The bottom-screen map pass needs no stereo (it is not part of the scene).

## Open items (in rough priority order)

1. **PSP Maria specifics** (user reports): her subweapon graphics variants
   do not load (regular ones show; the mod picks hers in
   `mods/sotn-ultimate/src/maria_psp/mar2.c` via `g_ModSubwpnIcons`/
   `g_ModMar2HudIcons`, CD path only); **Circle** should toggle her second
   subweapon (state likely `MOD_FLAG_MARIA_SUB2` in that same overlay code);
   PSP Maria's JP clips live inside `JP_SD.BIN` (no separate file in the
   port, so JP falls back to the Saturn bank).
2. **Stage transitions still missing**: Cursed Prison (`prs`), Underground
   Garden (`gdn`) - the mod's new areas, sources under
   `mods/sotn-ultimate/src/{prison,garden}`, no PC wrapper yet; the ~18
   **boss overlays** (`bo0-bo7`, `mar`, `rbo0-rbo8`, no wrappers); the
   decomp-gap stages NO1, NZ1, TOP and the inverted
   RCAT/RLIB/RNO1/RARE/RDAI/RNZ1/RNO3/RNO4.
3. **Cosmetics**: main menu slightly dark (GPU only; needs a frame diff
   against the SW build), candle jitter (sub-pixel rounding in
   `add_vertex`), Konami logo / raw-VRAM screens black (no OT primitives).
4. **Tech debt**: `docs/WORKAROUNDS.md` - read before touching
   balance/dub/menu code, saves, or the map. The dub-text early return is
   the one the user wants revisited (writable string mirror, option B).

## Build / test workflow

- Build: `cd build/upstream && export DEVKITPRO=/opt/devkitpro &&
  cmake --build build/3ds-gpu --target sotn3ds-game_3dsx --parallel 8`
  (adding `-DSOTN3DS_MARIA_SAT=ON` on the configure line for Saturn Maria,
  which is already the cached default in `build/3ds-gpu`).
- **Always `cp -a port/3ds/. build/upstream/port/3ds/` after editing
  `port/3ds`** - a missed copy silently built the old binary twice this
  session.
- Software renderer for A/B comparisons:
  `cmake -S port/3ds -B build/3ds-sw -DCMAKE_TOOLCHAIN_FILE=/opt/devkitpro/cmake/3DS.cmake`
  (+ `SOTN3DS_GPU` OFF).
- Crash dumps: `cd /tmp/luma3ds_exception_dump_parser && python3 -m
  luma3ds_exception_dump_parser <dmp>`, then
  `arm-none-eabi-addr2line -f -C -e build/upstream/build/3ds-gpu/sotn3ds-game.elf <pc>`.
  A `pc=0` with `r9 = &g_api` means a NULL `g_api` callback: look up the
  offset in `GameApi` (that is how `MakeAll` was found).
- Patches 0035-0040 capture the session's build-tree work; `port/3ds`
  carries the port side (stage registry, minimap, Maria second compile).

---

# HISTORY (2026-11-18): the 60 fps work

## What we are working on RIGHT NOW

**Goal: 60 fps on the GPU renderer.** Stable is ~30-34 fps everywhere.

**AUDIO IS DONE (2026-11-18 evening):** batching fixed the 60-fps music
stall; SFX fixed (voice slot release + SPU lock); voices fixed (mode-2
guard); music loops acceptably (baked -256 sector calibration, see
`docs/C3D_XA_LOOP_KNOWN_ISSUE.md` — parked by user decision, do not
revisit unless asked). `dist/SOTN3DSGPU.3dsx` = LoopFinal lineage with
all audio fixes.

**NEXT: 60 fps via texture-cache indexing** (`docs/C3D_60FPS_RESEARCH.md`
Part 1): `get_texture()`/`mark_textures_dirty()` scan all ~160 cache
entries on every VRAM write (dozens/frame). Hash by (tpage, clut), skip
dirty-marking when a write's memcmp shows no change, memcmp-gate palette
writes. Measured headroom: no-decode + noaudio reached ~60, so after
decode-cost work we should get near 60 with everything on.

The measured matrix that defines the problem:

| config | FPS |
|---|---|
| latest stable, audio ON | ~30 |
| latest stable, `noaudio` | ~30–34 |
| no-decode diagnostic (pages decode once, then frozen), audio ON | ~30 in music rooms, high in no-music rooms |
| no-decode diagnostic + `noaudio` | **near 60** |

So: **decode fixed costs + audio contention are the two blockers, roughly
additive.** The full plan with evidence is
**`docs/C3D_60FPS_RESEARCH.md`** (commit `0ffe55d`) — this is the roadmap.

## AGREED NEXT STEPS (user approved: "sounds good")

1. **Audio thread fix (one-liner, do FIRST)**: `3ds_audio.c`
   `threadCreate(AudioThread, NULL, 32*1024, 0x2C, -2, false)` — priority
   0x2C is HIGHER than the game thread and affinity -2 lets it run on core 0
   preempting the game. Fix: pin to core 1 (requires calling
   `APT_SetAppCpuTimeLimit` at boot, e.g. in `game_main.c`) and/or lower
   priority (0x2F+). Then: increase XA prebuffering (CD ring refill in
   bigger chunks), make the CD ring SPSC lock-free (audio mixer and ~20
   `libcd.c` call sites contend on one `RecursiveLock` today).
2. **Texture cache indexing (SECOND)**: `get_texture()` and
   `mark_textures_dirty()` linearly scan all ~160 `TexCache` entries on
   EVERY VRAM write (dozens per frame: 4 player/afterimage slot
   `LoadImage`s + border `ClearImage`s + palette `LoadClut` ticks).
   Entries are now fat (~160 bytes: used_mask[4], pending_tiles[16]).
   Fix: hash/index by (tpage, clut) so writes touch only hit entries; skip
   dirty-marking entirely when a write's memcmp shows no change; memcmp-gate
   palette writes.
3. Measure after each; update `docs/PERFORMANCE.md`.

## Stable build / state

- `dist/SOTN3DSGPU.3dsx` — current stable GPU build, rebuilt at commit
  `b0ea7ce` (includes everything below). **~30 fps, visually good.**
- `dist/SOTN3DS.3dsx` — software renderer fallback (~19 fps), still builds.
- Latest commits: `0ffe55d` (60fps research) > `b0ea7ce` (popup crash fix) >
  `f81d531` (frame pacing analysis) > `f35a5c4` (HUD boot research) >
  `105a434` (afterimage tile mask).

## What is FIXED and working (do not regress)

GPU renderer pipeline, all hardware-verified:
- decode-on-use in `get_texture()` (fixed the one-frame texture skew =
  Alucard "shake" — this timing must be preserved)
- 512→**1024-bit pending tile mask** (`u64 pending_tiles[16]`), fixed
  intermittent black-square afterimages
- one-tile dilation of pending masks; LRU eviction on cache overflow
- vertex-color passthrough for textured prims (blue afterimages; some
  previously invisible enemies became visible — KEEP)
- depth-scaled dirty rects (halfwords→texels, ×4/×2/×1 by tpage depth)
- row memcmp/memcpy fast path in `C3D_LoadImage`
- area rejection before `get_texture()` (off-screen prims don't decode)
- hoisted `decode_tile_fast()` (page/CLUT/depth outside pixel loop)
- temporary HUD palette-skip (`if (t->tpage == 0x1F) continue;` in
  `mark_textures_dirty` CLUT path — remove when HUD loading is fixed)
- opaque black clear (0x000000FF), V-flip (1 - v/256), draw-area scissor
- quiet logs (only `gpu_fps=` per second + errors); PsyZ-side cleanups in
  `patches/psyz/0003-quiet-3ds-logs.patch`
- popup crash: `patches/sotn-ultimate/0027-popup-text-bounds.patch`
  (BottomCornerText buffer overflow with plain C-string enemy names —
  HD names aren't 0xFF-0 terminated; hardware-verified fix)

## Key facts (learned the hard way)

- **SOTN is a 60 Hz game** (`VSync(0)`); our 30 is CPU-bound, NOT
  SYNCDRAW/GPU: perf stats showed `sync=0 draw=0 frame=18ms`, dec≈2–3ms.
- The 3DS direct boot (NZ0, in `src/dra/game_handlers.c` `Play_Init`
  `#if defined(SOTN3DS)`) skips `LoadGfxAsync(ANIMSET_DRA(1))` etc. —
  that's why the HUD page is empty (researched; fix postponed by user).
- Afterimages: 3 entities via `g_PlayerDraw[1..3]`, tpage 0x18, per-frame
  `LoadImage` per slot — cost is now handled by pending tile masks.
- Palette engine (`src/dra/4A538.c`) runs always (op 0x17); `LoadClut`
  writes rows 0xF0–0xFF which overlap tpages — the CLUT `h<=2` gate and
  used-index masks handle most; HUD page gated as above.
- Failed approaches (do NOT retry): citro3d render-target-texture
  offscreen paths (freeze: `C3D_RenderTargetCreateFromTex` needs VRAM tex;
  VRAM target + transfer both froze); RGBA5551 textures (purple image,
  needs tex3ds validation first); per-tile `DSP_FlushDataCache` (slower);
  half-texel V (rugged look); geometry 1px expansion; per-index tile maps
  for palette path (index 0 used by every tile → whole page dirty).
- `MAX_TEX 160` × 256 KiB = 40 MiB linear (heap is ~24–32 MiB) — LRU
  eviction exists but has never triggered (`ovf=0`).
- Diagnostic techniques: `sdmc:/3ds/SOTN3DS/noaudio` file disables audio;
  stats builds print `gpu_fps/full/part/dec/sync/draw/frame`; the user
  photographs the bottom screen (model can't reliably read photos — ask for
  transcriptions of counter lines, or SD-log them).

## Postponed TODOs (documented, not urgent)

- HUD loading fix (`docs/C3D_HUD_BOOT_RESEARCH.md`) + remove 0x1F skip
- MP-recovery outline: PS1 blend equations (tpage bits 5–6) unimplemented
- Pixel-perfect 1:1 aspect option (seam-free; stretched mode has tile seams
  from fractional ×1.25 scale — `SOTN3DSGPU1to1Center.3dsx` proved it)
- History-dependent slowdown after exploring (cache growth)
- Bottom-screen map, stereoscopic 3D (later, per ROADMAP)

## Build/test loop

- Build: `cd build/upstream && export DEVKITPRO=/opt/devkitpro && cmake
  --build build/3ds-gpu --parallel 8`; copy result to `dist/<NAME>.3dsx`.
- **PsyZ 3DS backend source lives in `build/upstream/tools/psyz/psyz/...`
  (patched tree); permanent changes there must be captured as
  `patches/psyz/*.patch`** (see 0002 trace, 0003 quiet-logs patterns).
  Same for game source: `patches/sotn-ultimate/*.patch` (0027 pattern).
- User copies a `.3dsx` to `sdmc:/3ds/SOTN3DS/`, plays, reports FPS/photos of
  the `gpu_fps=...` console line.


---

## FINAL UPDATE (2026-11-19): stable ~50 fps, audio mostly done

- Stable `dist/SOTN3DSGPU.3dsx`: NONBLOCK overlap + coalesced/range
  texture flushes + partial palette tiles + all audio fixes + HOME close.
  **~49–50 fps idle**, dips while moving.
- Read `CURRENT_STATE.md` (updated) and
  `C3D_60FPS_ARCHITECTURE_RESEARCH.md` for the full performance story.
- Audio known issue: loop start is correct (-256) but after 2–3 loops music
  sometimes restarts early; see `C3D_XA_LOOP_KNOWN_ISSUE.md` (threshold vs
  clock drift hypotheses).
- Failed on hardware: VRAM streaming, APT 60/80, NDSP 2048, offscreen
  targets. Do not retry without new evidence.


---

## FINAL (2026-11-19 night): 60 fps achieved

- Root cause of remaining 15-20 ms: default replay recording wrote +
  fflush'ed to SD every frame. Disabled on 3DS -> 120 fps uncapped;
  added 60Hz VBlank cap -> **stable 60 fps**.
- Stable: `dist/SOTN3DSGPU.3dsx`. Renderer optimizations kept (headroom,
  future 3D/map).
- Known: rare micro-stutters; early music loop after 2-3 passes; HUD.
- Stereo 3D is now feasible (2x headroom); software renderer still not.

---

## FINAL (2026-11-19, end of second session): FULL-BOOT MILESTONE

Read `docs/NO3_BOOT_CRASH_RESEARCH.md` FIRST — it is the running log of
the full-boot work. Summary of where things stand:

### Working (hardware-proven)
- Full normal boot: title → main menu → character select/config →
  new game (Richter) → Castle Entrance (NO3), at 60 fps.
- Save + load (fresh saves on current builds).
- All prior fixes intact (60 fps stable `dist/SOTN3DSGPU.3dsx` is the
  direct-boot gameplay build; `dist/SOTN3DSGPUFullGame7.3dsx` is the
  clean full-boot build — no diagnostic prints, gpu_fps only).

### The full-boot fix chain (all patches committed)
- 0031: character-select primitive bounds (crash)
- 0032: dub-text rodata write skipped on 3DS (crash)
- NO3 stage linked (game_sources/cmake/dup-syms + 3ds_module registry
  "no3" entry) — module-not-available crash
- 0033: NO3 native mod gfx/sprite/clut tables (PS1-pointer + RicInit
  rodata-write crashes)
- subWeapon clamp in DrawHudSubweapon (old-save crash, silent)

### Open (next session, in order)
1. **CD-room destinations wrong** (load a room of the same stage
   instead of the destination stage). Mechanism partially understood:
   the room-boundary path (`SetNextRoomToLoad` → tilesetId==0xFF →
   teleport) mis-resolves. Next step: a DEDUPED room trace (only print
   on change; the last one spammed every frame) showing x/y, stage,
   found room, teleport index for one lab→entrance crossing. My earlier
   case-2/3 walk-out hook experiment was REVERTED (it caused mid-room
   transitions). g_UseDisk must stay 0 (2 crashes the title CD init).
2. Maria: needs pl_maria.c + src/maria/* linked + USE_PLAYER_MARIA.
3. Old Alucard save (from first-test builds) still bad — new saves fine.
4. Title logo black (raw VRAM presentation needed); menu darker
   (blend); room transitions white (clear color).
5. Deferred: ST0 prologue stage linking (Alucard new game), np3/rno3
   native mod tables when those stages get linked.

### Process notes
- The g_UseDisk=2 revert once didn't reach the build tree (missed
  `cp -a port/3ds/. build/upstream/port/3ds/`) — wasted a test round.
  Always verify the build tree copy after repo-side edits.
- The budget/phase prints are REMOVED (user request); only gpu_fps
  remains. Re-add behind a flag if needed.

---

## Tech debt register

`docs/WORKAROUNDS.md` lists every place we made something *work* by avoiding
a problem instead of fixing it - with the proper fix for each: dub-text
early return (.rodata menu strings), first-boot stats init, poisoned-save
policy, subweapon clamp, NP3 palette patch, the mod's PS1-layout tables,
the generic module plumbing and the minimap's own map painter.

Read it before touching balancing/dub/menu code, saves, or the map.
