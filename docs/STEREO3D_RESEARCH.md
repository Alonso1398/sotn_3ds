# Stereoscopic 3D

Status: **first implementation** (`dist/SOTN3DSGPU3D1.3dsx`), on hardware test
pending. Design decided 2026-11-22.

## The problem, and why "per-layer" is the right model

SOTN is a 2D game: every sprite and tile is drawn as a flat quad at screen
coordinates. There is no per-object depth available at draw time - the GTE
already projected everything to screen space, so by the time a primitive
reaches the renderer its Z is gone.

But the game *does* have a complete depth ordering: it builds a flat
**0x200-entry ordering table** (`g_CurrentOT`) and every primitive is linked
into a slot by its `zPriority` (`AddPrim(&ot[i + order], prim)`), tile layers
via `BgLayer.order`, entities via `entity->zPriority`, HUD and overlays at
their own priorities. `DrawOTag(g_CurrentOT)` then walks the table in order.

**So the OT slot index is a per-primitive depth, already computed, for free.**

## How it is captured

`tools/psyz/psyz/src/psyz/libgpu.c`, `GPU_Enqueue` (the 32-bit fast path that
dispatches immediately on 3DS): while walking the OT chain, when the walked
address lands inside `[ot_base, ot_base + 0x200)` it is an OT **entry**, so the
slot is `env - ot_base`. Primitives chained to that entry keep the last slot
seen. The slot is published in `int g_psyz_ot_slot`, which
`port/3ds/source/c3d_rasterizer.c` reads at the top of `C3D_PushPrim` and
normalises into `cur_depth = slot * 2/511 - 1` (lower slot = drawn first =
farther back = -1). `add_vertex` stores it in the vertex's unused `z`.

Cost: one pointer comparison per OT entry, one float per vertex. No extra
state, no game hooks, no per-primitive bookkeeping.

## How it is rendered

`port/3ds/source/vshader.v.pica` now shifts the vertex along the axis the
framebuffer maps the screen x to, scaled by its depth:

```
mul r0, u_stereo.xyyy, inpos.zzzz
add outpos.xy, inpos.xy, r0.xy
```

`u_stereo` is a per-eye clip-space vector, so the same code handles both
orientations: the framebuffer is portrait, and screen x maps to **-y**, so the
portrait case puts the parallax in `u_stereo.y` with the opposite sign.

`Sotn3dsGpuPresent` runs the scene pass (`draw_top_scene`) once for
`GFX_LEFT` and, when the slider is up, again for `GFX_RIGHT` with the opposite
vector. The vertex buffer is built **once**: the second eye is the same
geometry with a different uniform, so the extra cost is GPU draw calls only
(no second CPU vertex build, no second decode/upload).

- `gfxSet3D(true)` at boot (`game_main.c`), because the right-eye render
  target only exists if 3D mode was on when citro3d created it.
- Slider (`osGet3DSliderState()`) `> 0.02` runs the second pass; at 0 the
  frame is exactly what it was before this feature (single pass, no cost).
- `STEREO_MAX_PX 5.0f` = parallax of the extreme planes at slider 1.0.
- Depth sign: `depth < 0` (farther) shifts with the eye, `> 0` against it,
  which places tile backgrounds **behind** the screen and the play plane on
  it.

## The pseudo-3D rooms and 3D models come out right for free

The rooms that "combine 2D sprites in a 3D environment" are, on the PS1,
`GT3`/`GT4` primitives whose vertices the GTE scaled/rotated: Olrox's big
room, the Castle Keep, and the parallaxing clouds in the Royal Chapel and the
Keep. Alucard's mist and the Sword familiar are the same thing - real 3D
models rendered as projected quads.

All of them are ordinary primitives in the OT, so they get their `zPriority`
as depth like everything else, and the scaling/rotation the game already
applied is untouched. Nothing special-cases them, and that is the point:
**we read the game's own depth ordering instead of inventing one**, so the
parallax follows the retail composition (a scaled backdrop that the game
pushes far back is a backdrop on the 3DS too).

Detected (`code & 0x20` = 3D polygon) only for tracing, not for behaviour.

## What to watch in the hardware test

1. **Slider at 0 must be indistinguishable** from the current stable build
   (single pass; if it is not, the uniform is being applied on the 2D path).
2. **Depth ordering** in the Entrance and Marble Gallery: backgrounds behind,
   the play plane on the screen. If it looks inverted (backgrounds popping
   out), flip both signs in `Sotn3dsGpuPresent`.
3. **HUD**: it is drawn in high OT slots, so it will currently sit at
   near-plane parallax and may pop. Pinning it needs the HUD passes
   identified (they are the prims drawn after the scene in `RenderPrimitives`
   / the `D_8003C0EC` HUD path) and forced to depth 0.
4. **The pseudo-3D rooms**: Olrox's big room, Castle Keep, chapel clouds.
   Expect them to keep their own composition; report anything that fights.
5. **Cost**: FPS with slider up vs down (the bottom screen shows it).
   `bud_stereo` counts second-pass frames. Decide 60 vs 30 with these numbers,
   not before.

## Next steps

- Pin the HUD/UI to depth 0.
- Per-eye cost measurement; if the second pass cannot hold ~50 fps, consider
  shrinking `STEREO_MAX_PX` before dropping the framerate.
- Possibly give `GT3`/`GT4` prims a depth from their own projected geometry
  (needs the Z the GTE dropped - not available; the OT slot stays the model).

## Hardware test 1: both screens black (fixed in 3D2)

`SOTN3DSGPU3D1.3dsx` rendered **both screens black** in menus and gameplay
while the game ran (audio kept playing). Both screens use the same vertex
shader, which is the tell: the failure was in the shader's uniform, not in the
scene logic.

Cause: `u_stereo` was located by name and, when the lookup failed, nothing ever
wrote it. **An unwritten float uniform register reads as garbage/NaN**, and
`NaN * depth` poisons every output position - so every draw (scene *and*
the bottom-screen map, which sets z = 0 and also multiplies) was discarded.

Fixes in 3D2:

1. the index falls back to picasso's generated `VSH_FVEC_u_stereo` (it is the
   only float uniform, so index 0 is authoritative);
2. the uniform is explicitly zeroed for the bottom pass (and at every scene
   pass), so a stale eye vector can never leak;
3. the shader keeps the original `mov outpos, inpos` and adds the parallax
   afterwards, so a zero uniform is bit-identical to the pre-3D shader;
4. corrected the portrait sign (screen x maps to -y);
5. `GPU stereo uniform idx=` is written to `sdmc:/3ds/SOTN3DS/trace.log` at init,
   so the next report shows whether the name lookup works (-1 = it does not,
   and the fallback index is in use).

## Hardware test 2: garbled geometry (fixed in 3D3)

`SOTN3DSGPU3D2.3dsx` rendered *something* but every tile was split along its
diagonal with one triangle stretched away, the player/HUD were missing, and on
the bottom screen the map was fine while the marker and FPS digits were
garbled (they are the white-texture draws that come after the map).

Diagnosis from the photo: that pattern is an **undefined read**, not a depth
problem. The "conservative" shader I wrote in 3D2 read an **output register**:

```
mov outpos, inpos
add outpos.xy, outpos.xy, r0.xy   ; outpos is WRITE-ONLY on the PICA200
```

picasso assembles it without complaint, and the hardware then produces
garbage for part of the vertices (a stale/undefined source), which is exactly
the half-triangle stretching seen on both screens. The 3D2 black screen had
been the NaN uniform; the garbling was introduced by this shader edit.

Rule for this renderer's shader: **every source operand must be an input, a
uniform or a temp - never an output register**. The working form is

```
mul r0, u_stereo.xyyy, inpos.zzzz
add outpos.xy, inpos.xy, r0.xy
mov outpos.zw, inpos.zw
```

## Hardware test 3: black again (fixed in 3D4) - the second output-register rule

`SOTN3DSGPU3D3.3dsx` was black on both screens again, with the shader
corrected to write `outpos.xy` and `outpos.zw` in two instructions and never
read the output. Comparing the three shaders that have been on hardware:

| shader shape | result |
|---|---|
| `add outpos.xy, inpos.xy, r0.xy` + `mov outpos.zw, inpos.zw` (partial writes) | **black** |
| `mov outpos, inpos` + `add outpos.xy, outpos.xy, r0.xy` (full write, but reads the output) | renders, **garbled** half-triangles |
| `mov outpos, r1` alone (full write from a temp) | correct (3D4) |

So the PICA200 vertex shader needs **both**:

1. output registers are **write-only** - never use `outpos` as a source, and
2. an output register must be written **whole, in a single instruction** -
   masking the write across two instructions (`outpos.xy` then `outpos.zw`)
   leaves the output undefined, and every vertex is clipped away (black).

The working form computes into temps and ends with one `mov`:

```
mul r0, u_stereo, inpos.zzzz   ; .zw of the uniform are 0, so z/w survive
add r1, inpos, r0
mov outpos, r1
```

Gotchas hit on the way, worth remembering:

- `xy00` is **not** a valid swizzle for picasso (constants in swizzles are
  limited); relying on the uniform's own zero `.zw` avoids needing it.
- **A picasso failure does not fail the build**: `vshader_shbin.h` stays at
  the previous version and the binary silently ships the old shader. Always
  regenerate the header with `set -e` and verify the shader bytes are in the
  ELF's `.rodata` before flashing (done for 3D4: found at +0x23c).

## Hardware test 4: 3D visible; missing sprites/HUD + black wall tiles; depth inverted

`SOTN3DSGPU3D4.3dsx`: background tiles and background elements render, the
bottom screen is perfect, the menu is fine - but in gameplay the wall tiles are
black squares, enemies/player sprites and the HUD are absent, and the depth
reads inverted (backgrounds feel in front). Both with 3D on *and* off.

3D5 changes:

1. **Depth narrowed to |z| <= 0.5** (was up to +/-1.0). z outside [-w, w] is
   clipped, and a clipped prim is simply gone - that is the shape of "some
   prims never appear". The parallax vector is doubled to compensate.
2. **`g_psyz_ot_slot` clamped to 0..511** in the walk, so a walk whose base is
   not the OT array (DrawOTag on a DR_ENV, sub-ranges, DrawPrim) can never hand
   out a wild depth.
3. **Sign flipped**: far prims (low slots) now land *behind* the screen, per
   the hardware report.
4. `GPU ot last_slot=` traced once to `sdmc:/3ds/SOTN3DS/trace.log`.

Note that the report says the bugs appear with 3D **off** too, in which case
the shader is a pure pass-through (zero uniform) and the remaining differences
are only the vertex z and `gfxSet3D(true)` + the extra render target. A
bisect build without 3D mode exists for that: `dist/SOTN3DSGPU3D5No3DMode.3dsx`.

## Hardware test 5: the vertex z is what breaks rendering (depth must not ride in z)

Bisect builds, everything else identical:

| build | vertex z | shader | result |
|---|---|---|---|
| **6A** | forced 0 | stereo (reads depth, no effect at 0) | **fine** |
| **6B** | real depth | original pass-through | **broken** (walls black, no sprites/HUD) |

6A also proves the shader and the present refactor are innocent: with the
uniform path fully active the image is correct. So any non-zero vertex z
corrupts rendering on this GPU even with depth testing disabled and z inside
[-0.5, 0.5] - which points at the PICA clip/normalised-depth convention
(PICA is Direct3D-like, z in [0, w]) clipping one half of the range.

Two builds went out to settle it and to have a shader-free fallback ready:

- `dist/SOTN3DSGPU3D7-PositiveZ.3dsx` - depth mapped to [0, 0.5] only.
  If this is correct, one half of the range is unrenderable and the sign is
  carried by the parallax vector, so the fix is just that mapping.
- `dist/SOTN3DSGPU3D8-CpuParallax.3dsx` - **no depth in the vertex data at
  all**: the right eye is a second vertex buffer (`vertices_r`), written in
  `add_vertex` with the opposite shift, and the shader is back to the original
  pass-through. The slider is sampled in `C3D_FrameReset` (before the frame is
  recorded, since both eyes are built then). Cost: one extra 2.6 MB buffer and
  a second vertex write per primitive, no GPU change.

D8 is the safe candidate: it cannot be affected by any of the PICA shader or
z quirks above.

## Hardware test 6: right eye tearing while moving (fixed in 3D9)

`SOTN3DSGPU3D8-CpuParallax.3dsx` was correct with 3D off and correct standing
still with 3D on, but the right eye tore and flashed colours as soon as the
player moved (photo `dumps/photo_2026-11-22_21-12-23.jpg`: horizontal
streaking, colour garbage).

That is the classic **buffer race**: `vertices[]` is double-buffered precisely
because `C3D_FRAME_NONBLOCK` lets the GPU draw frame N-1 while the CPU builds
frame N, but the right-eye buffer was a single array, so the CPU overwrote the
geometry the GPU was still reading. Only the right eye was affected because
the left one uses the established double buffer.

3D9:

- `vertices_r[2]` / `vbuf_r[2]`, indexed by `gpu_frame & 1`, allocated at
  init; if the allocation fails stereo is disabled with a message rather than
  rendering garbage (`have_right`);
- parallax restored: the CPU path was giving half the earlier strength
  (`STEREO_MAX_PX` at the extreme plane). The factor is 4x now - 2.0 per
  framebuffer width (clip space) divided by 0.5 (depth spans +/-0.5) - so a
  depth of +/-0.5 moves +/-`STEREO_MAX_PX` screen pixels, matching the earlier
  uniform version.

Note for future work: 3D7 (`z` in [0, 0.5]) was "differently broken", which
confirms that the vertex z is unusable as a data channel on this GPU and the
CPU path is the way to go.

## Hardware test 7: right eye still glitched - the copy was in the wrong place

3D9 (double-buffered right eye) looked the same as 3D8, so the race was not the
(only) cause. The real bug was in `add_vertex`: the right-eye copy was placed
*before* the u/v and colour fields were written, i.e. `*r = *out` copied a
half-filled vertex. The right eye therefore got stale texture coordinates and
colours - which is exactly what the photo shows (wrong colours flashing,
diagonal garbage), while the left eye was perfect.

3D10 moves the copy to the end of `add_vertex`, after every field is written
(both the double buffering from 3D9 and the full-strength parallax stay).

Lesson for this renderer: `GpuVertex` is filled field by field, so any code
that duplicates a vertex has to run at the very end of `add_vertex`, not in the
middle - and `cmds[]` bookkeeping at the end must still run only once.

## Working stereoscopic 3D (2026-11-22)

Final design, on hardware:

- depth per primitive = **ordering table slot** (psyz patch 0014), which
  covers tile layers, entities and the retail's own pseudo-3D prims (the big
  room in Olrox's Quarters, Castle Keep, the Royal Chapel/Keep clouds,
  Alucard's mist, the Sword familiar) with the composition the game itself
  authored;
- **parallax on the CPU**: the right eye is a second, double-buffered vertex
  buffer (`vertices_r[2]`) shifted by each primitive's depth; the shader is the
  original pass-through;
- **3D slider driven**, sampled in `C3D_FrameReset` (both eyes are built while
  the frame is recorded): 0 = single pass, no cost, bit-identical to before;
  otherwise a second pass draws `GFX_RIGHT`;
- `STEREO_MAX_PX 5.0f` = screen pixels of parallax at the extreme plane,
  slider-scaled;
- **HUD/UI at one fixed front-most plane**: OT slots >= `0x1E0` get depth
  `+0.5` (`SOTN3DS_HUD_SLOT_MIN` / `SOTN3DS_HUD_DEPTH`). `DrawHud()` creates its
  primitives at priority `0x1EE`-`0x1F0` (`src/dra/5F60C.c`) against 0x10-0xC0
  for gameplay, and the map screen/menus/dim overlays share the band.
  Pinning the HUD to the *screen plane* (depth 0) was tried first and rejected
  on hardware: sharing the scene's middle plane made the HUD visually squash
  every element that popped forward. In front, the separation is unambiguous
  (the 3DS convention), and one fixed value keeps the whole HUD on a single
  plane instead of the slightly different slot-derived depths it had before.

Measured on hardware: **60 fps with the slider up**, same as with it down. The
occasional slowdowns also happen with 3D off and predate this work, so they are
unrelated (see the open items).

### The five GPU lessons this feature cost (do not relearn them)

1. **Unwritten float uniforms read as NaN** - a shader that reads a uniform
   nobody writes poisons every vertex (both screens black).
2. **Output registers are write-only**: `add outpos.xy, outpos.xy, r0.xy`
   assembles fine and produces garbage vertices.
3. **An output register must be written whole in one instruction**: masked
   writes (`outpos.xy` then `outpos.zw`) leave it undefined and every vertex is
   clipped (black).
4. **The vertex `z` is not a data channel on this GPU**: a non-zero `z`
   breaks rendering even with depth testing disabled and `z` inside
   [-0.5, 0.5]; PICA's depth/clip convention is Direct3D-like. Depth rides on
   the CPU instead.
5. **Anything the GPU reads must be double buffered** under
   `C3D_FRAME_NONBLOCK`, and a duplicated vertex must be copied at the *end*
   of `add_vertex`, after every field is written (copying early shipped stale
   UVs and colours - the colour-flashing right eye).

Process lessons: a **picasso failure does not fail the build** (the stale
`vshader_shbin.h` silently ships the old shader - always regenerate with
`set -e` and verify the bytes landed in `.rodata`), and this session lost the
CPU-parallax implementation once by restoring a backup over the working tree
after committing - check `git diff` against the built binary, not just the
build result.

## Stereo 3D - future work (parked)

Parked by decision 2026-11-22, to resume after other features. In rough value
order, all CPU-side and effectively free:

1. **Per-frame depth normalisation**: today depth = slot / 511 *absolute*, so a
   room whose layers span a narrow slot range only uses a fraction of the depth
   budget and feels flat, while a wide room feels deep. Track the min/max slot
   used in a frame and remap that range onto the full budget (one frame of lag,
   invisible). This is the single biggest fidelity win left.
2. **Entity bias**: sprites inherit their `zPriority`, which can sit close to
   the background layer's slot, making platforms/enemies look coplanar with the
   background. A small constant nudge toward the viewer fixes it.
3. **Non-linear depth curve**: compress the background end, expand the mid
   range where most gameplay action is.
4. **Per-room tuning table**: explicit depth per (stage, priority band) so
   specific rooms (Olrox's big room, Castle Keep, Royal Chapel clouds) can be
   art-directed instead of accepting the global mapping.
5. **Layer vs entity vs foreground as separate scales**: e.g. foreground
   layers always strictly in front, regardless of slot collisions.

Not possible: per-vertex depth for the pseudo-3D prims (the GTE discarded Z
before the port sees the vertices), and any depth from sprite scale - both
would need the retail's transform pipeline.

## Resolved field report (2026-12-18): Olrox's Quarters big room black

In regular Olrox's Quarters (NO2), the big room with the rendered 3D
background (likely the largest room in the area; tested with Maria) rendered
completely black on the 3DS; enabling stereo 3D revealed only a small strip
to the right, as if a large black square covered the scene. Fixed by the
renderer-only OffscreenClip change (temporary offscreen PS1 draw areas were
being mapped as the screen viewport); user hardware-tested the big room on
stable `e438b6565321` and it now renders. See
`docs/C3D_OFFSCREEN_DRAW_AREA_RESEARCH.md`.
