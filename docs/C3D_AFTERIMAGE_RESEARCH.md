# Research: afterimage cost, tint, and the C3D color path

Written 2026-11-17 (research mode, no code changed). Follows the instrumented
finding that disabling `DrawPlayerAfterImage()` stabilises ~30 fps while
moving, and the observation that afterimages render black-ish instead of
blue-ish.

## How Alucard afterimages work (source)

- 3 afterimage entities `E_AFTERIMAGE_1..3` are permanent player companions
  (`src/dra/692E8.c` ~line 241): `e->animSet = ANIMSET_DRA(1)`,
  **`e->unk5A = i + 1`** → they draw through `g_PlayerDraw[1..3]`.
- `InitPlayerAfterImage` (`src/dra/alu_anim.c`) copies the player's pose into
  a 6-slot ring of `PRIM_TILE` records: `x1 = PLAYER.animCurFrame`
  (note: `PLAYER.animCurFrame` at that point usually has `ANIM_FRAME_LOAD`
  **cleared** — it is cleared by `PlayAnimation` each frame before use),
  `y1 = 0` (blend mode), `y2 = palette`.
- `DrawPlayerAfterImage` (`alu_anim.c` ~91): every other frame it promotes a
  ring slot into the visible afterimage entities:
  `animCurFrame = prim->x1` (NO `ANIM_FRAME_LOAD` bit),
  `blendMode = prim->y1` (0 or 16 → **`BLEND_QUARTER` path**),
  and sets `PRED/PGRN/PBLU(plDraw) = prim->r0/b0` with
  **`plDraw->enableColorBlend = true`** — the blue-red fade tint.
- In `RenderEntities` (`src/dra/4B758.c` ~296): `blendMode` →
  `setSemiTrans(poly, true)` + `poly->tpage += BLEND_QUARTER`; and
  `enableColorBlend` → the four vertex colours from `plDraw` with
  `setShadeTex(poly, false)` — i.e. **textured prims get modulated by the
  vertex colour**, exactly the blue fade.

## Finding 1: the C3D backend discards vertex colours on textured prims

`add_triangle()`/`add_sprite()` in `c3d_rasterizer.c` still do:

```c
int cr = textured ? 255 : a.r;   // forced white for all textured prims
```

So **every tinted textured primitive loses its colour**: afterimages render
with raw texture colour (dark sprite → "black-ish") instead of the
blue-white fade. Software applies the tint in `ShadeTexel` and looks correct.

**Fix (visual, also likely part of the perf story):** pass the real vertex
colour through, as software does:

```c
add_vertex(&a, tex, ua, va, a.r, a.g, a.b, alpha);   // not 255
```

The GPU already modulates `GPU_TEXTURE0 × GPU_PRIMARY_COLOR`
(`GPU_MODULATE` texenv), so this is a small, faithful change. It must keep
the V-flip and all decode fixes; only the colour plumbing changes.

## Finding 2: why six quads cost ~7 fps — decode, not fill

The afterimage entities draw through `g_PlayerDraw[1..3]` — **three distinct
`PlayerDraw` slots, each with its own `rect0` page region and tpage**
(`(rect0.x >> 6) + 0x10`, from `D_800A21B8`: slots 1–3 use x 0x0221/0x0231/
0x0201@y0x181 → **tpage 0x18**).

Each afterimage entity has `ANIM_FRAME_LOAD` **clear** in `animCurFrame`
(promoted from `prim->x1`, which stores `PLAYER.animCurFrame` without the
load bit). In `RenderEntities` that means **each of the 3 entities performs
its own `LoadImage(&plDraw->rect0, spriteData)` of the current pose, every
frame they are visible** — three extra player-page writes per frame.

Per write our backend does: VRAM diff (whole sprite rect) → dirty rect →
partial tile decode of that page/CLUT **per PlayerDraw slot page** → per-slot
`C3D_TexUpload`-class work. Three slots × per-frame reload × dirty-tile
decode is plausibly the ~5–7 ms/frame we measured while moving.

On PS1 this is cheap: the same 2 KiB DMA goes to VRAM and the GPU reads VRAM
directly — no decode, no upload, no diff. Our CPU-side texture pipeline
multiplies that cost by the number of PlayerDraw slots.

## Fix directions (perf)

1. **Deduplicate identical page writes across PlayerDraw slots.** When
   `LoadImage` data for slot N equals the already-written content (our
   `C3D_LoadImage` already diffs against VRAM), nothing is marked dirty —
   but the **three slots are different VRAM regions** (rect0.x differs), so
   the same sprite bytes are written three times to three regions and each
   region's texture page entry redecodes. Options:
   a. keep per-slot VRAM writes (they are the game's semantics) but
      **decode lazily only when the slot's page is referenced this frame**
      (already true via decode-on-use) — the remaining cost is the diff +
      three partial decodes. Cheap wins: skip the full-rect diff when the
      source rect equals the previous write for that slot (cache per-slot
      `rect+hash`); the game rewrites the *same pose* to all three slots.
   b. **detect the afterimage case structurally**: three
      `LoadImage`s with identical data to different rects within one frame →
      write once, copy decoded tiles to the other slots' textures (memcpy of
      the same tiled block, no re-decode).
2. **Reduce blend cost**: afterimages are semi-transparent full-sprite quads;
   PICA blending is cheap, but six blended quads over the player still cost
   fill. If (1) is insufficient, examine whether C3D blending state changes
   per-quad (currently one global blend mode; fine).
3. If neither suffices: profile one slot's decode path (`dec_ms` with
   afterimages on/off) to confirm the split.

## Fix directions (colour)

Implement the vertex-colour passthrough (Finding 1). Expected: afterimages
blue-white fading, matching software; also fixes any other tinted textured
primitive (subweapon flashes, damage tints, fade effects) that currently
renders untinted.

## Test plan

1. Vertex-colour passthrough build → verify blue afterimages + no other
   regressions (background tiles are mostly `setShadeTex(true)` =
   full-bright, so they should be unchanged).
2. Same-slot write dedupe (1a) → verify moving FPS with afterimages ON
   approaches the afterimages-OFF baseline.
3. Only if needed: structural afterimage dedupe (1b).

## Related open item

CD room at ~45 fps vs placeholder build's ~60: the placeholder build replaces
all texture work, so the gap is real texture/decode cost in that room; treat
separately from afterimages (its page set is small and static; likely
first-use decodes and present-time upload).
