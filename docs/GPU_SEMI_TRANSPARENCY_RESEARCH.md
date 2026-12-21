# GPU semi-transparency: STP per-texel blending (research, 2026-11-20)

Research-only pass for the candle/menu/map-blend issue. No code changed.

## Symptoms (field reports)

- `SOTN3DSGPUBlend`/`Blend2` (modes 0-3 implemented per primitive):
  map dim quad now darkens correctly (mode 2), **but candles render
  transparent** (whole prim ghosts) and the main menu is still a bit
  dark. The **software build renders both correctly**, so both remaining
  issues are GPU-path fidelity, not data.

## The PS1 rule (ground truth: this repo's software rasterizer)

`tools/psyz/psyz/src/platform/3ds/software_rasterizer.c`,
`RasterTriangle` (~line 221) and the sprite/quad variants (~335, ~379):

```c
u16 texel = SampleTexture(...);
if (texel == 0) {
    continue;                    // fully transparent: not drawn at all
}
blend = semi && (texel & 0x8000); // per-TEXEL: only STP texels blend
...
if (!blend && !preserve_masked) {
    vram[..] = color;             // opaque write
} else {
    WritePixel(x, y, color, blend, abr);  // abr = (tpage >> 5) & 3
}
```

So for a **textured semi-transparent prim** (ABE on) there are three
per-texel outcomes:

1. texel `0x0000` (black, STP=0): cutout - pixel not drawn
2. texel STP=1: blend with the abr equation
3. texel STP=0, non-black: **opaque write** (no blend!)

For untextured semi prims (the map dim quad) the whole prim blends -
that case already works.

## What the GPU path does today (and why candles broke)

1. **The decoder throws the STP bit away.**
   `port/3ds/source/c3d_rasterizer.c` ~line 137:

   ```c
   static u32 ps1_to_rgba8(u16 c) {
       ...
       u8 a = (c == 0) ? 0x00 : 0xFF;   // alpha = cutout only
   }
   ```

   So the decoded texture alpha carries ONLY the cutout state; STP
   (bit 15, available in VRAM: CLUT entries and 15bpp texels are raw
   u16 and keep it - confirmed, e.g. `e_table_blue_flame_p.h` has 60/64
   entries with `0x8000` set) never reaches the GPU.

2. **Semi is a per-primitive flag in the GPU path.** With `semi=1` the
   whole prim blends with the tpage mode (`candles still transparent`
   after gating the mode on `semi`). But the candle prim is semi AND its
   texels are (mostly) STP=0, so PS1/SW render the body opaque; the GPU
   renders the whole prim ghosted. Same class for the menu.

3. The texenv already multiplies alpha:
   `C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE)` ->
   `fragment.a = tex.a x prim.a`. So if the decoder encoded STP into the
   texture alpha, per-texel factors would come out with **no shader or
   texenv changes**.

## Palette statistics (sampled, src/st/*/gen/*_p.h)

- Many sprite palettes are **all-STP** (e.g. `e_table_blue_flame_p.h`:
  60/64 STP + 4 cutout) - for these, whole-prim blending is CORRECT
  (every non-cutout texel blends). Ghost candles/flames of this kind
  are the retail look.
- Some are **mixed** (e.g. `e_cloche_p.h` 30 STP + 120 opaque,
  `e_skelerang_p.h` 7 STP + 38 opaque) - these are the ones the current
  GPU path renders wrong.
- "Candle transparent" therefore means its palette has non-STP body
  entries (mixed or plain), consistent with SW looking right.

## Expressibility on the PICA200 (fixed-function fragment blending)

Blend is `out = srcF * F + dstF * B` with fixed enum factors; we cannot
switch equations per pixel. Per-texel we need, per abr mode:

| abr | STP=1 wants | STP=0 wants | single pass possible? |
|-----|-------------|-------------|----------------------|
| 0   | 0.5B+0.5F   | F (opaque)  | no (src factor would have to be 0.5 or 1, not an enum fn of alpha) |
| 1   | B+F         | F           | **yes**: `src=ONE, dst=SRC_ALPHA` with a=STP -> F+STP*B |
| 2   | B-F         | F           | no (REVERSE_SUB can't add F back) |
| 3   | B+0.25F     | F           | no |

And cutout (0x0000 STP=0) must be skipped in every pass.

Conclusion: modes 0/2/3 need **two draws** for mixed textures; mode 1
could be single-pass but a uniform two-pass is simpler.

### The three-state alpha problem

One texture alpha byte must encode three states for the two passes
(cutout / opaque / semi), but the two passes need two different masks:

- pass A (semi texels): `a = STP` (cutout is STP=0, so it is 0 here - good)
- pass B (opaque texels): `a = !STP && !cutout` - a "V shape" of the same
  data, NOT expressible by any linear texenv op on one alpha channel.

So pass B cannot reuse pass A's texture, and neither can reuse the plain
cutout texture (its alpha is 255 for semi texels too - pass B would draw
them opaque and pass A would then blend F over F).

## Design (for the work pass)

**CLUT classification at decode time** (the clut is right there; 16/256
entries, trivial to scan; also scan the page for 15bpp):

- **No non-cutout STP entries**: a semi prim on this texture behaves
  exactly like an opaque prim (rule 3 everywhere). Draw once with the
  existing PLAIN texture, blend state opaque. **This alone likely fixes
  the candle and most UI.**
- **All non-cutout entries STP**: whole-prim blend is correct; draw once
  with the PLAIN texture and the abr blend (vertex alpha = mode factor;
  cutout alpha 0 already gates cutout). No new texture needed.
- **Mixed**: two draws with two texture variants, both decoded by the
  same tile decoder with a per-texel alpha policy:
  - `TEX_MASK_OPAQUE`: `a = (!STP && c != 0) ? 255 : 0`
  - `TEX_MASK_STP`: `a = (STP) ? 255 : 0` (cutout: 0)
  - order: **pass B (opaque mask, opaque blend) first**, then pass A
    (STP mask, abr blend). Per pixel the passes are disjoint (each pixel
    is one texel), and pass A's `a=0` texels preserve pass B via
    `dst`:
    - mode 0: `ADD src=SRC_ALPHA dst=ONE_MINUS_SRC_ALPHA`, a=STP*0.5
    - mode 1: `ADD src=SRC_ALPHA dst=ONE`, a=STP*1
    - mode 2: `REVERSE_SUBTRACT src=SRC_ALPHA dst=ONE`, a=STP
    - mode 3: `ADD src=SRC_ALPHA dst=ONE`, a=STP*0.25
    (vertex alpha carries the factor; MODULATE multiplies it in)

Concrete anchors:
- `ps1_to_rgba8` -> take a mask-policy argument (or decode via
  `TexCache.variant`).
- `TexCache` gains `u8 variant` (PLAIN/OPAQUE/STP) + `u8 mask_class`
  (none/all/mixed) computed on first decode; `get_texture(tpage, clut,
  raw, variant)` key includes it.
- `C3D_PushPrim`: when `semi && textured`, look up the mask class and
  either downgrade to opaque (no STP), keep single draw (all STP), or
  emit the two draws (both texture ids resolved up front; the batch key
  is already (tex, blend), so the two draws naturally land in separate
  batches).
- `add_sprite` path (SPRT prims): identical treatment - sprites are the
  main users of mixed semi (candles).
- 15bpp direct textures (depth 2/3): texel bit 15 is the STP - same rule,
  same policies.

### Risks / notes

- **Texture cache pressure**: mixed (page,clut) pairs now hold up to 3
  entries (PLAIN shared with opaque prims + OPAQUE + STP). Mixed
  textures looked rare in the sample (4/60). MAX_TEX=160 may need a bump
  or LRU awareness of variants; watch the eviction counter.
- **Partial redecode** (`pending_tiles`, `used_mask`, `tile_groups`):
  the variant decodes share the same VRAM source; dirty-tile logic per
  cache entry already handles this per texture, so each variant tracks
  its own dirty state - no cross-variant invalidation needed, but decode
  cost doubles for mixed textures when tiles change (acceptable: few).
- Perf: semi prims are a small fraction of the scene; two draws only for
  the mixed subset. The budget counter (`bud_*`) should stay ~unchanged.
- `raw` (unmodulated) semi prims: same masks; vertex alpha still carries
  the factor (MODULATE only affects rgb when raw? - verify: with
  `C3D_Both MODULATE`, alpha still multiplies; raw only forces rgb=255
  at the vertex level in this port, so alpha path is unaffected).
- The **menu darkness** may or may not be this same bug (menu UI is semi
  textured prims); re-evaluate after the fix - if still dark, diff a
  menu frame against the SW build pixel-wise before changing anything
  else.

## Test checklist (after implementation)

1. Candles in the Entrance: opaque body, additive flame (all-STP flames
   stay blended - retail look).
2. Map dim still darkens (untextured mode-2 quad - regression check).
3. Menus brightness vs the SW build.
4. Mixed sprites: cloche, skelerang, ghost bat.
5. Glass/water/ghost effects still blend (mode 0/1).
6. Cutout: no black boxes around any sprite (pass B's alpha=0 at cutout).
7. Perf: `gpu_fps` still 60, decode counters not exploding.

# IMPLEMENTED (2026-11-20) - build SOTN3DSGPUStp.3dsx

Implemented exactly as designed above:

- `ps1_to_rgba8(c, variant)`: variant 0 plain (cutout only), 1 opaque mask
  (`!STP && c != 0`), 2 STP mask (`STP`).
- `TexCache.variant` is part of the cache key (`get_texture(tpage, clut,
  raw, variant)`, fast path included), so each variant decodes and tracks
  dirty tiles independently from the same VRAM source.
- `clut_mask_class(tpage, clut)` scans the 16 (4bpp) or 256 (8bpp) CLUT
  entries once per prim and returns 1 = no STP, 2 = all STP, 3 = mixed.
  15bpp direct textures return 2 (whole-prim blending, unchanged).
- Primitive paths (polygons and sprites):
  - class 1 -> drawn fully opaque (fixes the ghost candles);
  - class 2 -> one draw, plain texture, per-mode blend (flames/glows);
  - class 3 -> two draws: opaque-mask pass (opaque state) then STP-mask
    pass (per-mode blend), disjoint per pixel.
- `add_triangle`/`add_sprite` now take an explicit alpha: the PS1 flat
  factor 0.5 (mode 0) / 0.25 (mode 3) / 1.0 (modes 1-2), which MODULATE
  multiplies with the mask alpha.
- Blend table unified on `SRC_ALPHA` (works for textured masks and for
  untextured prims alike): mode 0 = SRC_ALPHA/ONE_MINUS_SRC_ALPHA,
  1 = SRC_ALPHA/ONE (B+F), 2 = REVERSE_SUBTRACT SRC_ALPHA/ONE (B-F),
  3 = SRC_ALPHA/ONE with alpha 0.25.

Test target: candles opaque, flames (all-STP) still blended, map dim still
darkening, menu brightness vs the software build, no cutout boxes.

## Follow-up (2026-12-18)

Hardware reports after the STP/mask implementation and later color/palette
fixes: the **MP-recovery animation/outline is fixed** (user confirmed it was
the same candle/STP work). **Main menu/title darkness** was later resolved by
the PS1 texture-modulation 2x gain fix (stable `76f9833cd41e`; see
`docs/C3D_COLOR_MODULATION_RESEARCH.md`). Still open from this family: red door glow (see docs/CURRENT_STATE.md).
Missing white effect primitives were fixed by line rasterization +
constant-axis half-texel UV bias (stable `7a3a3d787dd8`, see
`docs/C3D_WHITE_EFFECTS_RESEARCH.md`). Blue-flame wall-candle jitter was
fixed by the narrow flipped-frame pivot correction in patch `0075`
(`docs/CANDLE_JITTER_RESEARCH.md`, stable `57a4fb97415e`; narrowed in
`BlueFlameFix` to avoid regressing other flip frames).

## Resolved field report (2026-12-18): Alucard black square behind HUD

While walking as Alucard, a black square appeared behind the HUD; it only
showed while walking (not present for Richter or Maria, and it disappeared
when jumping). The wolf-transformation HUD duplicate (wolf form only) appeared
in the same top-left area. Both come from the Alucard/wolf afterimage `DR_ENV`
which sets an offscreen `(512,448) 64x64` draw area with `isbg=1`; the C3D
backend treated that temporary draw area as the screen viewport. The same bug
also made the warg-death offscreen draw area (`y=256`) render as a giant warg.
Fixed renderer-only by rejecting primitives whose temporary draw area is
vertically disjoint from the frame's base draw area; hardware-confirmed for
walking Alucard and warg death and promoted to stable `e438b6565321`. Details:
`docs/C3D_OFFSCREEN_DRAW_AREA_RESEARCH.md`.
