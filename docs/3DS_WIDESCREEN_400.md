# 3DS native 400x240 wide view (Phase 1 plan)

Status: **Phase 1A core and HUD edge anchoring implemented (2026-12-26)**
on `feature/wide-400`: basic wide gameplay and the horizontal room-arrival
fix are hardware-confirmed; HUD edge anchoring is Azahar-validated and
awaiting hardware confirmation. Refinements still pending: narrow-room side
fill/fog, full-screen fade/cutscene width coverage, and broad transition
testing. Target: gameplay stage `400x240` at 1:1 game pixels (PS1 256x240
frame centered at x=72 with 72 extra game pixels on each side), selectable
from the bottom-screen Settings tab. Default remains `4:3`; wide mode is
opt-in.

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

Known gaps after this pass: narrow rooms still show black side margins (no
edge/fog fill yet); full-screen fade/transition quads are not yet widened;
cutscene/fade and broad transition validation are pending. Horizontal room
arrival was wrong because the wide camera clamp left `PLAYER.posX` stale;
`func_800F0CD8` now sets `PLAYER.posX = g_PlayerX - scrollX` in wide mode, so
arriving through a wide room's side stays at the door (hardware-confirmed).
Next: wide fade/cutscene coverage, narrow-room side fill/fog, and Royal
Chapel/Anti-Chapel transition tests, then hardware confirmation of the HUD
anchoring.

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
