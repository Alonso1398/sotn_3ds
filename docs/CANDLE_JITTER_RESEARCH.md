# Blue-flame wall candle jitter: narrow flip-frame pivot correction (2026-12-21)

Field report: Marble Gallery **blue-flame wall candles** jittered left/right on
the 3DS even in 1:1 pixel-perfect mode; the flame/candle sprite should flicker
without the sprite box shifting. (This is separate from the glass-candle
flickering vertical-line issue, which was fixed by the renderer's tiny UV
inset for entity quads.)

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
  emitted at poly x `116` vs frame 1 `117` — the 24x24 sprite jumped 1px left
  every 4 frames.
- There is **no extra frame flag** distinguishing blue-flame candles from
  other sprites: frame 2 is flags `2` exactly like many other single-part flip
  frames. The distinguishing fact is the animation frame itself:
  `animSet == 3`, `pose == 2`, single-part (`spriteSheetIdx == 1`).

## Fix (patch 0075, `src/dra/4B758.c`)

The first version of patch 0075 mirrored geometry/pivot for all single-part
frames with `animFrameFlags & 2`. That fixed the blue-flame candle but also
shifted other retail UV-only frames (large 5-heart pickup, inverted-castle
candelabra with big stands, explosions, gold sparkle, small rising heart, tall
CHI/RCHI candles).

Corrected patch 0075:

- Keep retail UV-only flipping for all animation frames
  (`tempFlagCheck = (animFrameFlags & 2) ^ r->flipX` for UVs, geometry/pivot
  based on `r->flipX` as before).
- Before `polyX`, shift only the blue-flame candle frame's pivot by +1:

```c
if (r->animSet == 3 && pose == 2 && r->spriteSheetIdx == 1 &&
    (animFrameFlags & 2)) {
    r->xPivot++;
}
```

- This keeps frame 2's box identical to frame 1 (`x-11..x+13` for right-facing,
  `x-12..x+12` for left-facing) while every other single-part flip frame keeps
  its original retail geometry. Both `RenderEntities` and `RenderEntitiesPSP`
  are updated.

## Validation

The broad original fix was hardware-confirmed for the blue-flame candles and
save/CD foregrounds on stable `57a4fb97415e`. This narrow correction keeps the
blue-flame candle box identical while restoring the other sprites' pre-0075
UV-only geometry.

Test artifact: `dist/SOTN3DSGPU-v15-BlueFlameFix.3dsx`, md5
`6320327f55db2a6ab63614fd24ee153c` (awaiting hardware confirmation).

Check on hardware:
- Marble Gallery blue-flame wall candles still flicker without jitter.
- Large 5-heart pickup animation smooth (no 3px/1px jump).
- Inverted-castle candelabra with big stands do not pop.
- Candle explosions / gold sparkle / small rising heart / tall CHI/RCHI
  candles do not jitter.
