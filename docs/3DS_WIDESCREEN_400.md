# 3DS native 400x240 wide view (Phase 1 plan)

Status: **wide core, horizontal room arrivals, HUD edge anchoring and polish
batches `0028`..`0034` are hardware-confirmed by the user and merged into
`develop`** (the full `feature/wide-polish` branch was fast-forwarded into
`develop`). Target: gameplay stage `400x240` at 1:1 game pixels (PS1 256x240
frame centered at x=72 with 72 extra game pixels on each side), selectable
from the bottom-screen Settings tab. Default remains `4:3`; wide mode is
opt-in.

## Status summary

**Completed and hardware-confirmed by the user**
- `Settings -> Display -> Aspect -> WIDE` (persisted `display_mode = "wide"`
  in `sotn3ds.cfg`); 4:3 default, No stretch option.
- 400x240 gameplay view with widened camera scroll, extra tilemap
  columns, widened entity layout/spawn/cull ranges, narrow-room centering,
  and horizontal room-arrival door alignment (`func_800F0CD8`).
- HUD edge anchoring (Alucard/Richter/Saturn Maria/PSP Maria, boss gauge,
  bottom-corner item/enemy labels, minimap corners).
- CIA packaging (New3DS 124MB/804MHz/L2/core2 exheader, DSP/VRAM mappings,
  DirectSdmcWrite, `ptm:sysm`).

**Wide-view polish and fixes (patches `0028`..`0034`, merged to `develop`,
hardware-confirmed by the user)**
- `0028` — wide polish: full-screen stage fade/tile/edge-gradient expansion;
  narrow-room side fill + 8px edge ramp; DRE wall clamps; expanded hit-test,
  entity update/cull, layout `0xA000` spare slot, subweapon/player effect,
  familiar and enemy spawn bounds; margins for sky land, background house,
  purple bricks, clock-tower gears, transparent water, room-decor arches,
  clouds, DRE background clouds, bushes/trees and stained glass.
- `0029` — remaining backgrounds/effects: NO3 outdoor parallax, Long/Reverse
  Library strip backgrounds, NO1/RNO1 weather/rain/fog/mountains/clouds,
  Caverns NO4 water/parallax effects, Maria blueprints cull, and `WIDE_*`
  compatibility helpers.
- `0030` + renderer fixes — draw-page offset normalization for all wide fade/
  tile/quad expansion; SELECT map centered 256x240 with the underlying wide
  scene dimmed across the full screen (no stretched/alternating map); pause/
  resume and teleport fades cover both pages; full-width tiles authored as
  255 px (e.g. Saturn Maria Byakko's screen darkener) cover the right margin.
- `0031` — Royal Chapel Winged Guard spawner (`src/st/dai/e_winged_guard.c`)
  spawns at `288 + WIDE_X` / `-32 - WIDE_X` instead of the stock 256-frame
  edge offsets, so they enter from the real 400px edges rather than appearing
  inside the side margin (same pattern as the 0028 Medusa Head ±`WIDE_X`
  spawn fix). The PC reference (`sotn-native`) still has the stock `288`/`-32`
  values, so this was not previously fixed/documented there.
- `0032` — Outer Wall background-door / CD-room transition
  (`src/st/no1/e_red_door.c`): the PC reference does document a wide fix here
  (`PLATFORM_PSYZ` in its `e_red_door.c`). In wide mode the camera shifts
  `PLAYER.posX` screen X, so the stock `PLAYER.posX < 0x64` hand-off and the
  `g_Tilemap.x = 0x98` lock triggered at the wrong place (entering the CD room
  bounced back to Outer Wall). Skipped the 0x98 lock in wide and compare
  `g_PlayerX < 0x98 + 0x64`; 4:3 keeps stock behaviour.
- `0033` — Marble Gallery Stone Rose spawn (`src/st/no0/e_stone_rose.c`,
  rightmost long hallway): the wide layout spawn edge is `scroll + 320 + 72
  = 392`, but `func_us_801D8150` rejected roots at `posX > 0x180` (384)
  before `InitializeEntity`; the uninitialised root had no
  `FLAG_POS_CAMERA_LOCKED`, stayed frozen at x=392 and never created its
  11-part chain. Widened the early cull bounds by ±`SOTN3DS_WIDE_X`. The PC
  reference has no fix for this file.
- `0034` — wide-room movement edge checks (`src/ric/pl_collision.c`,
  `src/ric/pl_steps.c`, `src/maria/pl_collision.c`,
  `src/maria/pl_steps.c`, helper `Sotn3dsWideEdgeShift()` in
  `port/3ds/source/wide_3ds.c`): stock Down+X slide gates and slide/dash
  edge slows checked screen X against the stock 256 frame, so in wide rooms
  the player jumped instead of sliding (and PSP Maria's L1/R1 dash slowed)
  in the extended strip. The shift now mirrors the `5087C.c` camera clamp:
  `0` in 1-screen/centered rooms (save rooms keep exact stock edge behavior),
  half the room's margin for intermediate widths, and `g_WideX` for rooms
  wider than the 400px view. Covers Richter, Saturn Maria (the second
  `MOD_MARIA_SAT` compile of `src/ric`) and PSP Maria (slide + dash);
  4:3/wide-off remains stock. User-confirmed on hardware for all
  characters.

User hardware confirmation covered the wide polish batches and the reported
fixes: map side darkening and 1:1 fade, Byakko full-width darkening, Royal
Chapel Winged Guard edge spawning, Outer Wall CD-room/teleport-room
transition, Marble Gallery Stone Rose spawning, the independent FPS counter
setting, wide-room slide/dash edge behavior (`0034`) and overall wide-view
look/feel. Azahar validation remains for the functional checks noted in each
patch section.

**Pending / next (optional follow-up backlog)**
- Shop / UI widening (PC port's wider shop windows, compare/description bars).
- Inverted Caverns (RNO4) full background decomp/effects (shared header is
  patched for NO4; RNO4 still has its old ASM stubs).
- Room stitching / sliding transitions and room-edge fog (`room_stitch.c`,
  `room_fog.*` in the PC port — not attempted yet).
- Minor stage-specific effects: NO1 spyglass overlay, BO7's un-decompiled
  boss effects, audio panning following the wide view, safe wide-toggle room
  reload/next-room application.
- Broad hardware transition validation (Royal Chapel/Anti-Chapel, Outer Wall,
  Entrance, Caverns, Keep doors/bosses/cutscenes/fades), performance check,
  stereo slider/on-off, sleep/Home close, and the v1.6 release checklist.

A complete patch index for the effort: `0026` core, `0027` HUD, `0028` polish,
`0029` backgrounds, `0030` map fade visibility, `0031` Winged Guard spawn
edges, `0032` Outer Wall CD-door transition, `0033` Stone Rose spawn,
`0034` wide-room slide/dash edge checks;
port-side files are
`port/3ds/source/wide_3ds.c/.h`, `c3d_rasterizer.c`, `3ds_settings.c/.h`,
`maria_psp_glue.c`, `fg_layer_ram.c`.

Implemented in the initial proof (`patches/sotn-ultimate/0026-v16-wide-view-core.patch`
plus `port/3ds/source/wide_3ds.c/.h` and the C3D renderer):

- `Settings -> Display -> Aspect -> WIDE` (`display_mode = "wide"`, 72 px each
  side), persisted in `sotn3ds.cfg`.
- renderer maps stage 256x240 frames at `x = 72 + sx` and expands the horizontal
  draw/primitive clip range to `-72..327` (integer pixel aligned);
- horizontal camera scroll range widened, with narrow rooms centered;
- tilemap foreground/background loops draw extra columns (26 instead of 17),
  `MAXSPRT16` raised under `SOTN3DS` to fit them;
- layout entity spawn/update/cull ranges widened by `g_WideX` each side;
- wide mode is gated to `Game_Play` stage frames (ST0 prologue excluded);
  384-wide menus stay native, title/menus keep their existing presentation;
- **HUD edge anchoring** (`patches/sotn-ultimate/0027-v16-3ds-wide-hud-anchoring.patch`,
  port helper `Sotn3dsWideGameplayOffset()`): edge HUD elements move outward
  with the 400-wide screen instead of sitting inset in the centered 256 frame:
  - Alucard's HUD (HP bar, hearts, MP, stats, subweapon) and the left side of
    Richter/Maria's HUD (HP tube, hearts, plate, item/subweapon icons) shift
    left by 72 game pixels;
  - Richter/Maria's right-side gauge and the offscreen slide-in boss tube
    shift right by 72, so the hidden tube no longer peeks into the wide margin
    during normal play and the boss tube slides in at the right edge;
  - Saturn Maria's HUD (`MarHudSprite`) and PSP Maria's two HUD icons
    (`Mar2HudIcon`) shift with the left cluster;
  - bottom-corner labels (`BottomCornerText` in `st/popup.h`, its weapon
    `w_021` copy, and `ModBottomCornerText` in holder_code.c) stay anchored at
    the 400-wide left/right edge (left-aligned 7 px margin, right-aligned 12 px
    margin) instead of moving into the screen middle;
  - minimap corners (Ultimate minimap) anchor to the 400-wide corners, and its
    corner-text avoidance detects the shifted left-aligned label
    (`MinimapCornerText`);
  - renderer enum fix: `c3d_rasterizer.c` declares `g_GameState`/`g_StageId`
    as 1-byte values (ARM short enums). Previously `extern int` made
    `wide_stage_active()` read `g_StageId`'s byte as part of `g_GameState` and
    fail the `Game_Play` test after rebuilding.
  Azahar-validated in WIDE for Alucard, Richter and Saturn Maria, and 4:3
  regression-checked for Alucard/Richter.

## Phase 1 polish (`0028-v16-3ds-wide-polish.patch` + port help)

Researched against the PC port (`sotn-native`: `src/pc/wide.c`,
`wide_decide.c`, `room_stitch.c`, `room_fog.*`, `edge_fill_table.h`, and the
`WIDE_X` hooks throughout `src/`). For the fixed 400x240 3DS screen the
vertical/scale/stitch features of the PC port are not needed; the following
horizontal-safe pieces were adapted:

- **Full-screen fades and effects (renderer, `c3d_rasterizer.c`)**:
  - large `TILE` fades (>=128x120 touching the 256 frame edges) expand into
    both wide margins like `Wide_Tile`;
  - full-width axis-aligned stage `G4`/`GT4` quads covering the stage rows
    expand both sides like `Wide_StageFade`;
  - additive edge-gradient quads (e.g. RBO6's white flash after Dracula) keep
    their bright edge at the 400-wide screen edge; `e_conclude_fight`'s G4s
    are also authored at `-wide..256+wide`.
- **Narrow rooms / camera locks (`4CE2C.c`)**: opaque black outside the room
  art (or lock x range) and an 8px stacked dark ramp at the room edge; real
  room bounds use `hSize*256` across scroll, with interior camera-lock edges
  using an outward vignette. (PC's full `RoomFog`/room stitch remain out of
  scope.)
- **Entity/behaviour bounds (`SOTN3DS_WIDE_X`)**:
  - hit detection loops (`collision.h`, `hit_detection_beta.h`), entity
    update/cull (`st_update.h`, `7879C.c`, `4B758.c`), layout spawn window and
    `0xA000` spare-slot choice (`create_entity.h`);
  - subweapons/player effects (`84B88.c`, `ric/2F8E8.c`,
    `ric/pl_blueprints.c`, `ric/pl_subweapon_cross.c`,
    `maria/pl_blueprints.c`, `maria/pl_subweapons.c`);
  - familiar validity/offscreen bounds (`servant/*`);
  - enemy spawn/update bounds (`e_medusa_head.h`, `e_skeleton.h`,
    `e_slinger.h`);
  - DRE wall clamps via `Sotn3dsWideDreWallX()` (room/canvas edge with the
    original 8px inset; BO6/RBO6 keep stock).
- **Background/parallax margins**: sky-land row, background house cull,
  purple brick scrolling background, clock-tower gears, transparent water
  strip, room-decor arches, cloud cull bounds (`e_clouds.h`,
  `e_clouds_keep.h`, RBO3 clouds), DRE background clouds, bushes/trees rows,
  and stained-glass recursion margin.

## Background/effect polish (`0029-v16-3ds-wide-backgrounds.patch`)

- **Long Library / Reverse Library** (`lib/e_library_bg.c`, `rlib/`):
  bookcase/furniture strip rows and the parallax column-shadow band get
  margin prims, cover the wide span, and hide/cull at ±`WIDE_X`.
- **NO3 outdoor parallax** (`no3/e_outdoor_ents.c`): foreground tree, foliage,
  pine and distant-tree makers use a shared wide initial fill (repeat the
  left entries to avoid gaps, fill -64-wide..right+wide), larger pine prim
  pool, and widened scroll/stream/despawn bounds; the castle-door intro
  start position is scroll-relative so the wide camera doesn't end it early.
- **NO1/RNO1 weather** (`no1/unk_36490.c`, `rno1/e_weather.c`): far
  mountains/clouds/fog prims allocate extra margin repeats, sky/gradient
  prims span -wide..256+wide, rain drops spawn across the wide view, fog
  grid uses the widened column/lead math, and the weather `step_s` stores
  the spawn margin.
- **Caverns (NO4)** (`cavern_bg_effects.h`): water surface lines, water tile
  rects (split to rows <=0xFF/columns <128 so the renderer's tile-expansion
  doesn't stretch water) and waterfall prims get the wider window and margin
  counts; background columns repeat at ±wide; waterfall/parallax thresholds
  and the cave glow/waterfall overlay bounds expanded.
- **Maria blueprints / Maria stage entity cull** (`cen/e_maria_blueprints.c`)
  widened by `WIDE_X`.
- **Map / fade double-buffer fix** (`0030` + renderer `draw_offset_x/y`
  normalization): pause/resume, teleport and map transitions no longer
  alternate between pages; the SELECT map stays centered 256x240. See the
  transition section below.
- Compatibility `WIDE_X`/`WIDE_Y`/`WIDE_COLS`/`WIDE_POOL`/`WIDE_NO_PRIM`
  helpers live in `include/game.h` for the 3DS build (4:3/upstream expand to
  the original PS1 values).

## Spawn-edge fixes

- **Medusa Head** (`src/st/e_medusa_head.h`, `0028`): initial screen X adds
  `+SOTN3DS_WIDE_X` on the right and `-SOTN3DS_WIDE_X` on the left, so the
  heads enter from outside the 400px view instead of spawning on-screen;
  hardware-confirmed by the user.
- **Winged Guard / Royal Chapel** (`src/st/dai/e_winged_guard.c`, `0031`):
  `EntityWingedGuardSpawner` chooses between hard-coded screen X `288` and
  `-32` (32px outside the PS1 256 frame). Under WIDE those positions fall
  inside the visible margin, making guards appear on-screen instead of from
  the edge. They now use `288 + SOTN3DS_WIDE_X` / `-32 - SOTN3DS_WIDE_X`.
  The PC reference port still uses the stock values, so this is a 3DS-wide
  fix rather than a port of an existing upstream change.
- **Stone Rose / Marble Gallery rightmost hallway** (`src/st/no0/e_stone_rose.c`,
  `0033`): roots spawned by the widened layout window at screen x up to 392
  were rejected by the pre-init `posX > 0x180` (384) early return. Because
  `InitializeEntity` had not run, the entity lacked
  `FLAG_POS_CAMERA_LOCKED`, stayed at x=392 forever and never built its parts.
  The early cull now uses `0x180 + WIDE_X` / `-0x80 - WIDE_X`. No PC-reference
  fix exists for this file.
- **Outer Wall background-door / CD-room transition** (`src/st/no1/e_red_door.c`,
  `0032`): the wide camera's screen-X shift made the stock background-door
  hand-off (`PLAYER.posX < 0x64` with `g_Tilemap.x = 0x98`) fire at the
  wrong room coordinate, bouncing entering the CD room back to Outer Wall.
  This matches the PC port's documented `PLATFORM_PSYZ` fix: in wide skip the
  0x98 lock and compare `g_PlayerX < 0x98 + 0x64`; 4:3 retains stock.

## Transition / double-buffer fix (`0030-v16-3ds-wide-map-fade-visibility.patch`)

- **Root cause of the map/pause/teleport alternation:** C3D vertices from
  the PS1 draw environment already include `draw_offset_x/y` (0 for page 0,
  256 for the stage's second page, 128 for the menu's second page). The wide
  fade/quad/tile expansion tested and rewrote **absolute** coordinates, so
  page 0 expanded correctly while page 1 took the wrong branch: the map
  alternated between stretched and 256-wide, the pause fade missed the left
  margin on one page, and the teleport white fade's side margins blinked.
  Expansion now normalizes with `draw_offset_x/y` before testing and writing
  coordinates, so both alternating pages behave identically. This fixes:
  - pause/resume black fade covering the whole wide frame;
  - teleport white/black full-screen fades covering both side margins;
  - all other full-stage fade/effect quads on both GPU pages.
- **SELECT map:** while the map or its closing fade is active
  (`Sotn3dsMapFadeVisible()` in `624DC.c`, patch `0030`), the map overlay
  quad itself is kept at its original 256x240 position/size (detected as the
  `tpage 0x1D` / `0x3D` during MapOpacity's `DRAW_TPAGE2` phase, `slot 0x1FE`
  primitive, skipped by wide full-screen expansion)
  and displayed 1:1 centered in the 400px canvas via the normal wide native
  mapping. The stage stays rendered wide behind it, and the full-screen
  fade/dim tile expands across all 400px, so the left and right sides show the
  same darkened scene as the map screen instead of solid black pillars. The
  map no longer alternates between normal and stretched, and stays 1:1 during
  the opening/closing opacity fade too (the map tpage changes to `0x3D` while
  `DRAW_TPAGE2` is active; detection masks the low 5 bits).
- **255px full-screen tiles:** Saturn Maria's spell darkeners (e.g. Byakko)
  use a `PRIM_TILE` with width `255`, which missed the right margin when the
  expansion tested `>= 256`. A tile touching both frame edges now expands to
  exactly `-wide .. 255+wide` (400px), so the whole screen darkens.

### Wide-view known gaps (pending)
- Shop/UI widening, inverted Caverns (RNO4) full background decomp/effects,
  room stitching/room-edge fog, minor stage-specific effects (NO1 spyglass
  overlay, BO7 un-decompiled boss effects), audio panning, safe mid-room wide
  toggle reload, and broad transition/performance hardware validation.
- Hardware confirmation: HUD anchoring, the `0028`..`0034` polish fixes,
  map side darkening/1:1 fade, Byakko full-width darkening, Winged Guard
  edge spawning, Outer Wall CD-room transition, Stone Rose spawning, the
  FPS counter setting and wide-room slide/dash edge behavior (`0034`) were
  all confirmed by the user on New 3DS hardware.
  Horizontal room arrival was wrong because the wide camera clamp left
  `PLAYER.posX` stale; `func_800F0CD8` now sets `PLAYER.posX = g_PlayerX -
  scrollX` in wide mode, so arriving through a wide room's side stays at the
  door (hardware-confirmed).

## Pending backlog (wide-view effort)

Items deliberately left for follow-up; none block the current wide gameplay
and all are tracked here:

1. **Shop / UI widening** — expand the Long Library shop windows, item list,
   compare window, description bar and wrapped text to the wide canvas as the
   PC port's `e_shop.c` does (window growth, `SHOP_OT` priorities, text strips).
2. **Inverted Caverns (RNO4) full background effects** — the shared
   `cavern_bg_effects.h` is patched for NO4; RNO4 still has its old `INCLUDE_ASM`
   stubs (`func_us_801C12B0_from_no4`, `EntityBgColumnsParallax_from_no4`,
   etc.), so its water/parallax overlays are not yet native or widened.
3. **Room stitching / sliding transitions and room-edge fog** — PC port
   `room_stitch.c` / `room_slide` (neighbor art/entities during room changes)
   and `room_fog.*` (side fog textures/puffs) are not implemented; current
   wide narrow rooms use black fill + 8px edge ramp only. Needs the full v1.6
   tile/layer data and careful transition tests (Royal Chapel / Anti-Chapel
   issues #42/#52).
4. **Minor stage-specific effects/spawns** — NO1 spyglass overlay
   (`src/st/no1/unk_3A290.c`), BO7's un-decompiled boss effects
   (`src/boss/bo7/unk_14CE0.c` is still `INCLUDE_ASM`), and auditing any
   remaining hard-coded 256-screen spawn/cull edges (like the fixed Medusa
   Head and Winged Guard spawners) as they are reported.
5. **Audio panning** — follow the wide horizontal screen in PS1/PsyZ stereo
   panning (`sound.c` PC port uses `g_WideX` in pan helpers); optional polish.
6. **Safe wide-toggle application** — currently selecting WIDE/4:3 in the
   bottom Settings tab applies immediately; the PC port requests a room reload
   / next-room application so camera/tile state cannot change mid-transition.
7. **Remaining hardware/performance validation** — the wide polish batches
   `0028`..`0034` and reported fixes are hardware-confirmed and merged into
   `develop`; remaining checks are broader transition coverage (Royal Chapel,
   Anti-Chapel, Outer Wall, Entrance, Caverns, Keep doors/bosses/cutscenes/
   fades), wide 400x240 frame-time measurement, stereo slider on/off and
   sleep/Home close before the v1.6 release checklist.
8. **v1.6 compatibility gaps outside the wide effort** (tracked in
   `docs/V1_6_MIGRATION.md`): RBO6 3D chamber background stubs, unlinked BO6/
   Richter Keep and other boss/room ASM, dub voice banks, PSP Maria ↔ Saturn
   Maria voice/sound, XA music micro-stutters, full-screen PS1 tables, and the
   remaining `0.0.2-beta` release checklist.

### Feasibility triage: doable now vs decomp-blocked

**Can start now (native C / port-side work, no missing decomp)**
- **Shop/UI widening** — `src/st/lib/e_shop.c` is native C; the PC port's
  `PLATFORM_PSYZ` shop layout code (`SHOP_G`, `SHOP_OT`, compare window,
  description bar) is a direct reference. Medium-large patch.
- **NO1 spyglass overlay** — `src/st/no1/unk_3A290.c` is already native C and
  compiled; it only needs 400-wide clipping/position adaptation.
- **Audio panning** — native sound code; PC `sound_settings.c`
  (`SoundPan_FromScreenX(x, wideX)`) gives the screen-X-to-pan law.
- **Safe wide-toggle application** — settings/port code only (defer applying
  WIDE/4:3 until room reload/next room).
- **Room-edge fog** — no missing decomp, but the PC `room_fog.c` is an
  OpenGL/GLES shader; a 3DS 2D primitive/texture equivalent must be authored
  and tuned. Medium-high effort.
- **Room stitching / sliding transitions** — PC `room_stitch.c` (~934 lines)
  is pure C using existing room tables/layers/layouts/gfx banks (no ASM);
  porting it to the 3DS room loader is significant but not blocked by missing
  decomp. Needs extensive Chapel/Anti-Chapel transition testing.
- **Hardware validation / performance profiling**.

**Needs porting from reference C, but not fundamentally blocked**
- **BO7 boss entities** — the reference has `VERSION_PC` C implementations for
  most BO7 code behind `#ifndef VERSION_PC`: `unk_14CE0.c` (Cerberus etc.),
  `e_breakable_wall.c`, `e_demon_switch_wall.c` (shared falling-pebble),
  `e_debug_cerberus_gate.c`, and `unk_13258.c` (shared brazier header). These
  can be adapted with verification; remaining generic effect ASM is listed
  below.
- **RNO4 columns parallax / some cave effects** — `EntityBgColumnsParallax_from_no4`
  is implemented wide in the reference `cavern_bg_effects.h`; NO4 equivalents
  of `func_us_801C12B0`, `15F8`, `1EE4`, `2850`..`4228` are native C in our
  shared `cavern_bg_effects.h` and many can be mirror-adapted under
  `STAGE_IS_RNO4` (needs per-function parameter/palette/graphics validation).

**Blocked on missing ASM decomp (need ASM translation/new decomp or an
equivalent reimplementation)**
- **RNO4 exact background/entity parity** — `src/st/rno4/first_c_file.c` still
  has 14 `INCLUDE_ASM` functions (`func_us_801C12B0_from_no4`,
  `15F8`, `1EE4`, `2850`, `2B78`, `2E60`, `3160`, `34EC`, `37C8`, `3A04`,
  `3CC4`, `3FB0`, `4228`, `4BD8`); only `EntityWaterBox` and
  `func_us_801C5364` are C there. Also `e_breakable.c` (2), `e_ferryman.c`
  (2) and `unk_48C84.c` (3) are ASM. RNO4 layouts actively spawn E_UNK_1C/1D/
  1F/1E/20/22-2B/39, so full background parity cannot be reached without
  either translating these or mirror-porting NO4 code (the reference only
  ported E_UNK_1F/columns parallax).
- **BO7 remaining effects** — even the reference keeps these in ASM/unsupported
  form: `e_misc.c` `EntityExplosionVariants`, `EntityGreyPuff`,
  `EntityOlroxDrool`, `InitializeUnkEntity`, `EntityBigRedFireball`,
  `UnkRecursivePrimFunc1/2`, plus `func_us_80194338_from_rbo0` in
  `unk_14CE0.c`.
- **v1.6 global blockers (outside wide effort):** RBO6 3D chamber background
  (two GTE ASM routines `EntityBackgroundVortex`, `func_us_801B1738`); BO6/
  Richter Keep unlinked (73 `INCLUDE_ASM`); other unlinked bosses/rooms per
  `V1_6_MIGRATION.md`.

**Implementation/debugging issues, not missing decomp**
- Dub voice-bank selection, PSP Maria ↔ Saturn Maria voice/sound corruption,
  XA micro-stutters, full-screen table/JP overlay enablement, stereo/audio
  polish.

## Reference model

Use `sotn-native` (`rashevskyv/sotn-decomp`) as architectural reference only
(AGPL/decomp lineage): `src/pc/wide.c`, `src/pc/wide_decide.c`,
`src/pc/room_stitch.c`, and its 16:9 camera/entity/HUD changes. Do not copy
code from BlackLabelHQ/SymphonyRecomp or randygil/SymphonyRecomp-3DS; use
their public issue reports as regression-test history (notably Anti-Chapel /
inverted Chapel transitions and wide-edge entity/effect spawning).

On PC the model is:
- logical game stage frame stays `256x240`; `g_WideX` is the extra margin per
  side (`g_WideX = (view_width - 256) / 2`, so `72` at 400x240);
- camera scroll range grows by `g_WideX` per side; narrow rooms centre or show
  safe side fill;
- tilemap/background draw, entity layout/spawn/cull ranges, HUD anchors and
  full-screen fades expand into the margin;
- menus stay native (`384x240`, already implemented on 3DS) and non-gameplay
  frames (title 512, prologue/endings) keep their existing presentation in the
  first pass.

On 3DS we do **not** need PC window scaling / multiple aspect ratios: the top
screen is fixed `400x240`, scale 1, which fixes `g_WideX=72`.

## Phase 1A: foundation + one-stage proof (do not expose setting yet)

1. Add a port-side wide state (`port/3ds/source/wide_3ds.c/.h` or equivalent)
   owning `g_WideX` (72 when active), frame classification
   (`Game_Play` stage only in the first pass) and safe enable/disable.
2. Renderer (`port/3ds/source/c3d_rasterizer.c`):
   - add an internal wide mapping: game screen coords map to top canvas as
     `x = 72 + sx` (native 1:1); allow primitive x outside the PS1 0..255
     clip by expanding the horizontal scissor/clip range to `-72..327` for
     stage wide frames;
   - keep HUD/other primitives that are anchored to 0..255 shifted by the
     game-side HUD fixes (or renderer-side if cleaner);
   - preserve `4:3`, `No stretch` and always-native 384-wide menus;
   - expand full-screen fades/clear quads to cover `-72..327`;
   - verify framebuffer-capture (`C3D_ProcessFbCaptures`) mapping stays
     correct for wide stage frames.
3. Camera (`src/dra/5087C.c` `func_800F0CD8` / `WideCamera` equivalent):
   - widen horizontal scroll clamp by 72 per side while keeping player
     32..224 screen margins relative to the widened view;
   - keep vertical camera/clip behaviour unchanged;
   - keep side room-transition triggers at the original room bounds and verify
     both incoming and outgoing transitions (Royal Chapel / Anti-Chapel first).
4. Tilemap / foreground / background (`src/dra/4CE2C.c`, `5087C.c`
   `func_800F0940`, stage background entities):
   - draw extra tile columns left/right of the 256 frame within the room;
   - decide and implement simple side fill for rooms narrower than 400
     (initial: dark/black/edge clamp; room fill/fog/stitch is later);
   - avoid out-of-bounds tile reads at map edges.
5. Entity/layout ranges (`src/st/create_entity.h`, per-stage layout loops,
   `UpdateRoomPosition`):
   - extend spawn/cull windows by 72 px each side so enemies, doors, items,
     buttons, bosses and triggers appear in the visible margin (this is the
     main lesson from SymphonyRecomp issue #40);
   - audit `x >= 256` / `x < 0` checks in projectiles/effects/weather/water.
6. HUD/layout:
   - move edge-anchored HUD (HP/hearts/MP, weapon/subweapon, boss bar, item
     names, messages, subtitles, corner labels) to the 400-wide screen edges;
   - keep pause/menus untouched (already native 384).
7. Test gates in Azahar:
   - boot stage with Wide + `Classic` and Wide + `Full`;
   - Royal Chapel (DAI), Anti-Chapel (RDAI), Outer Wall (NO2), Castle
     Entrance (NO3), Underground Caverns (NO4), Castle Keep (TOP): transitions
     left/right/up/down, doors, breakables, items, enemies, boss triggers;
   - no crashes/regressions in 4:3 / No stretch.

## Phase 1B: polish and option exposure

- Add `Wide (400x240)` to `Settings -> Display -> Aspect` (persisted as
  `display_mode = wide` in `sotn3ds.cfg`), with safe room reload / next-room
  application (camera/tile state changes must not apply mid-transition or
  mid-cutscene).
- Audio pan follows the wide horizontal view (optional/later).
- Performance pass: 400-wide adds more fill/vertex work; measure C3D update,
  render and frame time on hardware; keep 4:3/No stretch as fallback.
- Hardware checklist: all stages/characters, boss rooms, save rooms, cutscene
  fades, stereo slider on/off, sleep/home close.

## Non-goals for the first wide pass

- Room stitching / sliding transitions (`room_stitch` / `room_slide`), room
  edge fog, ultrawide/other aspect ratios, and title-screen widening.
- Changing decode timing, `MAX_SPRT_COUNT`, or introducing GPU offscreen
  render targets.

## Known regression-history references

- SymphonyRecomp issue #42 (Anti-Chapel transition, fixed 0.4b) and #52
  (inverted Chapel wall/teleport transitions, fixed 0.4.x) were fixed
  upstream, but issue #40 remained open for missing wide-edge entities/items/
  doors/effects. Treat these cases as required tests, not solved assumptions.
