# Glass-candle jitter: flipped animation frame geometry (2026-12-21)

Field report: Marble Gallery glass candles (wall blue-flame candelabra) jittered
left/right on the 3DS even in 1:1 pixel-perfect mode; flames should flicker but
the candle body should stay put. Other candle types (standing candles) were
unaffected.

## Trace finding

Captured in NO0 room 0 (`spawn=marble-soul`):

- Entity `EntityBreakable`, `animSet=3` (DRA(3)), frames alternate `1↔2`
  every 4 frames; tpage/clut and 24x24 sprite size constant (no per-frame
  texture/CLUT reload, so not temporal texture skew).
- Retail frame data (`src/dra/gen/us/D_800D0F68.h`):
  - `D_800D0F68_1`: flags `0`, xPivot `-11`, 24x24, UV `128..152`
  - `D_800D0F68_2`: flags `2`, xPivot `-12`, same rect horizontally flipped
- `RenderEntities` used the flip flag (bit 1) only for UV direction. For
  single-part frames it did not mirror the pivot/geometry side, so frame 2 was
  emitted at poly x `116` vs frame 1 `117` - the whole 24x24 sprite jumped 1px
  left every 4 frames.

## Fix (patch 0075, `src/dra/4B758.c`)

Use `tempFlagCheck = (animFrameFlags & 2) ^ r->flipX` for pivot sign / geometry
mirroring / `func_800EB758` when `r->spriteSheetIdx == 1` (single-part frames).
Multi-part composite frames (room foreground overlays in save / CD rooms, 14
parts) keep their part boxes fixed and flip only UVs as before - applying the
geometry mirror there scattered the composite parts, which was caught and
fixed in the follow-up CandleFlip2 test.

## Validation

Hardware-confirmed on stable `57a4fb97415e`: flames still flicker, glass-candle
bodies stay put, and save/CD-room foreground elements render correctly.
