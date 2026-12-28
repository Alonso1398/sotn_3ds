# Bottom-screen minimap - SUMMARY (read this first)

> The rest of this file is a chronological research log: many hypotheses were
> tried and some were wrong. This summary is the current truth.

## What the minimap is

An always-on 3DS-exclusive map on the bottom screen, drawn by our own code
(`Sotn3dsMapBuild` in `src/dra/5087C.c`) from two inputs, not by sampling the
game's VRAM map page:

- the castle blueprint `F_MAP.BIN` (loaded once at init into `g_BmpCastleMap`);
- the reveal flags `g_CastleMap` (0x800 bytes: normal castle at +0, inverted at
  +0x400).

The retail map page cannot be sampled because its palette (clut `0x1C0`) has no
loader anywhere in this tree - that is documented in
`docs/BOTTOM_MAP_BLACK_DIAGNOSIS.md`.

## Current rendering (stable `40e2bfc644f6`, 2026-12-22)

- **5 px per map tile**, 64 tiles = 320 px = exactly the bottom screen width;
  the image is 320x320, held in the top-left of a 512x512 pow2 texture.
- **Page build**: for every revealed tile, the retail painter `func_800F1B08`
  is simulated - a 5x5 texel window, blueprint index `2 -> 1`, empty blueprint
  -> index 14 (the white border), partial reveal -> 13/3.
- **Inverted castle**: the blueprint is sampled mirrored 180 degrees using the
  destination page texel (`0xFF - vx/vy`) and the reveal flags come from the
  `+0x400` half. The reveal window itself is shifted **-1,-1** (left/top
  overhang) to match retail's rotated page. The flags live in the *player's*
  space (proven with a console dump: cells `(24..32, 54..56)` for a cursor at
  `(24,54)`), so the page is written and displayed unrotated.
- **Palette**: blue room fill, red save rooms (index 4), dark amber/orange
  teleport rooms (index 5, `#C88410`, chosen as a darker version of the retail
  upper-screen `#FF8400`), white borders (14) and dim partial borders (13).
- **Opened secret passages**: after the page build, each opened entry in
  `D_800A2BC0` (using `g_CastleFlags`, with the reverse-castle flag selected
  for inverted) applies the same wall-texel copy as retail
  `DrawSecretPassageOnMap()`; for the inverted castle the retail page is
  rotated 180 degrees relative to our unrotated page (`Q = 255 - P`). The
  cache also compares `Sotn3dsMapSecretState()` so opening a secret rebuilds
  the map immediately.
- Marker: 1 px ring around the tile, drawn from the tile index.
- FPS digits bottom-left when Settings -> `FPS COUNTER` is ON
  (`settings.show_fps`, independent of `perf.txt`).

## Verified facts (measured, not inferred)

| fact | evidence |
|---|---|
| retail's page can be compared against | `Sotn3dsMapPageDump` wrote `func_800F2120`'s own output; the inverted builder matched it at 2559/2560 texels with blueprint `0xFF` mirror + window `-1,-1` overhang (the earlier `0,0` scored 2459/2560) |
| the blueprint was never loaded on 3DS | the dumped image held only index 14 (palette `0xE8E8F0FF`); the loader used the PC path `disks/us/F_MAP.BIN` |
| inverted flags are in player space | flag dump: `(24,54)`, `(25,54)`, `(26,55)` ... for cursor `(24,54)` |
| the inverted blueprint must be mirrored | at those cells the straight blueprint has 0/16 texels, the mirrored one 10..16/16 |
| map texture cache must key on the stage | a flags-only cache served the normal castle's image after a castle change |

## RESOLVED (2026-12-22): the old 1-pixel placement issue

The long-standing ~1 px inverted-castle placement difference is **fixed and
promoted to stable `40e2bfc644f6`**. Pixel-perfect in-game map screenshots
(4 px/tile) vs the custom map (5 px/tile) proved the custom page was offset
**+1 page texel right/down inside the reveal window**: missing top/left border
rows/columns and spilling bottom/right borders. Fixes in patch `0039`:

1. inverted reveal window shifted `-1,-1` (`ox = x*4 - 1, oy = y*4 - 1`) with
   unsigned bounds guards for tile 0;
2. blueprint sampling uses the **destination** page texel (`0xFF - vx/vy`) so
   shifting the window does not put source and destination one texel out of
   step (the intermediate attempt that shifted only the window doubled the
   split);
3. the 4->5 border-aware scaler checks the **whole** last column/row for border
   texels 13/14 instead of checking only one corner, so isolated room-corner
   border pixels stay 1 px instead of becoming 2x2 squares.

User-confirmed in Azahar: the inverted map matches the in-game map and looks
perfect. Verified with the reference screenshot diff (top page at tile-grid
origin `(71,-20)` vs reconstructed bottom page).

Rules learned while investigating (still useful if the map code changes):

- the image size lives in **two** places (port `MAP_IMG_W`/`MAP_TILE_PX` and the
  builder's `SOTN3DS_MAP_IMG`/`SOTN3DS_MAP_PX`) - changing one without the other
  overflows the buffer (that is what crashed the 4 px/tile attempt);
- the bottom framebuffer is **portrait**: `canvas +x` is screen UP and
  `canvas +y` is screen LEFT, so any nudge must swap axes and flip signs;
- any trace inside a per-frame path must be one-shot gated (per-frame `fflush`
  to the SD card dropped the game below 10 fps);
- a 7x7 marker ring overhangs a 5x5 tile on every side (the original 8x8 was
  shrunk to 7x7 in `625d2b6`; a 5x5 variant exists in `95dcffc`, reverted).

# Feature: bottom-screen minimap (3DS-exclusive)

First 3DS-exclusive quality-of-life feature. Build:
`dist/SOTN3DSGPUBottomMap.3dsx`.

## Behaviour

- The map is **always visible on the bottom screen** during play, rendered at
  **1:1 pixels** (no stretching): the castle blueprint is 256x256 px, drawn at
  x=32 (32 px black bars each side on the 320-wide screen).
- Because 256 px is taller than the 240 px screen, the view is a 240 px
  window scrolled to keep the player in view (clamped to the 0..16 range), so
  the location indicator is always on screen.
- **Location indicator**: a red 4x4 tile outline + centre dot at the player's
  map tile.
- The FPS counter is now drawn in the bottom-left corner (2 digits, 3x5
  bitmap font) instead of being printf'd to the console every second - the
  console is gone from the bottom screen.
- `SELECT` still opens the normal map on the top screen, unchanged.

## How it works

The game already maintains the map image **in VRAM** while playing:
`func_800F2014` paints the current room's tile when it is first revealed and
`func_800F2120` repaints all explored rooms (map screen, castle flip). The
page is `tpage 0x1D` / `clut 0x1A1` (VRAM 0x340,0x100), the same one the
top-screen map samples.

`port/3ds/source/c3d_rasterizer.c` therefore reuses the existing decoded
page texture:

- `C3D_Init`: second render target via `C2D_CreateScreenTarget(GFX_BOTTOM,
  GFX_LEFT)` and a dedicated vertex buffer/BufInfo (`bverts`, 512 verts).
- End of frame, before `C3D_FrameEnd`: `C3D_FrameDrawOn(bottom)`, clear to
  black, opaque blend state, draw the map quad (1:1, V-flipped like the PS1
  page convention) then the marker/FPS quads with `white_tex`.
- `Sotn3dsMapCursor()` (game side, `src/dra/5087C.c`, weak from the
  rasterizer) supplies the player's map tile: `g_Tilemap.left/top +
  (g_PlayerX/Y >> 8)`, mirrored as `0x3F - x/y` in the inverted castle,
  rejecting out-of-grid positions.

## Notes / next steps

- Before the map page has been painted (very first moments of a new game)
  the window shows the page's initial content; it fills in as rooms are
  revealed, like the retail map.
- The marker is static (no blinking); the map is not interactive.
- Possible follow-ups: player-centred scrolling with a smoother window,
  zoom levels (2x for a 128x120 window), showing the inverted castle in a
  different map colour, and a compass/direction indicator. All of them are
  local to the bottom pass.
- The console is still initialised for the boot/error messages; once the
  game renders, its output is covered by the map (no more per-second
  `gpu_fps` spam; rebuild with `SOTN3DS_GPU_PERF` to get it back).

## Build-tree hook (patch 0039)

`src/dra/5087C.c` gains `Sotn3dsMapCursor()` under `#if defined(SOTN3DS)` -
it needs `g_Tilemap`/`g_PlayerX`/`g_PlayerY`, which the port's entry point
cannot include (game.h clashes with the PsyZ headers).

## Debug log (2026-11-20)

- v1 (`SOTN3DSGPUBottomMap`): **crashed on entering the title**.
  Two fixes: `bverts` moved to `linearAlloc` (citro3d gives vertex buffers
  to the GPU by physical address; the other buffers were already linear)
  and the map/`get_texture` call is gated on the play state
  (`Sotn3dsMapCursor` returns -1 unless `g_GameState == Game_Play`), so the
  pass cannot trigger an LRU eviction (`C3D_FrameSync`) inside an open
  frame during the texture-heavy title/menu.
- v2 (`SOTN3DSGPUBottomMap2`): no crash, gameplay fine, but the bottom
  screen is **entirely black - not even the FPS digits**, i.e. the pass is
  not reaching the bottom display at all.
- Diagnostic build `SOTN3DSGPUBottomDiag`: bottom cleared to **magenta**
  plus an unconditional 40x40 white square in the middle (drawn regardless
  of state). If that shows, the target works and the earlier black screen
  came from the gating/marker path; if it is still black, the render
  target/display wiring for GFX_BOTTOM is the problem (prime suspect: the
  libctru console, which `game_main.c` still initialises on the bottom
  screen and which owns that screen's framebuffer).

### Diagnostic result and the geometry fix

`SOTN3DSGPUBottomDiag` (magenta clear + unconditional white square) showed
content on the bottom screen, but **rotated 90 degrees**, without the
magenta clear, and the geometry clearly wrong - the same class of problem
the port already handles for the top screen in `add_vertex()`:

```c
if (tw < th) { // portrait framebuffer: target x = screen y, target y = screen x
```

The bottom framebuffer is **240x320** (portrait in citro3d terms), so the
bottom pass must use the target's real dimensions and the same rotation,
and citro2d screen targets want `C2D_TargetClear` + `C2D_SceneBegin`
(C2D_Flush + C3D_FrameDrawOn + C2D_SceneTarget) instead of a direct
`C3D_RenderTargetClear`/`C3D_FrameDrawOn`.

`bvert()` now maps through `bottom->frameBuf.width/height` with the portrait
branch, and the pass begins with `C2D_TargetClear(bottom, ...)` +
`C2D_SceneBegin(bottom)`, rebinding our own program/attr/bufinfo afterwards.

Build: `dist/SOTN3DSGPUBottomDiag2.3dsx` (still magenta + white square, to
confirm orientation before re-enabling the map).

### Stripe/double-square result: the console owned the bottom screen

`SOTN3DSGPUBottomDiag2` (portrait transform + `C2D_SceneBegin`): orientation
was roughly right (content followed the rooms), but the screen showed
full-width horizontal stripes and the diagnostic square twice, plus stray
magenta pixels.

Cause: `game_main.c` still calls `consoleInit(GFX_BOTTOM, NULL)` in the GPU
build, so libctru's console owns that screen's framebuffer/format and
fights the citro3d target (its own transfer leaves the stripe pattern).

Fix for the GPU build: no console. Boot messages (including the
`cannot chdir` / `InitGame failed` errors) are written to
`sdmc:/3ds/SOTN3DS/trace.log` through `Sotn3dsTrace()` instead, so nothing is
lost. The software build keeps the console.

Build: `dist/SOTN3DSGPUBottomDiag3.3dsx` (still the magenta + white square
diagnostic).

### Colour order, handedness, and the real build

From the `SOTN3DSGPUBottomDiag3` report:

- Clear colour came out **yellow** for `0xFF00FFFF`: citro3d clear/colour
  values are `0xAABBGGRR`, so that value is R=FF,G=FF,B=00. Colour order is
  correct - only the diagnostic constant was wrong (magenta is
  `0xFFFF00FF`).
- The diagnostic square sat 10 px right/down of centre: the placement in
  the diagnostic was (150,110) instead of (140,100), not a mapping error.
- The FPS digits were **mirrored**: the portrait mapping had the wrong
  handedness (`+x -> down`, `+y -> left`). Corrected to
  `x = 1 - y/(w/2)`, `y = x/(h/2) - 1` (`+x -> down`, `+y -> right`).

Diagnostic content removed; build `dist/SOTN3DSGPUBottomMap3.3dsx` is the
real feature (black clear, map 1:1, red marker, FPS digits bottom-left).

### Red screen, horizontal flip and mirrored digits - the actual causes

1. **Red screen**: `C2D_TargetClear`/`C2D_Color32` colours are
   `0xAABBGGRR`. `0x000000FF` is opaque **red**, not black (and the earlier
   `0xFF00FFFF` was yellow, not magenta). Black for that API is
   `0xFF000000`.
2. **Horizontal flip**: the portrait mapping was right the first time
   (`y = 1 - x/(h/2)`); my "fix" flipped the whole canvas. Reverted.
3. **Mirrored digits** (the reason I flipped it): the 3x5 digit tables use
   **bit 0 = rightmost column**, while the drawing loop treated bit 0 as
   the leftmost - each digit was mirrored, and two digits read "06"
   instead of "60". Fixed with `1 << (2 - col)`.

Build: `dist/SOTN3DSGPUBottomMap4.3dsx`.

### Black map with a working marker: wrong CLUT

The marker and FPS drew correctly but the map area stayed black. The map
image primitive (`src/dra/624DC.c`, `fade.mapPrim`) samples the 256x256 map
page with **clut `0x1C0`**; `0x1A1` is the map *frame/window* palette
(`src/dra/62DEC.c`). With `0x1A1` every texel resolved through a palette
that has no colour data, so the whole texture decoded as cutout - black.

`MAP_CLUT` is now `0x1C0`. Build: `dist/SOTN3DSGPUBottomMap5.3dsx`.

### Black map even with the map screen open: texture flush ordering

The marker and FPS use `white_tex` (uploaded once at init) and worked, but
the map texture stayed black. The renderer flushes decoded textures in a
pass that runs **before** the draw loop and only for cache entries with
`last_used_frame == gpu_frame` (the ones the top pass touched). The bottom
pass decodes the map page *after* that loop, so its pixels were still in the
CPU cache when the GPU sampled them - a black texture.

Fix: the flush is factored into `flush_texture(t)`, reused by the main loop,
and the bottom pass calls it right after resolving the map texture. Also
removed a double V flip in `bquad` (it flipped and then swapped, while
`add_vertex`'s convention is a single `v = 1 - texel/256`).

Build: `dist/SOTN3DSGPUBottomMap6.3dsx`.

## Open diagnosis: map area still black (see BOTTOM_MAP_BLACK_DIAGNOSIS.md)

Marker/FPS/clear all render on the bottom screen, and the SELECT map
proves the constants (tpage 0x1D / clut 0x1C0 = fade.mapPrim) and the page
data are correct - so the failure is specific to the bottom pass's use of
the cache texture. Ranked candidates: (1) stale texture-window state at
decode time (the decode samples with whatever window the last top-pass
DrawMode left), (2) `C3D_TexInit` failure or cache-overflow returning an
invalid entry (silently skipped -> black, and the diagnostic print went
away with the console), (3) flush ordering (v6's fix, unverified), (4) the
C2D clear/scene calls mid-frame (never tested without the console owning
the screen).

The diagnosis doc prescribes one staged diagnostic round: scissor reset +
white_tex quad over the map rect + the cache-texture quad beside it + an
SD trace of `map_tex`/entry state/window state, which splits the space
conclusively. Structural fixes regardless: reset the scissor, and resolve
the map texture at frame start (before the top pass) so the bottom pass
only binds it.

## THE FIX: dedicated map texture outside the cache (build BottomMap7)

Decision (user): no zoom/features wanted - just the map, always visible.
Given the top-screen SELECT map proves the page data and the decode are
correct, the bottom failure was in the mid-frame shared-cache usage. The
diagnostic rounds are therefore retired in favour of removing the fragile
class entirely:

- `static TexCache map_cache` - a **dedicated** 256x256 RGBA8 texture,
  initialised once (tpage 0x1D / clut 0x1C0 fields filled in so the
  existing decoder machinery works on it), never in the LRU, never
  evicted, never decoded mid-frame.
- `mark_textures_dirty()` sets `map_page_dirty` when a write touches the
  map page (VRAM 0x340..0x380, 0x100..0x200): room reveals
  (`func_800F1B08` -> `LoadTPage`), stage loads and the map screen's
  repaints all go through `LoadImage`/`MoveImage`/`ClearImage`.
- At **frame start** (before the texture flush pass), if dirty: decode
  with the texture window forced to the default (save/restore the global
  twin registers - they hold whatever the last primitive set), then
  `flush_texture()`. One full-page decode ~1 ms, only on reveals.
- The bottom pass now only **binds** `map_cache.tex` and draws the quad.
  No `get_texture`, no cache interaction, no diagnostics.

Removed: the round-1/2 diagnostic quads, the top-screen probe, the BM
trace (findings preserved in docs/BOTTOM_MAP_BLACK_DIAGNOSIS.md).
Kept: scissor reset for the bottom pass (a real leak regardless),
portrait transform, ABGR constants, digit bit order.

### Map presentation pass (build BottomMap10)

From the F_MAP.BIN analysis (ASCII-dumped regions around the Entrance):
- **index 1 = room bodies** (dark blue-grey), **index 2 = corridors** (the
  lighter blue) - that is the "two tones" the user asked about.
- **index 4 = save rooms** (26 tiles castle-wide, including the mod-moved
  Entrance save at (3,43)) - now red (0xC83830FF).
- index 5 = bright marks (6 tiles, e.g. (15,38) near the start) - kept
  near-white for now.

New in Sotn3dsMapBuild: a second pass paints every still-black texel
adjacent to a revealed texel with SOTN3DS_MAP_BORDER (near-white) - the
official map's wall outline. Filled junctions have no adjacent black, so
no line crosses passages; unexplored areas beyond the outline stay black
("no white line towards the parts we can go to").

A future DS-purple theme is one table edit (g_Sotn3dsMapPal).

### Presentation round 2 (build BottomMap11)

- One blue tone: index 2 (corridors) now uses the room colour - the
  room/corridor split exists in the blueprint data but retail's map shows
  a single tone; ours now matches.
- The map fills the bottom screen: the 256-texel image is scaled 1.25x to
  the full 320px width (no more 32px bars). The 240px screen therefore
  shows a 192-texel vertical window (player-centred, clamped to
  [0, 256-192]). NEAREST filtering keeps it crisp; a 1.25x scale makes
  texel widths alternate 1px/2px - if that reads as ragged, switch the
  map texture to GPU_LINEAR for smoothness.
- Marker scaled with the map (one tile = 5px).

### Presentation round 3: crisp (build BottomMap12)

1.25x NEAREST alternated 1px/2px texel widths; the user prefers crisp.
Integer **2x** it is: every map texel is exactly 2x2 px - perfectly
uniform, fills the whole screen, rooms twice as large. The visible window
becomes 160x120 texels (~40x30 map tiles, player-centred) instead of the
full 256 width; MAP_SCALE is the single knob (1.0 = the original 1:1 with
32px bars, 1.25 = full-width non-integer, 2.0 = crisp zoom). Marker
scales with it (tile = 8px, 2px ring).

### Presentation round 4 (build BottomMap13)

Fixed three issues from the 2x round:

1. **Stretch**: the 2x windowing only scrolled vertically - horizontally it
   still squeezed the full 256 texels into 320px (1.25x H vs 2x V). The
   window is now uniform on BOTH axes (win_w = 320/scale, win_h =
   240/scale, both scrolled, marker offset by win_x/win_y).
2. **Marker**: now maps through the same window as the map quad.
3. **Outline rule** (user feedback: "not towards unexplored parts"): a
   black texel adjacent to revealed content is outlined ONLY if it is
   background space - its own tile is revealed (corridor/save margins) or
   its tile has NO blueprint content (void). Black texels inside
   UNREVEALED room tiles stay black: no line towards the unexplored part
   of a partially explored room, and no line closing the mouth of a
   passage that leads to an unexplored room. Per-tile info (revealed /
   has-content) is collected in display space during the build loop.

`MAP_SCALE` defaults to 1.0 (the user's preference: 1:1, whole castle
width, 32px bars); 2.0 is now a correct crisp integer zoom if wanted.

### Presentation round 5: 5px tiles (build BottomMap14)

The retail map draws each tile at 4x4 px (our 1:1 was retail size; rooms
read ~3x3 because of the blueprint's 1-texel margins). Per the user:
"a bit bigger" without 2x (2px outlines). 5 px per tile is the perfect
fit - 64 tiles x 5 = 320, exactly the screen width:

- The map image is now pre-rendered at **320x320** (Sotn3dsMapBuild), each
  tile's 4x4 blueprint texels nearest-scaled to 5x5, tile-aligned and
  uniform across the whole map. No GPU scaling at all - the screen is a
  320x240 window into the image; full castle width visible, vertical
  window 48 tile rows, scrolled around the player.
- The wall outline runs at PIXEL level over the 320x320 image, so
  outlines are exactly 1px everywhere (never 2), keeping the
  background-only rule (no line towards unrevealed room parts).
- Marker: one tile = 5px with a 1px ring.

Texture notes: map_cache is C3D_TexInit(320,320); the swizzle loop runs
8x8 blocks over 320x320 (40x40 blocks); non-power-of-two works because the
wrap mode is CLAMP_TO_EDGE and UVs stay inside [0,1].

### Round 6: pow2 texture (build BottomMap15)

BottomMap14's 320x320 texture did not render: **PICA200 textures must be
power-of-two** - the 256x256 one worked, the 320 one samples nothing. The
320x320 image now lives in the top-left of a **512x512** texture (rest
black), the swizzle loop places the image's 40x40 blocks into the 64x64
block layout, and the quad samples only [0, 320/512]. Costs 1MB for the
texture + a full upload per rebuild (only on room reveals).

Fallback if this still fails: revert to the proven 4px/1:1 version
(the retail tile size; the working BottomMap13 look with the pixel-rule
outline).

## Round 7: faithful retail map painter (build BottomMap16)

User: "maybe study the map rendering logic first" - correct call. Reading
func_800F1B08 properly:

The retail map is an INCREMENTAL PAGE PAINTER, not an edge detector. Each
revealed tile merges a **5x5-texel window** (the 4x4 tile + one texel right
and one down, overlapping its neighbours) into the page:

- full reveal (the 0x55 flag bit): spots whose current index is 0/3/13 get
  the BLUEPRINT's index, with **2 -> 1** (corridors are drawn in the room
  colour - the "one tone" was retail behaviour all along), and where the
  blueprint is EMPTY the reveal writes **14 - the white border**. The
  outline is data the reveal writes into neighbouring tile space.
- partial reveal (the 0xAA bit): black spots get 13 (border) / 3 (fill).

The previous edge-detection approximated this and produced exactly the
reported artifacts: rounded corners (edges), 1px walls between parallel
corridors and at doors (detection width, not data width), and missing
walls (my background-only rule skipped unrevealed-content neighbours,
which the retail window does not).

Sotn3dsMapBuild now simulates the page (a 256x256 index buffer, rebuilt
from the flags row-major; the only-overwrite-0/3/13 merge rules make the
order-insensitive result match the retail accumulation) and renders it at
5px/tile through the palette, where **index 14 is the white border**.
No outline pass at all.

### Round 8: 1px outlines under 5px scaling (build BottomMap18)

User nitpick (correct): outlines were 2px where the border texel was a
tile's LAST texel - the 4->5 nearest scaling duplicates the last texel
(3,4 -> texel 3), and retail borders often land exactly there (corridor
ends, right margins). Retail itself always shows 1px because its page
texels are 1 screen pixel each; the "overlap" the user noticed is the
reveal window writing its border one texel INTO the neighbouring tile.

Fix: border-aware per-axis scaling. When the last texel of an axis is a
border (13/14) it keeps exactly 1px and the duplicate moves to an
interior texel (invisible on flat fills); otherwise the default
last-texel duplication applies.

## Vertical scrolling (decided: keep player-centred; documented for later)

The castle map is square - 64 tiles x 5 px = **320 px** - and the bottom
screen is 240 px tall, so 80 px of castle can never be visible at once and
the window MUST move somehow. Current choice: **always centred on the
player** (the map scrolls 5 px per tile crossed).

Recorded alternatives, in case we revisit:

- **A (current)** - centred on the player: always optimal framing, but the
  map shifts on every tile.
- **B - edge-following** - the window stays put until the player comes
  within ~40 px of its top/bottom edge, then scrolls just enough. Calmer,
  closer to the retail map's feel; needs only the window clamp logic
  changed (no scaling/data changes).
- **C - whole castle visible** - scale 320->240 uniformly so everything is
  on screen and nothing ever scrolls; tiles shrink to ~3.75 px (below the
  retail 4 px) and the crisp 1 px outlines land on sub-pixel positions, so
  this needs the image pre-rendered at 60x60 tiles x 4 px = 240 px instead
  (tiles 4 px wide but the castle shrunk in tile count? no: 64*4 = 256 >
  240), i.e. it would require a non-uniform crop or a 3-px tile render -
  the least attractive option for the current art direction.

If the scrolling ever feels distracting, B is the cheap change (~6 lines
in the window computation); C would mean re-rendering the map at a smaller
tile size and accepting the outline trade-off.

## Feature complete (build BottomMap18, promoted)

Final stack, all driven by data the port owns:
- own renderer (no game VRAM page / no unloaded palette dependency),
- faithful port of the retail reveal painter (func_800F1B08): 5x5 window,
  2->1 conversion, index 14 = white border, partial reveal 13/3,
- 5 px per tile (64 x 5 = 320 = full screen width), 320x320 image in a
  512x512 pow2 texture, vertical 240 px window,
- border-aware 4->5 scaling: 1 px outlines everywhere,
- palette: single blue tone (retail behaviour via the 2->1 rule), red
  save rooms (index 4), white borders (14), dim partial borders (13),
- red marker framing the player's tile (1 px ring), FPS digits bottom-left,
- rebuilds only when the reveal flags change (0x400 memcmp per frame).

## Inverted-castle map bug: data space vs display space (fixed)

Hardware report: in the inverted castle the minimap tried to draw the *normal*
castle's tiles, with white squares wherever the normal blueprint is empty, and
the revealed (blue) parts only appearing once enough was explored - "it knows
how to draw the inverted map but interprets the explored data wrongly".

Diagnosis, from the retail map code rather than guesswork:

- `func_800F2014` (the reveal writer) computes the flag index from the room's
  own tile coordinates and merely adds `0x400` for the inverted castle; it does
  **not** mirror them. `Sotn3dsMapFlags()` already applies that `+0x400`.
- `func_800F2120` (the map painter) iterates the 64x64 grid in normal order,
  reads the inverted half for the inverted castle, and paints in the same
  coordinates.
- The mirroring lives in the *room* layer (`func_800F14CC` mirrors a room's x
  and y against its own extents), i.e. the inverted castle's rooms sit in the
  normal grid but are mirrored inside their rects; the **view** is what reads
  as rotated.

Our builder was mirroring the *lookups* (`fx = 0x3F - x`, same for y) for both
the flags and the blueprint - mixing data space with display space. A tile
revealed in inverted space was therefore looked up against the normal
blueprint, which is why unexplored-looking white borders (index 14) covered the
picture.

Fix: build the page from **unmirrored** coordinates (matching retail) and apply
the 180-degree rotation only when writing the display tile (`dx = 0x3F - x`,
`dy = 0x3F - y`). `Sotn3dsMapCursor()` keeps returning the rotated tile, so the
player marker stays consistent with the rotated picture.

### Inverted map, second attempt: no rotation at all

With the lookups unmirrored but the *display* rotated, the picture still
disagreed with the in-game map (hardware photo). The retail painter
(`func_800F2120`) walks the 64x64 grid in the same order for both castles,
picks the flag half with `idx += 0x400`, and paints in place - the inverted
castle therefore occupies **the same map cells as the normal castle**, and the
map screen shows it unrotated.

So the minimap now uses that convention end to end:

- flags: `Sotn3dsMapFlags()` (+0x400 for inverted), indexed unmirrored;
- blueprint: `g_BmpCastleMap`, same coordinates;
- display: same tile, no rotation;
- cursor (`Sotn3dsMapCursor`): the room-grid tile, unmirrored - the same
  coordinates `func_800F2014` uses when it records a reveal.

### Third attempt: what is still open, and the exact question to answer

After removing all rotation the coordinates are right, but on hardware the
minimap still shows blue only where the *normal* castle's rooms are, and the
player marker looks outside the drawn shape - i.e. the picture disagrees with
where the player actually is.

The candidates, now that the geometry is out of the way:

1. the reveal flags for the inverted castle are not in the half we read
   (`g_CastleMap + 0x400`): `func_800F2014` adds `2 * 4 *
   WIDTH_OF_MAP_ROW_IN_BYTES` = 0x400 when inverted, so the half is right in
   the retail code - unless `g_StageId` in this port does not carry
   `STAGE_INVERTEDCASTLE_FLAG` for the inverted stages;
2. the flags are right but the *blueprint* used for the inverted castle is not
   the plain `F_MAP.BIN` (the disc only ships one map file, so retail must
   derive it - `repaintMapTilesOnCastleBlueprint()` only repaints 6 tiles,
   which is too few to explain a wrong picture);
3. the cursor's tile is right but the *page* is drawn from a different origin.

`Link28-MapDiag` answers (1) and (3) directly - it logs once:

```
MAP stage=%02x inv=%d lo=%d hi=%d cursor=%d,%d
```

`lo`/`hi` are the number of non-zero flag bytes in the normal and inverted
halves. Interpretation:

- `inv=1, hi>0, lo≈hi-of-normal-castle` -> the flags are where we read them and
  the mismatch is the blueprint (case 2);
- `inv=1, hi==0, lo>0` -> the inverted castle's reveals are being written to the
  *normal* half in this build, so `g_StageId`/the reveal path is the bug (case 1);
- `inv=0` while in the inverted castle -> the stage id never carries the flag,
  same conclusion as above;
- `cursor` vs the drawn shape then says whether the page origin is right.

### Fourth attempt: the marker was missing, which narrows it down a lot

Hardware photo (inverted castle): the revealed cluster is drawn, but there is
**no red player marker** - and the marker is only drawn when
`Sotn3dsMapCursor()` returns 0. It returns -1 when the computed tile is outside
0..63, so in the inverted castle:

```
x = g_Tilemap.left + (g_PlayerX >> 8)
y = g_Tilemap.top  + (g_PlayerY >> 8)
```

must be out of range. That means the inverted stage's *room coordinates* are not
in the same 64x64 grid the flags use - which is why the revealed tiles appear
"somewhere else" (they are the tiles the game did reveal, but for cells the
cursor is not in), and why the picture reads as the normal castle.

Two things are now in the build (`Link30-MapDiag3`):

1. **the cursor falls back to the mirrored tile** (`0x3F - x/y`) when the
   unmirrored one is out of range, so the marker is at least visible and near;
2. **a one-shot MAP diagnostic** that prints the truth:

```
MAP stage=%02x inv=%d lo=%d hi=%d raw=%d,%d(inrange/flags) mir=%d,%d(inrange/flags) cursor=%d,%d
```

`raw` and `mir` are both candidate cursor spaces with their range test and the
reveal byte at that cell, `lo`/`hi` count the non-zero bytes of each flag half.
That single line decides:

- which cursor space is valid (`raw` or `mir` inrange=1),
- whether the reveal data sits in the half we read (`hi` vs `lo`),
- and therefore whether the remaining fix is in the cursor space, the flag half,
  or the blueprint.

### Correction from hardware: the marker is fine

The red marker **is** drawn and in the right place (it was washed out in the
photo, not missing). So `Sotn3dsMapCursor()` returns a valid tile in the
inverted castle, i.e. the *cursor space* is the unmirrored room grid - that
question is settled, and the `0x3F - x/y` fallback added in Link30 is now only
dead safety code (it can be dropped once this is closed).

What remains is the *content*:

- the revealed tiles are drawn at the right cells, and blue appears as the
  player moves through the inverted castle;
- the *shapes* look like the normal castle's rooms, because the blueprint is
  `F_MAP.BIN` - the only map image on the disc - and retail uses the same image
  for both castles (`repaintMapTilesOnCastleBlueprint()` repaints just 6 tiles
  for the asymmetry in the Underground Caverns).

So the open question is no longer "is our space wrong" but **does the in-game
map show the same thing in the same spot?** Two pieces of evidence settle it:

1. a photo of the in-game map screen (SELECT) in the inverted castle at the
   same location as the bottom-screen minimap, and
2. `trace.log` from `Link30-MapDiag3`, whose one-shot line gives
   `lo`/`hi` (non-zero bytes per flag half) and the reveal byte at both cursor
   candidates.

If the in-game map matches the minimap, the renderer is correct and the
remaining difference is only that retail draws the *revealed* subset (so an
inverted room looks like its normal counterpart's outline). If they differ, the
`lo`/`hi` numbers name the wrong half/space immediately.

### SOLVED by research: the inverted castle's map is rotated 180 degrees

The answer was in the retail map-screen quad, not in the map painting logic.
`src/dra/624DC.c` -> `SetMapOpacity()` builds the on-screen map primitive, and
for the inverted castle it moves the *vertices* while the UVs stay
`(0,0) (0xFF,0) (0,0xFF) (0xFF,0xFF)`:

```c
if (!(g_StageId & STAGE_INVERTEDCASTLE_FLAG)) {
    SetPrimRect(prim, 0, 1, 255, 255);          // plain upright quad
} else {
    prim->x0 = prim->x2 = 255;  prim->x1 = prim->x3 = 0;
    prim->y0 = prim->y1 = 240;  prim->y2 = prim->y3 = -15;
}
```

So texture u=0 lands on screen x=255 and v=0 on y=240: **both axes inverted**
- an upside-down (180 degree) presentation. That is what the in-game map shows,
and it is what the minimap now does:

- **data**: flags read from the castle's own half (`Sotn3dsMapFlags()` adds
  0x400), the blueprint from `g_BmpCastleMap`, both in retail coordinates
  (the reveal writer `func_800F2014` never mirrors);
- **display**: the finished tile is written to `(0x3F - x, 0x3F - y)` for the
  inverted castle;
- **cursor**: the same 180 degree rotation, so the marker stays on its room.

Earlier attempts are now explainable: rotating the *data lookups* mixed the two
spaces (white borders everywhere), and doing nothing left the castle upright.

### Iteration log for the inverted castle (what each attempt showed)

| attempt | data lookups | display | cursor | hardware result |
|---|---|---|---|---|
| A | flags+blueprint mirrored | as data | mirrored | white borders everywhere (spaces mixed in the *lookup*) |
| B | unmirrored | 180 degrees | mirrored | "renders the regular castle", blue in the wrong places |
| C | unmirrored | none | unmirrored | position + tiles fine, castle upright instead of upside down |
| D | unmirrored | 180 degrees | 180 degrees | **blueprint shape now correct**, revealed tiles 180 degrees off |

D's result is the informative one: with *everything* rotated, the blueprint's
shape lands right while the revealed (blue) tiles do not - so the blueprint and
the reveal flags are stored in **opposite spaces** in this build. The page is
therefore built by reading the flag of the mirrored cell while the blueprint is
read straight:

```c
s32 ffx = inverted ? 0x3F - fx : fx;   // flags: mirrored
s32 ffy = inverted ? 0x3F - fy : fy;
u8 bits = flags[(ffx >> 2) + ffy * 16]; // blueprint still at (fx, fy)
```

with the display and the cursor rotated 180 degrees (retail's `SetMapOpacity`
quad, `src/dra/624DC.c`). `Link33-InvFlagsMirror` is this configuration; if it
matches the in-game map, the page build is settled and the diagnostic trace can
be dropped.

### Attempt E was informative too: flags are NOT mirrored, cursor must NOT rotate

`Link33-InvFlagsMirror` (flags mirrored, blueprint straight, display + cursor
rotated) produced the worst result: **no map at all** and an upside-down
marker. That settles two things at once:

- mirroring the flag lookup makes every cell read as unexplored -> the flags
  live in the **unmirrored** space (attempt D's lookup), so the flag read is
  back to `flags[(fx >> 2) + fy * 16]`;
- the marker must **not** be rotated. Retail agrees: `DrawMapCursor()`
  (`src/dra/5087C.c`) computes its tile from the room coordinates and only
  nudges it (`x -= 1; y -= 17`) for the inverted castle - it is drawn *over* the
  map, and it is the map image (the `SetMapOpacity` quad) that is turned
  upside down, not the marker.

Final configuration (`Link34-InvCursorFix`):

| part | inverted castle |
|---|---|
| flags | read unmirrored (this grid) |
| blueprint | read unmirrored, same cells |
| display tile | `(0x3F - x, 0x3F - y)` - 180 degrees |
| cursor | **not** rotated |

If the in-game map and the minimap now agree, the renderer is faithful for both
castles and the one-shot `MAP …` diagnostic can be removed.

### The window follows the marker - which invalidated two of the experiments

`c3d_rasterizer.c` scrolls the 240px tall bottom window with
`win_y = tile_y * MAP_TILE_PX - 120`, i.e. **centred on the marker's tile**, and
the marker is drawn at that same tile in image space. So the marker's tile and
the image's orientation must agree, otherwise the window looks at the wrong
half of the 320px image and the revealed rooms fall outside it.

That explains two rounds that were mis-read as data bugs:

- attempt F (flags unmirrored, display rotated, **cursor unrotated**): marker
  "fine" but **no map** - the window was centred on the unrotated tile while the
  content had been rotated to the opposite end;
- attempt E (flags mirrored, **cursor rotated**): "**no map**" was very likely
  the same window mismatch, not an empty flag half - so E's conclusion ("the
  flags are unmirrored") is **not** proven.

Conclusion: marker and image must share the rotation (as in attempt D), and the
flag-space question must be answered by data, not by what is on screen.

`Link35-InvDiag` is attempt D's geometry with the one-shot diagnostic kept. It
prints (from `Sotn3dsMapBuild`):

```
MAP stage=%02x inv=%d lo=%d hi=%d raw=%d,%d(inrange/c%02x) mir=%d,%d(inrange/c%02x) cursor=%d,%d
```

`c%02x` is the raw flag byte at the player's tile in the unmirrored cell (`raw`)
and the mirrored cell (`mir`). Whichever is non-zero is the space the flags live
in - that decides the last variable without another visual round.

### The normal-castle log, and why the inverted one was missing

`trace.log` from `Link35-InvDiag` contained one map line, from the *normal*
castle:

```
MODULE open=top
MAP stage=0b inv=0 lo=229 hi=0 raw=39,9(1/c55) mir=24,54(1/c00) cursor=39,9
MODULE open=rtop
```

Two things read out of it: the diagnostic fires only once per **boot**, so it
never re-printed after entering the inverted castle (now fixed: it fires once
per *stage id*), and `hi=0` is expected there - no inverted reveals yet.

`c55` at the player's own cell vs `c00` at the mirrored cell also confirms the
flag lookup for the normal castle is the unmirrored one.

### The window constraint decides the marker

Because the bottom window scrolls with the marker
(`win_y = tile_y * 5 - 120`), the marker's tile and the image's orientation must
agree. That makes the *only* self-consistent way to show the inverted castle
upside down (as retail's map screen does) one where the **marker is rotated with
the image** - which is what `Link36` does. An unrotated marker over a rotated
image puts the window on the opposite half of the map and the level disappears
(two rounds of that).

So the current behaviour - castle upside down, marker on its room, marker
therefore at the mirrored cell relative to the normal castle's coordinates - is
the intended one. What a follow-up should check is whether retail's own marker
sits at the same *relative* place on its upside-down map; if it does, this is
finished.

### Status: separating proven facts from guesses (and the test that ends it)

Proven from the code, no inference:

1. `func_800F2120` paints the map page **unrotated** for both castles
   (`func_800F1B08(tileX, tileY)`), selecting the inverted flag half with
   `idx += 0x400`;
2. the map *display* quad is a 180-degree rotation for the inverted castle
   (`SetMapOpacity`, `src/dra/624DC.c`: fixed UVs, mirrored vertices);
3. `DrawMapCursor` does **not** rotate its tile (only `x -= 1; y -= 17`).

Not proven, and the source of the last several rounds of churn: whether 2 + 3
actually puts retail's marker on its room (they look inconsistent), and
therefore whether our marker should share the image's rotation. That cannot be
settled by more reading - it needs either a reference frame or a decisive log.

Decisive test (`Link37-MapRevealTrace`): **load a save that starts in the
inverted castle**, walk a room, then send `trace.log`. The map diagnostic now
re-prints whenever either castle's reveal set changes:

```
MAP stage=%02x inv=%d lo=%d hi=%d raw=…(c%02x) mir=…(c%02x) cursor=%d,%d
```

- `hi` growing while walking in the inverted castle -> the reveal path writes
  the +0x400 half correctly, and the map content is right (whatever remains is
  presentation);
- `hi` frozen at 0 while `lo` grows -> reveals are going to the *normal* half
  even in the inverted castle; that is a code bug in the reveal path (the
  offset is right, so it would be `g_StageId`/`g_canRevealMap` state at the
  time of the write) and it explains "the map shows the normal castle".

That single line removes the remaining guesswork.

### RESOLVED by the reveal trace: the exact model

`Link37`'s log, walking in the inverted Castle Keep (stage 0x2b, `inv=1`):

```
MAP stage=2b inv=1 lo=230 hi=6  raw=24,54(1/c00) mir=39,9(1/c55) cursor=39,9
MAP stage=2b inv=1 lo=230 hi=7  raw=26,53(1/c00) mir=37,10(1/c05) cursor=37,10
MAP stage=2b inv=1 lo=230 hi=8  raw=26,52(1/c00) mir=37,11(1/c05) cursor=37,11
MAP stage=2b inv=1 lo=230 hi=9  raw=25,51(1/c00) mir=38,12(1/c05) cursor=38,12
```

Three facts, none of them guesses:

1. **`hi` grows** (6 -> 7 -> 8 -> 9): the reveal writer *does* fill the inverted
   half (`idx += 0x400`), so the flag half, the offset and `g_canRevealMap` are
   all correct. The "normal castle" appearance was **stale normal-castle data**
   at the same cells (`lo=230` never changes), not a broken reveal path.
2. **the flag cell is the rotated room cell**: for raw room tile `(24,54)` the
   flag sits at `(39,9)`, and `63-24 = 39`, `63-54 = 9` - exactly, in every
   logged row. So the inverted castle is the normal castle **rotated 180
   degrees**, and its reveals are recorded at the rotated cell.
3. therefore the map image must be rotated back for display (retail's
   `SetMapOpacity` quad) and the room then appears at its **raw** tile - which
   is where the marker and the follow-the-marker window must be. The cursor
   therefore returns the **unrotated** tile: this is display space, not data
   space.

Final renderer model (`Link38-InvModel`, and the one to keep):

| step | inverted castle |
|---|---|
| flags | `flags[(x>>2) + y*16]` from the +0x400 half, unmirrored |
| blueprint | `g_BmpCastleMap` at the same `(x, y)` |
| page -> display | tile written to `(0x3F - x, 0x3F - y)` (180 degrees) |
| cursor / window | **raw** room tile `(x, y)` - the rotated image already puts the room there |

Earlier attempts, in hindsight: mirroring the flag read (E) sampled cells that
hold nothing; rotating the cursor (D/F mixups) moved the marker *and* the
window off the room. Both were the same mistake - treating the flag cell as if
it were the room's display cell.

### "Black map after the model change": the texture was stale

With the corrected model the picture stayed black except the marker, which
looked like a renderer regression. It was the **cache**: `Sotn3dsMapPresent`
rebuilds the map texture only when the reveal flags change (a `memcmp` of the
0x400 bytes), but the image also depends on the **stage** - the normal and
inverted castles map their tiles differently - and on any change to the
mapping code itself.

So entering the inverted castle served a texture built for the normal one, and
the picture stayed empty until a new reveal happened to change the flags.

Fix: the cache key now includes `g_StageId` (`saved_stage`), so the image is
rebuilt on a castle change as well. (A code-side change to the mapping still
needs a reboot to be picked up, which is expected.)

### Offline verification of the final model (no hardware needed)

Simulated the pipeline with the real `F_MAP.BIN` and the flag cells the hardware
trace reported for the inverted Castle Keep:

| flag cell (logged) | blueprint texels there | image cell (63-x,63-y) | pixel row | window | visible |
|---|---|---|---|---|---|
| (39,9) | 10/16 non-zero | (24,54) | 270 | 80..320 | yes |
| (37,10) | 16/16 | (26,53) | 265 | 80..320 | yes |
| (37,11) | 16/16 | (26,52) | 260 | 80..320 | yes |
| (38,12) | 13/16 | (25,51) | 255 | 80..320 | yes |

So with the model in place:

- the blueprint *does* contain rooms at the flag cells the reveal writer uses
  (the reveal cell and the blueprint cell agree, as retail assumes);
- the 180-degree display rotation lands each room exactly on its **raw** tile -
  the same tile the cursor returns (24,54), (26,53), ... - so the marker sits on
  the room;
- those rows fall inside the 240px window, so the content is on screen.

The earlier black result was therefore the stale-texture cache (flags-only key),
not the mapping: on a save loaded straight into the inverted castle the stage
changes (`sel`/`top` -> `rtop`), the new `saved_stage` key differs, and the image
is rebuilt on the first play frame.

## RESEARCH PASS (research mode): full audit of the inverted-castle minimap

Everything statically auditable has been verified, end to end, offline:

1. **Data space** (measured, hardware trace): the reveal writer records the
   inverted castle's reveals at the ROTATED cell - every logged row satisfies
   `flag cell = (63 - raw_x, 63 - raw_y)`; `hi` (the +0x400 half) grows while
   walking. The stale-looking "normal castle" data was `lo` (the normal half)
   at the same cells, which never changes.
2. **Blueprint agreement** (offline, real F_MAP.BIN): the blueprint has rooms
   at exactly the flag cells the trace reported (10-16 of 16 texels non-zero).
3. **Display rotation**: the 180-degree image rotation lands each revealed
   room on its raw tile: flag (39,9) -> image (24,54), which is the cursor's
   raw tile. Marker, window and room coincide by arithmetic, and the window
   clamp keeps rows 255..270 on screen (window 80..320 of 320).
4. **Window/UV math** (offline): `win_y = 5*tile_y - 120` clamped to
   [0, 80]; bquad's v0/v1 = win_y/2 and (win_y+240)/2 in 256-space maps to
   texture rows win_y..win_y+240 of the 512px texture - correct.
5. **Cache**: keyed on flags AND stage id now; entering the inverted castle
   forces a rebuild (flags halves differ even if both were empty).
6. **in_play/have_marker consistency**: both call `Sotn3dsMapCursor()` in the
   same frame, so the rebuild condition and the draw condition cannot
   disagree.

Conclusion: every link in the chain that can be verified without hardware
checks out, yet hardware shows black. Therefore the remaining fault is in
runtime state that no static audit can see (what `Sotn3dsMapBuild` actually
produced, or what the texture actually holds). `Link40-MapDump` settles it:
it writes `sdmc:/3ds/SOTN3DS/mapdump.bin` on the first map build after entering
play - a header (magic 'MAP1', stage id, cursor tile, image size, game state),
the 0x400 flag bytes, and the full 320x320 RGBA8 image. Inspecting that file
on the host will show whether the image is empty (build bug: we see the flags
it was given), the image is full but the screen black (upload/UV bug), or the
flags are empty at build time (reveal/state bug).

Until that file exists, NO further rotation/mirror experiments - the last
six rounds of churn came from exactly that.

## SOLVED with the console dump: two bugs, and a correction to my earlier claim

`sdmc:/3ds/SOTN3DS/mapdump.bin` (stage 0x2b, cursor at tile (24,54), image 320x320)
settled everything with pixels instead of photos.

### Bug 1: the blueprint was never loaded on 3DS

The image held only **two** colours: black and `0xE8E8F0FF` = palette index 14,
the reveal *border*. Index 14 is written exactly when the blueprint texel is
**0** (`page = bp ? ... : 14`), i.e. `g_BmpCastleMap` was all zeros at runtime.

Cause: `src/pc/sotn.c` loads the blueprint with

```c
FileReadToBuf("disks/us/F_MAP.BIN", g_BmpCastleMap, 0, 0x8000);
```

A PC-only path. On the 3DS there is no `disks/us/` tree - every game file comes
out of the user's Track 1 image through the ISO reader - so the read failed and
the warning went to a log nobody was reading. That is why the minimap showed a
scatter of white squares on black: the reveal was painting borders into empty
space.

Fixed: on `SOTN3DS` the blueprint is read with
`Sotn3dsIsoReadFile("F_MAP.BIN;1", …)`.

### Bug 2 (my mistake): the flags are NOT at rotated cells

The reveal trace I used two rounds ago computed *both* cursor candidates from
the **normal** half (`g_CastleMap[...]`, missing the `+0x400`), so its
"mirrored cell has the flag" reading was the normal castle's data. The dump
shows the inverted half's actual contents:

```
byte 0x366 = 0x54 -> tiles (24,54) (25,54) (26,54)
byte 0x377 = 0x55 -> tiles (28..31, 55)
...
```

Those are the tiles the player is standing in (cursor (24,54)) - **the reveal
flags are stored in the same space the player moves in**. Rotating the image
sent them to y=7..9, far from the player, which is precisely the "it draws the
other castle / I am out of bounds" symptom.

So the minimap renders the page with **no rotation** and the marker/window at
the raw tile: marker, window and rooms all agree, and the blueprint fix gives
the rooms real shapes and colours instead of empty borders.

Note on retail: its map screen *does* rotate its page 180 degrees
(`SetMapOpacity`, `src/dra/624DC.c`), but that page is built from page-space
data. With the data this port produces, the unrotated image is the one that
matches what the player sees; matching retail's upside-down *look* would mean
rotating the image and the marker together, which moves the marker off the
castle's real tile - a presentation choice, not a correctness one.

## Final fix: the blueprint must be sampled rotated for the inverted castle

After the blueprint started loading (ISO fix) the picture came back, but the
user's description was precise: "cursor and location fine, but it draws the
upside castle map on top of our revealed tiles". That is exactly a blueprint
orientation problem, and the real `F_MAP.BIN` confirms it numerically:

| flag cell (from the dump) | blueprint straight | blueprint rotated 180 |
|---|---|---|
| (24,54) | **0/16 texels** | 10/16 |
| (25,54) | **0/16** | 11/16 |
| (26,55) | **0/16** | 16/16 |

The reveal flags are stored in the player's (inverted) space, while the
blueprint is the *normal* castle's image, so at the player's cells the straight
blueprint is empty - which is why the minimap painted white borders
(index 14, the "blueprint empty" case) and looked like the wrong castle.

Fix: read the blueprint texel at `(0xFF - x, 0xFF - y)` when the castle is
inverted (a 180-degree rotation of the whole 256x256 bitmap), keeping the flags,
the page write and the cursor unrotated. Offline replay of the dumped state now
finds room shapes at every revealed tile instead of empty ones.

So the final model, with each piece traced to evidence:

| step | inverted castle | evidence |
|---|---|---|
| flags | `+0x400` half at the player's own tiles | `mapdump.bin` flag contents |
| blueprint | `g_BmpCastleMap` sampled at `0xFF - texel` | 0/16 vs 10-16/16 above |
| page -> display | no rotation | flags already in player space |
| cursor / window | raw tile | cursor (24,54) is a revealed tile |
| blueprint load | `Sotn3dsIsoReadFile("F_MAP.BIN;1")` | image had only index 14 before |

### The "1px down and right" feeling: measured, and it is the MARKER ring

Simulating the renderer over the dumped flags for the three window variants:

```
window +0 : |....#|.....|....#|....#|#####|
window -1 : |....#|.....|....#|....#|#####|   identical to +0
window +1 : |    | ....| ..##| ####| ####|   empty first column - breaks edges
```

So the survey window is **not** the knob (that also explains the confusing
1 px/2 px reports). The real asymmetry was in the marker: a 5 px tile needs a
7x7 ring starting one pixel out on every side, but the code drew an 8 px ring
from `(mx-1, my-1)` - 1 px of reach on the left/top and **2 px on the
right/bottom**, which reads exactly as "each tile is one pixel low and right".

Fixed to 7x7 (1 px on all four sides). The builder's own output has no bias:
each tile's outline lands on its last pixel of the 5 px cell.

### One-pixel alignment nudge (the only remaining cosmetic issue)

With the working configuration (blueprint rotated about 0xFF, flags and marker
in player space, no display rotation, symmetric marker ring) the map renders
correctly on hardware; what remains is that every tile reads **one pixel low and
one pixel left** in the inverted castle.

Because the builder's output is grid-aligned, a correction cannot be applied
inside the page build without also moving the marker (the marker is positioned
from the tile index and would separate from the image). It is therefore an
explicit, single place in the present path:

```c
int inverted_stage = (g_StageId & 0x20) != 0;   // STAGE_INVERTEDCASTLE_FLAG
float nudge_x = inverted_stage ?  1.0f : 0.0f;  // +1 px right
float nudge_y = inverted_stage ? -1.0f : 0.0f;  // -1 px up
```

applied to **both** the map quad and the marker, so they cannot drift apart.
Flipping either term changes one axis only - the cheapest way to settle the
last pixel without touching the builder again.

Measured facts that constrain this (from the dumped flags):
- mirroring the *window* by -1 changes nothing, +1 breaks the tile edges;
- the builder's own output has each outline on the last pixel of its 5px cell;
- the marker ring was 8px on a 5px tile (2px thick right/bottom) and is now a
  symmetric 7px.

### Closing the inverted-castle map (and why no 1px nudge)

Final state, verified on hardware: the inverted castle renders with real room
shapes, the revealed tiles are correct, and the marker and window sit on the
player's tile.

The last reported detail was a ~1px offset ("each tile looks one pixel low and
one to the left"). Attempts to correct it, and what they showed:

| attempt | result |
|---|---|
| survey window -1 | **pixel-identical** to +0 (measured offline) |
| survey window +1 | breaks the tile edges (empty first column) |
| mirror the blueprint about 0x100 instead of 0xFF | changes the shape by a whole texel (too much) |
| 1px nudge on the image + marker | imperceptible on hardware (a full-bleed quad moved 1px only shows a 1px edge) |

The builder's own output is grid-aligned (each outline lands on the last pixel of
its 5px cell), so there is no *structural* bias left to fix - what remains is a
sub-pixel/1px present-path detail with no measurable reference to correct it
against. It is therefore left as is, with the diagnostics removed:

- the one-shot `sdmc:/3ds/SOTN3DS/mapdump.bin` writer,
- the `MAP stage=… lo/hi …` trace line,
- the nudge code.

If this is ever revisited, the honest next step is a reference frame: capture the
in-game map screen and our minimap at the same tile at 1:1 (screenshot, not a
photo) and diff them - anything else is chasing a pixel by feel.

### Reference comparison (in-game map vs minimap, photos 2026-11-29)

Both screens show the same inverted-castle room cluster: a blob with the room
marker on the left, a horizontal corridor running right, one step in it. The
**shape, orientation and position agree**, and our marker (the red ring) sits on
the same room as retail's red square. So the long-standing "it draws the wrong
castle" problem is over.

The visible differences, and why they are not bugs:

1. **Retail's edge has "teeth"** (1px jaggies along a straight corridor edge).
   That is retail's own artefact: it paints a 4bpp 256x256 page through a 5x5
   reveal window and then displays it, so straight edges pick up 1px wobble.
   Our renderer draws a clean 5px grid from the blueprint, so the same edge is
   smooth.
2. **Scale**: retail shows 64 tiles across 256 pixels (4px per tile), while the
   minimap uses **5px per tile** (64 x 5 = 320, the full bottom-screen width).
   That 1.25x difference is why a "1px off" feeling persists: the same feature
   moves by a fractional pixel between the two, and no integer nudge can line
   them up.

So the ~1px offset is a *scale* consequence, not an alignment bug: our grid is
aligned to itself (outline on the last pixel of each 5px cell) and the marker
sits on the same room as retail's.

If exact 1:1 parity ever becomes desirable, the clean way is `MAP_TILE_PX 4`
and a 256px-wide image centred in the 320px screen - that makes every tile 4px
like retail, removes the fractional scaling, and would let the two maps be
diffed pixel for pixel. It costs 32px of empty margin on each side.

### The white outline was on the wrong edges - fixed by mirroring per TILE

The user's observation was exact: on the save room (the red square) the white
outline was **missing on the top and left** and the bottom edge came out **2px**
thick. That is not a scale issue and not a 1px shift of the whole map: the
outline was landing on the wrong *sides of each tile*.

Cause: the blueprint was mirrored as a whole 256x256 bitmap
(`btx = 0xFF - btx`). That mirrors the tile *and* the texel's position inside
it, so a tile whose content sits in texels 0..2 with an empty margin in texel 3
becomes content in 1..3 with the margin in texel 0 - the room's margin moves to
the tile's bottom/right, and that is exactly where the reveal's 5x5 window
writes the index-14 border. Measured on the dumped save-room tile:

```
whole-bitmap 180:   4 4 4 .      margin at right  -> outline bottom/right
                    4 4 4 1
                    4 4 4 .
                    . . . .
tile mirror only:   . . . .      margin at top    -> outline top/left
                    . 4 4 4
                    1 4 4 4
                    . 4 4 4
```

Fix: mirror only the *tile index*, keeping the texel's position inside the tile
(`btx = (0x3F - (btx>>2))*4 + (btx & 3)`, same for y). The room layout is
unchanged (rooms still sit on the mirrored tiles), only each tile's content is
upright again, matching the in-game map.

Verified on the dumped cluster: the save-room tile now reports
`top=True left=True` (before: both False) with a single-pixel border.

### Getting the authoritative reference: dump retail's own page

Two mirror hypotheses now disagree with the hardware reports in opposite ways:

- **whole-bitmap 180** (`0xFF - t`): the room *shapes* matched the in-game map
  ("very close") but the outline landed on the bottom/right and was 2px thick;
- **tile mirror** (`(63 - t/4)*4 + t%4`): the outline landed top/left as the
  in-game map shows, but the shapes then had "walls where there are none",
  i.e. the content is wrong.

That means the two questions are separate: *which shape* to paint and *where the
outline* comes from. Photos cannot answer it any more.

The authoritative reference is the retail painter itself, which this port runs:
`func_800F2120` paints the map page into VRAM at `(0x340, 0x100)` using
`func_800F1B08`. So `SOTN3DSGPUMapPageDump` writes that page - the exact bytes
retail produced - to `sdmc:/3ds/SOTN3DS/mappage.bin` (magic 'PAG1', stage id, then
256x256 4bpp indices), once per boot after entering play.

Comparing that page with our own image (`mapdump.bin`, re-enabled for the same
run) removes every remaining assumption:

- if retail's page has the room at the mirrored tile with the *whole-bitmap*
  orientation, our "shape" answer is A and only the border pass needs changing;
- if it matches the tile-mirror orientation, A's apparent match was a
  coincidence and the content sampling must change;
- and the border's own position in retail's page shows exactly which side its
  5x5 window writes, so the outline can be reproduced rather than guessed.

### The image dump settled the content question (variant A), and the page dump needed a fix

Reconstructing our own dumped image as ASCII (1 char per tile, from
`mapdump.bin`, cursor at (24,54)):

```
y=54 |                        RBB                                     |
y=55 |                          BBBBBBB                               |
y=56 |                          B     B                               |
```

The corridor's middle row is **empty** - those are the "walls/open spaces where
they shouldn't be". That is the tile-mirror sampling: the blueprint at a
mirrored *tile* belongs to a different room, so cells the player walked come out
as walls. The whole-bitmap 180-degree sampling does not have this problem (its
shape matched the in-game map), so the content sampling is back to it.

The first `mappage.bin` was useless for its own reason: it held 1146 tiles of
index 6 - unrelated VRAM - because
1. the dump fired as soon as the player was in play, i.e. before the retail
   painter had ever run (the page is only painted when the map screen opens or
   the castle is switched), and
2. it packed nibbles in an ambiguous order.

Both fixed: `func_800F2120` now bumps `g_Sotn3dsMapPagePaints`, and the dump
waits for it and writes **raw 16-bit VRAM words** (`PAG2`), re-dumping on every
paint. So the procedure is: enter the inverted castle, walk, **press SELECT**
to open the map, then copy `mappage.bin` (retail's page) and `mapdump.bin` (our
image) off the SD.

## SOLVED against retail's own output: window -1 for the inverted castle

Retail's page dump (`mappage.bin`, `PAG2`) contains what `func_800F2120` really
painted: 26 tiles at `(31..40, 7..10)` with fill index 1 and border index 14.
Our image had its content at `(24..32, 54..56)`, which is exactly the 180-degree
rotation of retail's tiles (`63-31=32`, `63-7=56`), i.e. our image is retail's
page after the rotation its map screen applies - the two are comparable.

Scoring every sampling variant against that reference over the room area
(2560 texels):

| variant | matched | differing |
|---|---|---|
| window `+0`, blueprint mirrored *(was current)* | 2459 | 101 (96.1%) |
| **window `-1`, blueprint mirrored** | **2559** | **1 (100.0%)** |
| window `+0`, blueprint straight | 2311 | 249 (90.3%) |
| window `-1`, blueprint straight | 2402 | 158 (93.8%) |

So the missing piece was the **window's one-texel overhang**: it has to follow
the mirrored sampling (`ox = oy = -1`), whereas retail keeps its window at the
right/bottom because it mirrors the whole *page* on screen instead.

That single change explains every symptom of the last several rounds: the white
outline appearing inside the wrong edge, the bottom edge looking 2px thick (the
real border plus our one-texel content bleed), and the "walls where there are
none" (fill painted one texel into the neighbouring tile).

Verified: the builder now reproduces retail's page for the inverted castle at
2559/2560 texels.

### After the 100% match: only the MARKER needed moving

With the window at `-1` the image reproduces retail's page rotated (2559/2560
texels), but the picture "moved a bit in the wrong direction" on hardware. The
reason is arithmetic: retail's reveal window paints one texel **past** the tile
on the right/bottom, and after the 180-degree rotation that overhang lands on
the tile's **left/top** side - i.e. the room's content sits one pixel up/left of
the tile grid.

So the image is correct and must not be shifted; what lagged behind was the
marker, which is positioned from `tile * 5`. It is now drawn one pixel up/left
in the inverted castle so it sits on the room:

```c
if (g_StageId & 0x20) { mx -= 1.0f; my -= 1.0f; }
```

(The earlier nudge attempt moved the *image* as well, which is why it appeared
to do nothing useful: it shifted a already-correct picture and the marker
together.)

### Root cause of the last 1px: the 4->5 scaling itself

After the window fix the page matched retail at 2559/2560 texels, yet hardware
still showed doubled borders and a 1px feel. The image-level diff against
retail's page explained it: the remaining disagreements were concentrated at
`dy=3`, `dx=3`, `dy=0` - the tile edges - i.e. not placement but the **4->5
scaling**, which must duplicate one texel per tile. A 1-texel border therefore
becomes 2px wherever the duplicate lands on it, and the room's content sits one
texel off the tile grid (which is why the marker needed nudging).

So the map is drawn at **4px per tile** now: 64 tiles = 256px, 1:1 with retail's
4bpp page, no duplication and no fractional placement. The image is centred in
the 320-wide screen (32px margins either side), and the marker no longer needs a
nudge because the tile grid and the content coincide again.

Trade-off: the map no longer spans the full screen width. In exchange it is a
literal copy of what retail paints, so borders are 1px and nothing is
sub-pixel - which is what the last several rounds were fighting.

### The 4px/tile build crashed at load: buffer overflow by design flaw

`SOTN3DSGPUMap1to1b` crashed while loading the game, and the cause is plain
arithmetic - two sets of constants that must agree but do not:

- the rasterizer allocates the image buffer as
  `linear[MAP_IMG_W * MAP_IMG_H]`, which the experiment set to **256x256**
  (65536 u32);
- the builder in `src/dra/5087C.c` still draws at its own `SOTN3DS_MAP_PX 5`
  and `SOTN3DS_MAP_IMG 320`, so it writes **102400 u32** - 36864 u32 (144 KB)
  past the end of the buffer.

That is memory corruption, hence a crash on load rather than a visual bug.

Lesson: the image size lives in **two** places (the port's rasterizer and the
game-side builder) with no shared header. Any change to `MAP_TILE_PX` /
`MAP_IMG_W` must change `SOTN3DS_MAP_PX` / `SOTN3DS_MAP_IMG` in `5087C.c` in the
same commit - or 1:1 (4px) mode will corrupt memory exactly like this.

Reverted to the 5px/320 build (the verified 100% page match) and, per the user's
reading that the last nudge went the wrong way, the marker nudge is flipped to
+1/+1.

### The remaining 1px: now tunable on the SD, not per rebuild

The image itself is settled (100% match against retail's own painted page), so
what is left is a one-pixel placement of the whole image (and, with it, the
marker). Rather than a rebuild per direction and another round of photos, the
present path reads it from the SD card:

```
sdmc:/3ds/SOTN3DS/mapnudge.txt     ->   "<dx> <dy>"   e.g.  "-1 1"
```

values clamped to -4..+4, applied to the map quad and the marker together, so
they stay aligned. Default (no file) is 0,0 which is the verified 100%-match
placement. The file is read once at boot, so changing it needs a restart, not a
new build.

### Which change actually moved the map, and why the nudge felt inert

Only **one** commit in the whole saga moved the map image:
`c3d8ea4 "shift the reveal window -1 texel for the inverted castle"`. Everything
else changed *what* is drawn (blueprint orientation `0xFF` / per-tile / `0x100`,
display rotation added and removed, ISO blueprint load) or was a placement nudge
of 1px, which on a full-bleed image is invisible (it only shows as a 1px line at
one border).

The file-driven nudge appeared to do nothing for a second reason: **the bottom
framebuffer is portrait**. In `bvert`:

```
clip.x = 1 - canvas.y / (w/2)      clip.y = 1 - canvas.x / (h/2)
```

so `canvas +x` is screen **UP** and `canvas +y` is screen **LEFT**. Applying the
file's `dx dy` directly therefore moved the image up/left on swapped axes - the
opposite of the name and along the axis nobody was looking at.

Fixed in `SOTN3DSGPUMapNudge2`: the file now reads naturally
(`+dx = right, +dy = down`) with the swap and sign flips applied inside, and the
loaded value is written to `trace.log` as

```
minimap nudge dx=… dy=… (right/down)
```

so a run proves whether the file was read at all.

### Marker: reverted to a plain tile-sized ring

The marker accreted changes that were never justified: a 7x7 ring (one pixel
outside the tile on every side), a symmetric-ring fix, and two nudge experiments
(-1/-1 then +1/+1). None of it was the actual problem - the alignment lives in
the image (and now in `mapnudge.txt`).

Now it is a plain 1px ring exactly around the tile's 5x5 cell:

```
bquad(mx,      my,      5, 1)   top
bquad(mx,      my + 4,  5, 1)   bottom
bquad(mx,      my,      1, 5)   left
bquad(mx + 4,  my,      1, 5)   right
```

i.e. 5x5 instead of 7x7, so it frames the tile rather than overhanging it, and it
no longer consumes the map nudge (that applies to the image only).

## Reverted to 87464ce (the last satisfying state)

Seven commits of map experiment followed `87464ce` and none of them improved the
result; several were wrong on their own terms (the 4px/tile build overflowed the
image buffer because the builder's `SOTN3DS_MAP_PX`/`SOTN3DS_MAP_IMG` constants
still said 5px/320). Verified that the range `87464ce..HEAD` touched only
`port/3ds/source/c3d_rasterizer.c` and this document - no other work was in
flight - and reverted:

- `port/3ds/source/c3d_rasterizer.c` restored with `git checkout 87464ce --`;
- the one build-tree edit from that range (`src/dra/5087C.c`, the reveal-window
  shift of -1 texel from `c3d8ea4`) reversed by hand, since the build tree is
  not tracked.

State of the minimap in `87464ce`:

- 5px per tile, 320px image = full screen width;
- blueprint sampled with the whole-bitmap 180-degree mirror (`0xFF - t`);
- reveal window at the tile's page origin (no shift);
- marker: the original 7x7 ring;
- the two diagnostic dumps (`mapdump.bin`, `mappage.bin`) are present, and the
  page dump waits for the retail painter (raw u16, `PAG2`).

`dist/SOTN3DSGPU-Map87464ce.3dsx` is exactly that state.


## 2026-12-20: teleport amber + opened secret passages (promoted)

User-reported map polish:

- Teleport rooms were white because `F_MAP.BIN` index 5 was mapped to the
  near-white mark color. Retail upper-screen screenshot sampling showed the
  actual teleport-room color is `#FF8400` (RGB 255,132,0); the bottom map now
  uses the darker matching tone `#C88410` (RGB 200,132,16), consistent with
  the user-preferred darker bottom-screen palette.
- Opened secret rooms still looked like walls because the bottom map only
  read the blueprint + reveal flags and never simulated retail's
  `DrawSecretPassageOnMap()` page edit. `Sotn3dsMapBuild` now applies each
  opened `D_800A2BC0` entry (correct normal/reverse flag, full-reveal gate,
  and 180-degree page mapping for inverted), and `c3d_rasterizer.c` keys its
  cache on the new `Sotn3dsMapSecretState()` bitmask.
- Regenerated patch `0039-bottom-screen-map-hook.patch`.
- Hardware-confirmed on `MapPolish3` and promoted to stable
  `282d7638b5532016fd8362506f205bd7` (66 SOTN patches, 19 psyz patches).


## 2026-12-22: inverted-castle 1-texel offset settled from pixel-perfect screenshots

With hardware screenshots of the pixel-perfect in-game map (top) and the
custom bottom map, the remaining offset was measured instead of guessed:

- top map is the retail 256x256 page at **4 px/tile**; bottom custom map is
  **5 px/tile**; after 5/4 scaling the room shapes align.
- Comparing reconstructed 4x4 page texels from the bottom screenshot against
  the top page at tile-grid origin `(71,-20)` showed the current builder's
  content is **+1 page texel right and +1 page texel down inside the reveal
  window**: the custom map is missing the top/left border row/column and
  spills an extra bottom/right border into the next tile.
- This matches the earlier offline finding against retail's painted page:
  inverted-castle reveal window needs the `-1,-1` overhang (`ox = x*4 - 1,
  oy = y*4 - 1`, blueprint still sampled with whole-bitmap `0xFF` mirror) to
  match retail at 2559/2560 texels; current `+0` matched only ~2459/2560.

Fix in `Sotn3dsMapBuild()` (`src/dra/5087C.c`, patch `0039`):

```c
int ox = x * 4 - (inverted ? 1 : 0);
int oy = y * 4 - (inverted ? 1 : 0);
...
int btx = inverted ? 0xFF - vx : vx;
int bty = inverted ? 0xFF - vy : vy;
...
if ((unsigned)vy > 255) continue;
...
if ((unsigned)vx > 255) continue;
```

The bounds checks are required because tile row/column 0 now writes to
`-1` in the inverted castle. The blueprint sample must use the **destination**
texel (`vx/vy`) with the 0xFF mirror; shifting only the window origin left the
source one texel out of step and doubled the split (seen in Azahar).
The marker stays on the tile grid; this fixes the page content itself, not a
whole-image nudge.

Follow-up corner fix (2026-12-22): after the window/source fix the map was
near-perfect but isolated room-corner border texels became 2x2 squares. The
4->5 border-aware scaler checked only `t[0][3]` / `t[3][0]`; it now checks the
whole last column / last row for border indices 13/14, so isolated corner
pixels stay 1px.

Promoted from `dist/SOTN3DSGPU-v15-MapInvCorner.3dsx`, md5
`40e2bfc644f64db7dec5acf184970480` (69 SOTN / 20 psyz patches), after user
confirmation in Azahar that the map looks perfect against the in-game map;
test artifact removed. Supersedes `3c673e1fd8b102314139700082b5ff9a`.
