# Frozen Shade ice attack rendered white: GTE color command constants (2026-12-21)

## Symptom & reproduction

Frozen Shade's ice/crystal attack kept its proper polygons/shadows but rendered
completely white instead of icy blue/translucent shards.

Reproduced in Azahar using a temporary NO4 spawn point (`stage=0x09`, room
index 2 — the room whose `objLayoutId=3` contains the two `E_FROZEN_SHADE`
entries from `src/st/no4/gen/e_layout.c`; room index 3 loads a different
layout and shows only the vertical stair room). Frozen Shade's idle AI triggered
the attack naturally when the player stood nearby.

## Root cause

`func_us_801DB1E8` (and the crystal state in `EntityFrozenShade`) builds the
ice shard triangles with `NormalColorCol(points[0], primaryColor, color)`.
Temporary tracing showed `primaryColor` was e.g. `(17,19,23)` (blue-ish) but
`NormalColorCol` returned alternating `(255,255,255)` or `(0,0,0)`
saturated colors depending on the normal.

In `tools/psyz/psyz/src/psyz/libgte.c`, both `NormalColorCol` and
`NormalColorDpq` passed **byte-swapped full COP2 instruction words** to the
25-bit command decoders:

- `0x1B04084B` is the byte-swap of `0x4B08041B` (`NCCS` with sf=1, lm=1); its
  low bits decoded as `sf=0, lm=0` -> unshifted huge MAC/IR values saturate.
- `0x1304E84A` is the byte-swap of `0x4AE80413` (`NCDS` sf=1, lm=1); same issue.

Normal PS1 SDK / psyz's own `Psyz_GteNccs()` uses `0x0108041B` (`NCCS`,
sf=1, lm=1). With the corrected command constants, `NormalColorCol` returns
plausible dark blue values matching the primary color/lighting (e.g.
`12,14,20`, `16,18,25`, `4,5,9`, ... instead of 255/0).

## Fix

New patch `patches/psyz/0021-fix-gte-normalcolor-command.patch` (psyz patch
series 19 -> 20):

```c
// NormalColorCol:
int sf = CMD_SF(0x0108041B), lm = CMD_LM(0x0108041B);
// NormalColorDpq:
int sf = CMD_SF(0x00E80413), lm = CMD_LM(0x00E80413);
```

This is a shared GTE correctness fix (also affects any other user of
`NormalColorCol` / `NormalColorDpq`, e.g. stage-name 3D effects, castle-door
silhouettes, etc.), not a C3D renderer-specific workaround.

## Validation

Azahar: Frozen Shade ice shards now render in blue/icy tones (no visual
regressions observed), with traced RGB values in the expected dark-blue range.

Hardware-confirmed on promoted stable `1bdbe5d2d486`: attack is no longer
white. **Follow-up nuance**: on hardware the color still feels slightly lighter
than expected; Azahar looked right. Low-priority check against a PS1/side-by-
side reference before changing shared GTE color math (also used by stage-name
3D, castle-door silhouettes, armor lord, etc.).

Promoted from `dist/SOTN3DSGPU-v15-FrozenShadeFix.3dsx`, md5
`1bdbe5d2d4862cc0b9154aaaaade3453` (69 SOTN patches + 20 psyz patches);
test artifact removed. This build was later superseded by the red-door glow
fix (`3c673e1fd8b1`).
