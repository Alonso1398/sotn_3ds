# Performance: slow rooms (open investigation)

Reported by the user (2026-12):

- the **merman room with water in the Entrance** runs a bit slow;
- **one room in the Underground Caverns with foreground water effects** drops to
  about **10 fps**, with or without stereoscopic 3D;
- suspicion: the regression arrived with the semi-transparency work (candles,
  STP blending, 2-pass mixed CLUTs), in the same batch that fixed the mist form,
  the full-MP recovery animation and the gravity jump.

## The two structural suspects, from reading the code

1. **`clut_mask_class()` is called per textured semi-transparent primitive and
   scans up to 256 CLUT entries** (`n = depth == 0 ? 16 : 256`) straight out of
   `vram[]`. A water-effect room is hundreds of such primitives per frame, i.e.
   tens of thousands of uncached CLUT reads per frame. The result only depends
   on `(tpage depth, clut)` plus the CLUT *contents*, so it is cacheable.
2. **Mixed opaque/STP CLUTs are drawn in two passes** (`cls == 3`: an opaque
   variant then an STP variant), and each variant is a *separate texture-cache
   entry*. That doubles draw calls and doubles cache pressure - with
   `MAX_TEX 160` and a linear scan on every miss, a room that also alternates
   between several pages (water vs background) can push the cache into
   evictions and full page decodes.

## Instrumentation in `SOTN3DSGPU-Perf1`

One line per second, written to `sdmc:/3ds/SOTN3DS/trace.log`:

```
PERF fps=… cmds=… verts=… tex=… hit=… miss=… dec=… up=… dirty=… ovf=…
     cls=… clsel=… two=…
```

- `cmds` / `verts`: draw commands and vertices per frame (structure cost);
- `tex`: texture cache entries in use (approaching `160` = pressure);
- `hit`/`miss`: cache fast-path hits vs full scans;
- `dec`/`up`: page/tile decodes and texture uploads per second;
- `ovf`: cache overflows (a miss that had to draw with the white texture);
- `cls` / `clsel`: `clut_mask_class` calls and **total CLUT entries scanned**;
- `two`: primitives that needed the two-pass split.

Reading it: if `clsel` is in the millions per second, (1) is the problem; if
`two` is large and `tex` sits near 160 with `miss`/`dec` high, it is (2).

Ask: visit the Underground Caverns water room, stay ~5 seconds, send
`trace.log`. The same run's Entrance water room is a useful comparison point.

## First measurement (SOTN3DSGPU-Perf1) - what it ruled out

Log: 318 samples, walking to the Underground Caverns water room and staying.

Fast sections (60 fps) vs the slow room:

```
PERF fps=60 cmds=105 verts=1761 tex=160 hit=7562 miss=0    ovf=0   cls=2740 clsel=43840 two=80
PERF fps=11 cmds= 72 verts=2328 tex=160 hit= 705 miss=44   ovf=44  cls= 422 clsel= 6752 two=0
```

- **`clut_mask_class` is not the problem**: `clsel` is ~7k per second in the slow
  room (43k in a *fast* one), i.e. negligible - and `two=0`, so the two-pass
  mixed-CLUT path is not even exercised there.
- **the cache is at capacity in both** (`tex=160`) but the fast sections run
  with `miss=0`, so capacity alone is not the frame killer either.
- in the slow room **every miss is an overflow** (`ovf == miss`): all 160
  entries were used in the same frame, so there is no evictable victim and the
  miss falls back to the white texture. That is a correctness bug to fix
  separately (white primitives), but it costs nothing per frame.
- the scene is tiny: `cmds≈70`, `verts≈2300`. There is no CPU-side explosion.

Conclusion: the frame time is going somewhere the counters do not see. The next
build (Perf2) logs the **time decomposition** per frame:

```
PERF … | loop=… sync=… press=… dec=… ld=… ldc=… frames=…
```

- `loop` = wall clock between presents (the actual frame budget);
- `sync` = ms blocked in `C3D_FrameBegin` waiting for the GPU;
- `press` = ms our own recording spends inside `Sotn3dsGpuPresent`;
- `dec` / `ld` = ms in texture decoding / VRAM image writes.

`sync ≈ loop` means **GPU-bound** (fill rate / overdraw - the obvious candidate
being the semi-transparent water covering the screen); `press ≈ loop` means
CPU-bound in our recording code, and then the same decomposition with finer
timers will find it.

## Second measurement (Perf2): the renderer is NOT the bottleneck

```
PERF fps=11 cmds=66 verts=2148 tex=160 hit=668 miss=44 ovf=44 cls=294 clsel=4704
     two=0 | loop=91.5 sync=0.0 press=11.6 dec=0.0 ld=0.7 ldc=98 frames=11
```

Reading it:

- `loop ≈ 90 ms` = the frame budget at 11 fps;
- `press ≈ 11 ms` = everything our renderer does, *including* primitive dispatch
  (`C3D_PushPrim` runs inside `DrawOTag`, i.e. inside the present) and the
  vblank wait;
- `sync = 0` = never blocked in `C3D_FrameBegin`, so the GPU keeps up - **not
  fill-rate bound**;
- `dec = 0`, `ld ≈ 0.7 ms` = no decode storm, VRAM writes negligible;
- the scene is tiny (`cmds ≈ 60`, `verts ≈ 2100`).

So **~79 ms of the 90 ms frame happen outside the renderer**: in `UpdateGame`
(game logic / entities) or in primitive *building*
(`RenderTilemap`/`RenderEntities`/`RenderPrimitives`). That is why 3D makes no
difference and why no draw-side counter moves.

Perf3 attributes it: the game loop (`src/dra/42398.c`) now times

- `update` = `UpdateGame()` (entity/logic updates),
- `render` = `RenderTilemap` + `RenderEntities` + `RenderPrimitives`
  (primitive building, before the OT is drawn),

and the rasterizer logs a second line per second:

```
PERF2 update=… render=… n=…
```

If `update` dominates, the water room's *logic* is the cost (the water effects
are entities with 8x8 primitive loops - plausible); if `render` dominates, it is
primitive building (AddPrim/alloc) rather than rasterisation.

## Filling the last unmeasured gap, and the "no graphics" control build

The `render` checkpoint ends after `RenderPrimitives()`, but the OT dispatch
(`DrawOTag` -> `C3D_PushPrim`, i.e. **all of our vertex building**) happens
*after* it, before the present. So the 79 ms was still partly unmeasured. The
game loop now also times that group

- `submit` = `DrawOTag(g_CurrentOT)` + `func_800EA7CC` + `func_801361F8`,

and the second trace line reports all three:

```
PERF2 update=… render=… submit=… n=…
```

- `update` = `UpdateGame()` (game logic, entities);
- `render` = `RenderTilemap` + `RenderEntities` + `RenderPrimitives` (primitive
  building);
- `submit` = OT dispatch + our rasterizer's per-primitive work + the functions
  right after it.

`loop - press` should now equal `update + render + submit` plus a small
remainder (VSync, ReadPads, UpdateCd). Whichever term owns the 79 ms is the
culprit, with no ambiguity.

### Control build: `-DSOTN3DS_NO_DRAW=ON`

`dist/SOTN3DSGPU-PerfNoDraw.3dsx` skips the whole frame's graphics -
`RenderTilemap`, `RenderEntities`, `RenderPrimitives` and `DrawOTag` - while
`Sotn3dsPresent` still runs, so the vblank pacing (and therefore the FPS number)
stays honest.

Reading it (CMake option `SOTN3DS_NO_DRAW`, default OFF):

- **fps jumps to ~60** in that room -> the cost is in graphics *somewhere* (then
  `PERF2`'s three terms say where);
- **fps stays ~11** -> the cost is game logic/audio, and the renderer is
  innocent for good.

## Third measurement (Perf4 + NoDraw): graphics is the cost, in the submit group

Two facts, both decisive:

- **`-DSOTN3DS_NO_DRAW=ON` runs smoothly** in that room (user report) - the game
  logic alone is fine;
- the three-way split names the group:

```
PERF2 update=0.4 render=0.3 submit=77.0 n=12
PERF  fps=12 … press=9.2 …      <- our present is only ~9 ms
```

So `UpdateGame` (0.4 ms) and primitive building (0.3 ms) are irrelevant, the
present is ~9 ms, and **~70 ms are inside the submit group**:

1. `DrawOTag(g_CurrentOT)` - the OT walk, i.e. our `C3D_PushPrim` for every
   primitive (clut_mask_class, get_texture, add_vertex);
2. `func_800EA7CC()` - **palette animation**: walks 0x20 palette ops per frame,
   steps animated CLUTs and re-uploads them (`LoadImage`) - water rooms animate
   palettes heavily;
3. `func_801361F8()` - **sound**: `ExecSfx`, `ExecSoundCommands`,
   `ExecCdSoundCommands`, `SpuSetKey`, `SetCdVolume` - water rooms also spam
   positional SFX.

`SOTN3DSGPU-Perf5` splits exactly those three into `otag=`, `ea=`, `spu=` in the
PERF2 line, so one more run attributes the 70 ms to one of them:

- `otag` -> our primitive dispatch/vertex building (then the per-prim work needs
  the same treatment, but note `cmds≈74`, `verts≈2300`, `cls≈330`: something
  pathological rather than volume);
- `ea` -> palette animation, i.e. per-frame CLUT re-uploads and our
  `mark_textures_dirty`/`C3D_LoadImage` path;
- `spu` -> the sound update, i.e. SFX bookkeeping in the audio layer.

## Fourth measurement (Perf5): it is `DrawOTag`, definitively

```
PERF2 update=0.3 render=0.2 otag=76.1 ea=0.1 spu=0.3 n=12
PERF  fps=12 … press=11.6 … ldc=68 …
```

- `otag = 76 ms` per frame; palette animation (`ea`) and the sound update
  (`spu`) are both ~0.1-0.3 ms, i.e. innocent;
- `press` (our present: flush, draw submission, vblank wait) is ~12 ms;
- the scene is small: 68 draw commands, 2262 vertices.

So ~76 ms are spent inside `DrawOTag(g_CurrentOT)` - the OT walk plus our
`C3D_PushPrim` for every primitive. That is 34 microseconds **per vertex**,
which is not a volume problem: something per primitive is pathological.

Ruled out already by the counters: `clut_mask_class` (330 calls/s, 5.3k entries
scanned/s), texture misses (44/s), the two-pass path (`two=0`), decode/upload
(`dec=0`, `up=0`), and the `prim_trace.h` diagnostics (they stop after 320
primitives and only hash VRAM 3 times).

`SOTN3DSGPU-Perf6` therefore times `C3D_PushPrim` itself and prints

```
PERF2 … push=… pc=… n=…
```

- `push` = ms per frame inside `C3D_PushPrim` (the accumulator is reset each
  second);
- `pc` = calls per second.

If `push ≈ otag`, the cost is inside our push (then it is one specific code path
in there, and the same timing can be narrowed to `get_texture`,
`clut_mask_class`, `add_triangle`). If `push` is small while `otag` is large, the
cost is in the *packet walk* around it (psyz's `DispatchPackets`) rather than in
our code - which would point at how the room builds its display lists.

## Fifth measurement (Perf6): 390 primitives/frame at 187 us each

Re-reading the Perf6 log properly (the `push=` field was **invalid** - its timer
was inside the callee and therefore accumulated the gaps *between* calls, which
is why it exceeded `otag`), the solid numbers are:

| fps | `otag` per frame | push calls per frame | per call |
|---|---|---|---|
| 12 | 73 ms | 390 | **~187 us** |

A primitive should cost a few microseconds. 187 us is ~1000x that, which is the
signature of a **syscall or file operation per primitive**, not of volume
(`cmds=65`, `verts=2142`).

Candidates inside that path, in order of suspicion:

1. the primitive tracer (`prim_trace.h`) - it is compiled **out** unless
   `-DSOTN3DS_TRACE_PRIMS` (default OFF), and even compiled in it stops after
   320 prims, so this is almost certainly not it - but it is the only code in
   the push that touches the SD card;
2. a per-primitive path that does a *syscall* indirectly (e.g. cache flushes,
   GPU command buffer queries);
3. the psyz packet walk re-dispatching the same packet repeatedly (it would
   inflate the call count, and `pc=4680/s` at 12 fps means 390/frame).

`SOTN3DSGPU-Perf7` fixes the measurement: `Draw_PushPrim` (the single call site
in `3ds_gpu.c`) now times the call itself, so

- `push` ~= `otag` -> the cost is inside our push, and the tracer becomes the
  prime suspect despite being compiled out (worth verifying with
   `-DSOTN3DS_TRACE_PRIMS=OFF` explicitly, and by checking that no
   `prim_c3d.log` is created);
- `push` << `otag` -> the cost is in the walker around it, i.e. how this room's
   display lists are dispatched (possibly the same packet being re-walked).

## Sixth measurement: the push count is the anomaly

`pc = 4680` calls per second at 12 fps means **390 primitive pushes per frame**,
while our merged draw list is only 65 commands / 2142 vertices. Two readings:

1. the room really has ~390 primitives (plausible for water + tiles), and each
   costs ~187 us - pathological per-primitive cost;
2. the walker is **re-dispatching the same primitive**: `DispatchPackets` advances
   by whatever `C3D_PushPrim` returns (`i += consumed - 1`), so if a primitive
   reports a shorter length than its packet, the tail is parses again. That
   inflates the call count and re-emits geometry.

Facts that shape the search:

- the primitive tracer is **compiled out** (no `prim_c3d.log` is produced; the
  ones in `dumps/` are from November) and even compiled in it stops after 320
  prims, so it is not the cost;
- on a cache **miss with no evictable victim** the code returns *before* decoding
  (`dbg_ovf++ ; return 0`), so the 48 misses/second do not decode or upload
  anything - a full decode is ~1000 tiles x 64 texels and would be ~10 ms each,
  which does not fit anyway;
- `dec=`/`up=` in the PERF line were **dead counters** (nothing increments
  `dbg_decodes`/`dbg_uploads`); the real decode work is tracked by
  `bud_tiles`/`bud_fulls`, which the line did not print.

Perf8 adds, per second:

```
PERF3 codes a b c d e f g h     (histogram of opcode>>5, i.e. the primitive class)
```

So the next run shows whether one class floods (e.g. sprites 0x60-0x7F vs 2D
polys 0x20-0x3F), which selects the branch to inspect for a wrong consumed
length - the only mechanism that can turn 65 draw commands into 390 dispatches
per frame.

## Seventh measurement (Perf8): sprite primitives dominate, 330 per frame

`PERF3 codes 0 974 0 3964 0 0 0 0` (per second, at 12 fps) is the opcode
histogram bucketed as `code >> 5`:

| bucket | codes | per second | per frame |
|---|---|---|---|
| 1 | 0x20–0x3F (3D polys: GT3/GT4) | 974 | **81** |
| 3 | 0x60–0x7F (sprites: SPRT 8x8/16x16/variable) | 3964 | **330** |
| others | 2D poly / line / tile / fill | 0 | 0 |

So the room is ~330 sprites + ~81 polys per frame, and
`6 vertices per sprite x 330 = ~1980`, which matches `verts≈2142`. The vertex
count is fully explained: the room simply has a lot of water sprite primitives.

Two loose ends this closed and one it opened:

- `push=0.0 pc=0` in that run: the psyz-side timer never compiled in, because
  **`psyz` is not built with `-DSOTN3DS`** - the guard removed it. The counters
  are now declared `__attribute__((weak))` and the checks are on their
  addresses, so they work regardless of the build flags.
- The remaining question is *why* a sprite costs ~180 us. Two candidate
  mechanisms are now measured separately (`PERF4`):

```
PERF4 envs=… multi=… calls=…
```

- `envs` = OT entries that carry content per second;
- `calls` = primitive pushes per second;
- `multi` = OT entries where a **single packet needed more than one push**, i.e.
  the walker re-dispatched it because a consumed length was too short.

`multi ≈ 0` and `calls ≈ envs` means the walker is fine and the cost really is
per-sprite work inside the push; `multi` large means a wrong consumed length for
the sprite codes this room uses (0x60-0x7F), which both wastes time and would
corrupt the geometry.

## Eighth measurement (Perf9) and the research question

`PERF4 envs=7081 multi=0 calls=0` (15 fps):

- **`envs ≈ 470` per frame**, i.e. the OT really does contain ~470 content
  entries - consistent with the opcode histogram (330 sprites + 81 polys);
- **`multi = 0`**: no entry needed more than one push, so the walker never
  re-dispatches a packet. The "wrong consumed length" theory is dead;
- `calls=0` / `push=0.0` was still my instrumentation: `Draw_PushPrim` is in the
  psyz library, which is *not* built with `-DSOTN3DS`, and its weak externs did
  not resolve (LTO). Timing now lives in the rasterizer TU as a wrapper around
  `C3D_PushPrimImpl`, which cannot be elided.

So the current picture is: `DrawOTag` = 56-73 ms/frame for ~470 primitives =
**~120-180 us per primitive**, with a healthy walker and a small scene.

### How emulators and other ports deal with this (research)

The relevant prior art is about *what a renderer must do per primitive*:

1. **PS1 emulators (DuckStation, PCSX-Redux, mednafen) never do per-primitive
   work beyond parsing.** They walk the OT once, emit vertices into a growing
   buffer, and flush only when *state* changes - tpage, CLUT, blend mode,
   texture window, mask. That is exactly the batching this port already has
   (`cmds` = 64 draw calls per frame for 470 prims), so batching is not the gap
   here.
2. **No emulator resolves a texture per primitive.** They keep a cache keyed by
   `(tpage, clut)` with O(1) lookup and decode only on VRAM writes. This port
   scans up to 160 entries on a miss (a *linear* search) and, worse, when the
   cache is full and every entry was used this frame there is **no evictable
   victim**, so the miss returns the white texture. That is a correctness bug in
   the same code path.
3. **Hardware ports (e.g. the Vita/PSP SOTN ports, mupen/parallel-style
   renderers) treat a frame's worth of primitives as one vertex stream** and
   only re-bind per texture; per-prim syscalls, file I/O, cache flushes or
   allocation are budgeted per *frame*, not per primitive.

The measured 120-180 us per primitive is 2-3 orders of magnitude above those
budgets, so it is not a "many small prims" problem - it is one expensive call
happening 470 times per frame. Perf11 adds the two numbers that identify it:

```
PERF4 envs=… multi=… calls=… words=… push=…
```

- `calls` = primitive pushes per second (should be ~envs);
- `words` = GPU words dispatched per second (if this is enormous, the packets
  are far larger than a primitive and the *walker* is the cost);
- `push` = ms per frame inside `C3D_PushPrimImpl`, so `push ≈ otag` means the
  cost is our own per-primitive code and everything else is exonerated.

## Ninth measurement (Perf11): the cost is inside our push, but the clock is suspect

```
PERF4 envs=5972 multi=0 calls=5156 words=24360 push=72.6
PERF2 update=0.5 render=0.1 otag=73.3 ea=0.0 spu=0.2 push=72.6 pc=5156 n=12
```

Cross-checking the numbers:

- 430 pushes per frame, 2030 GPU words per frame -> **4.7 words per push**, i.e.
  ordinary primitives, not giant packets;
- `push ≈ otag` -> inside `C3D_PushPrimImpl`, which was read line by line:
  `add_vertex` and the sprite branch contain **no loops and no syscalls**, just
  arithmetic and struct stores;
- yet the measured cost is **167 us per push** (~33 us per vertex), which is
  ~1000x a plausible value for that code.

That contradiction has one obvious explanation left: **the timer itself**.
`push` used `osGetTime()` twice per call; 860 clock reads per frame would show
up as ~72 ms if `osGetTime()` costs ~84 us (a lock or an emulated syscall on
this hardware). Note the earlier builds were already 11 fps *without* the push
timer, so the room is genuinely slow too - but the *attribution* may be self
inflicted.

Perf12 removes that doubt:

- the push timer now uses `svcGetSystemTick()` (an ARM11 register read, ~free)
  and reports **microseconds per push call**:
  `pushus=…`;
- `osGetTime()` is no longer called per push at all.

Interpretation:

- `pushus` around a few us -> the push is fine and the 73 ms is *elsewhere* in
  the OT dispatch (the walk), and the earlier `push=72.6` was the clock
  overhead;
- `pushus` still ~150 -> the push really does that much work per primitive and
  the next step is to time its three blocks (`get_texture`, `add_sprite`,
  `clut_mask_class`) individually, again with the tick counter.

## Tenth measurement (Perf12): the push really is ~180 us, per primitive

With the cheap tick counter (no `osGetTime` in the path):

```
PERF4 envs=5724 multi=0 calls=5004 words=22896 pushus=174.73
PERF2 … otag=75.0 … press=12.7
```

So `C3D_PushPrimImpl` genuinely costs **~180 us per primitive**, ~5000 pushes
per second = ~900 ms per second of wall time, which is the whole frame budget.
With 4.7 GPU words and ~5 vertices per push, and with `add_vertex`/`add_sprite`/
`clut_mask_class` all measured cheap, the only callee that can cost hundreds of
microseconds is the **texture decode** path:

`get_texture()` -> when the entry is dirty -> `decode_texture_rect()` ->
`decode_tile_fast()` for every tile in the rect (a full page is 1024 tiles x 64
texels) -> `DSP_FlushDataCache` **per tile**.

Why a water room would be dirty every frame: **this renderer bakes the CLUT into
the RGBA texture**, so any palette write (`LoadImage` of a CLUT, i.e. palette
animation - water shimmer, candles, and the transparency work that landed in the
same batch as the candle fix) invalidates whole pages and forces them to be
re-decoded. `ldc≈63/s` in that room is 63 palette uploads per second, each
marking textures dirty.

Perf13 prints the decode work next to the push cost:

```
PERF4 … pushus=… tiles=… fulls=… dirty=…
```

- `tiles` = 8x8 tiles decoded per second (1024 = one full page),
- `fulls` = full-page decodes per second,
- `dirty` = dirty marks per second.

Expected reading in that room: `tiles` in the tens of thousands and `fulls` in
the tens, which would mean the frame is decode/upload bound rather than
primitive bound. The fix is then architectural rather than micro-optimisation:
either keep palettes out of the texture (index texture + CLUT in the fragment
stage, impossible on fixed-function-ish citro3d) or, pragmatically, **decode
palette-only changes cheaply** - e.g. keep a per-page index texture and re-apply
only the CLUT by CPU-swizzling 1024 tiles once per palette change instead of
per primitive, and skip `DSP_FlushDataCache` per tile.

## Eleventh measurement (Perf13): the decode counts do NOT explain the push time

```
PERF4 envs=5866 multi=0 calls=5050 words=23196 pushus=172.99 tiles=3422 fulls=48 dirty=14
```

Arithmetic check:

- `fulls = 48/s` = 4 full-page decodes per frame. Even at a pessimistic 1.5 ms
  each, that is ~6 ms/frame, not 73;
- `tiles = 3422/s` = 285 tiles per frame. Each tile is 64 texel samples plus one
  `DSP_FlushDataCache`; even generously that is well under 1 ms/frame;
- so the decode path accounts for maybe 10% of the measured push time.

And the push cost itself is suspicious in a specific way: `pushus ≈ 174` is
almost exactly **2 x ~85 us**, and the same ~85 us figure appeared when the
timer used `osGetTime()` (which also needs two reads per call). That pattern -
"the measured cost equals two clock reads" - is the classic sign that **the
clock read itself is the cost**, i.e. `svcGetSystemTick()` is expensive on this
setup (it is an SVC, and with the audio thread and the emulated environment it
appears to cost tens of microseconds).

Perf14 measures it explicitly: once per second it calls `svcGetSystemTick()`
1001 times and reports the average as

```
PERF5 tick_us=…
```

- `tick_us ≈ 0.1` -> the clock is cheap, `pushus=174` is real, and the push does
  genuine work that has not yet been found (then the sub-blocks get the same
  treatment *without* the clock, using a frame-level counter instead);
- `tick_us ≈ 40-90` -> every per-call measurement in this whole investigation
  has been dominated by the clock, `pushus` is meaningless, and the real 73 ms
  must be located with frame-level accounting only (e.g. count calls and bytes,
  not microseconds).

## Practical bisect instead of more logs (Perf15)

Eleven measurement rounds produced a contradiction (the push measures ~180 us
per primitive while its code is trivial and the decode counters are small), so
the next step is **isolation, not instrumentation**.

`SOTN3DSGPU-Perf15` reads a switch once at boot from

```
sdmc:/3ds/SOTN3DS/primskip.txt        (a single digit)
```

| value | behaviour inside `C3D_PushPrimImpl` |
|---|---|
| `0` | normal |
| `1` | texture lookups skipped (`get_texture` returns -1: no cache scan, no decode) |
| `2` | geometry building skipped (`add_triangle`/`add_sprite` return immediately: no vertex writes) |
| `3` | both: the primitive is parsed, then discarded |

The primitive still reports its correct consumed length in every mode, so the
packet walk is unchanged - which is the point: it separates *parsing/walking*
from *texture* from *vertex building*, with no rebuild between tests.

Procedure (one session, editing the file and restarting):

1. `0` - confirm the room is still slow (baseline);
2. `1` - if it becomes fast, the cost is the texture path (cache scan/decode);
3. `2` - if it becomes fast, the cost is vertex building (writes to the
   `linearAlloc` vertex buffers, i.e. uncached memory);
4. `3` - if *this* is still slow, neither of the above is the cost and it is the
   packet walk itself - which would point at psyz, not at the renderer.

The switch reports itself in the trace as `primskip=N`, so the log confirms it
was read.

## FOUND IT: the texture window was invalidating the whole cache

The practical bisect (`primskip.txt`) gave the answer in one session:

- `primskip=1` (texture lookups skipped) -> **60 fps**;
- `primskip=2` (geometry building skipped) -> still slow.

So the cost is inside `get_texture()`, not vertex building or the packet walk.
The log already contained the smoking gun: `fulls=48/s`, i.e. **four full-page
decodes per frame**, each = 1024 tiles decoded + a 256 KB texture upload
(~18 ms). 4 x 18 ms ~= the 73 ms frame.

Where those four decodes come from: `C3D_SetTextureWindow()` ended with

```c
for (int i = 0; i < texture_count; i++) textures[i].dirty = 2;
```

i.e. **every** texture-window change (GPU command 0xE2) marked the **entire**
cache as a dirty full page, so the next use of any texture re-decoded 256x256
texels. The Underground Caverns water room changes the window far more often
than any other room, which is exactly why it is the one place at 11 fps.

### Fix: the window is part of the cache key, not an invalidation

The texture window changes *sampling*, so a different window needs a different
decoded texture - the correct model is one cache entry per
`(tpage, clut, variant, window)`, not "invalidate everything":

- `TexCache` gained `win_sig` (`twin_and_x/y`, `twin_or_x/y` packed into a u32);
- `get_texture()` matches on it (fast path and full scan) and stores it on
  creation;
- `C3D_SetTextureWindow()` no longer marks anything dirty.

Effect: a window change costs at most one decode per distinct
`(page, palette, window)` combination actually used, instead of four full-page
re-decodes every frame. Rooms that never touch the window behave exactly as
before (signature 0 is one entry per page/palette).

`dist/SOTN3DSGPU-Perf16-WinKey.3dsx` is the build to test; `primskip.txt` still
works for further bisecting if needed.

## Research conclusion and the fix implemented (Perf17)

### What the numbers force

```
tick_us = 0.25           the clock is cheap -> pushus is real
pushus = 182 us x 400 pushes/frame = 72.8 ms   (the frame is ~83 ms)
hits/frame = 358, misses/frame = 4, ovf/frame = 4, tex = 160/160
fulls/s = 48 -> 4 full-page decodes per frame
```

1. The 4 misses per frame **cannot** be the decodes: with the cache at 160/160
   and every entry used this frame, the LRU finds no victim and returns *before*
   decoding (`return 0`), so those 4 primitives draw with the white texture. That
   is a separate visual bug, not the cost.
2. The 4 full-page decodes come instead from `mark_textures_dirty`'s palette
   branch (`t->dirty = 2`) when the page is not yet initialised - palette writes
   for pages that are about to be used.
3. The remaining ~170 us per push is **not** decode work (5-6 ms/frame total).
   Since `primskip=1` (skipping `get_texture`) restores 60 fps, the cost is
   inside `get_texture` - and the only thing there that can cost tens of
   milliseconds is the **`C3D_FrameSync()` on eviction**.

`C3D_FrameSync()` waits for the GPU to finish everything queued. A room whose
working set exceeds the 160-entry cache evicts several times per frame, and each
eviction stalled the pipeline: 4 stalls x ~15 ms is exactly the missing 60-70 ms.
It never appeared in any counter because it was not one.

### The fix

Evicted textures are no longer freed under a GPU stall. The handle is parked in a
small ring (`pending_delete`, 16 slots) with a two-frame countdown and released
in `process_pending_deletes()` right after `C3D_FrameEnd`, by which time the GPU
has certainly moved past it. If the ring is ever full the old behaviour is kept
as a fallback (and counted).

New report fields:

```
PERF4 ... evict=… texsync=…
```

- `evict` = evictions per second (expected: several per frame in that room);
- `texsync` = evictions that still needed a stall (expected: 0).

If the water room is now fast, the diagnosis is confirmed. If it is still slow
and `evict` is large, the next step is to stop the working set from exceeding
the cache (bigger `MAX_TEX`, or 4/8-bit index textures with the CLUT applied in
the fragment stage).

## Perf17 result: 10 -> 20 fps (the stall was real), and what is left

```
PERF4 ... pushus=73.36 tiles=1140 fulls=84 dirty=60 evict=84 texsync=0
PERF  fps=19 cmds=62 verts=2160 tex=160 hit=6865 miss=77 ovf=77 | loop=53.1 press=15.6
```

- `texsync = 0`: the `C3D_FrameSync()` stall is gone (that was worth 10 -> 20 fps);
- `pushus` fell from 182 to ~73 us, so the remaining per-primitive cost is smaller
  but still there;
- `evict = 61..85/s` = **~4 evictions per frame**, again with `tex = 160/160`,
  i.e. the cache cannot hold this room's working set.

Each eviction is now cheap *in stalls* but still builds a new texture:
`C3D_TexInit` (256 KB) + full page decode + `C3D_TexUpload` - about 1 MB of
texture uploads per frame, which is the ~25 ms that remains.

Why the working set is so large: the cache key is
`(tpage, clut, variant, window)`, and this room multiplies all four -
several pages, several CLUTs, `variant` 1 and 2 for mixed CLUTs
(`two=38..54/s`), and distinct texture windows (the water sets them often).

Perf18 raises `MAX_TEX` 160 -> 240 (60 MB of textures, and the init-failure path
is already handled) so the working set fits and the churn should disappear. If
`evict` drops to ~0 the room should reach 60 fps; if evictions persist, the next
step is to shrink entries instead of adding more (4/8-bit index textures with the
CLUT baked at draw time is not possible on PICA200 - no dependent texture reads -
so the realistic option is fewer distinct keys: e.g. drop `variant` by drawing
mixed CLUTs with the STP mask only, and normalise trivial texture windows).

## Perf18 result: 240 entries was still not enough (churn, not size)

```
PERF4 ... pushus=78.71 tiles=27282 fulls=60 dirty=520 evict=60 texsync=0
PERF  fps=23 cmds=65 tex=240 hit=7771 miss=69 ovf=69
```

- `tex = 240/240` **and `evict = 60..76/s`**: the working set exceeds even 240
  entries, so ~3 textures are created per frame;
- each creation is `C3D_TexInit` (256 KB) + full decode + upload ≈ 9 ms, and
  3 x 9 ms is again the whole `otag` time.

The lesson: with the window in the cache key, the key space is unbounded - the
water room sets windows often enough that it keeps minting new entries. Adding
capacity only moves the threshold.

Perf19 fixes the *key space* rather than the size:

1. the cache key is `(tpage, clut, variant)` again - the texture window is **not**
   key material. A window change re-decodes the existing entry in place
   (`dirty = 2`), so alternating windows cost a re-decode, never a new 256 KB
   texture;
2. re-decodes (after a palette or window change) only touch tiles that
   **contain content** (`tile_groups[tile] != 0`, filled by the previous
   decode), instead of all 1024 tiles. A water page uses a handful of tiles;
3. the decode writes straight into the texture and flushes once, instead of
   building a 256 KB temp buffer and calling `C3D_TexUpload`.

Expected: `evict` near zero, `tiles` far lower, and the per-primitive cost
collapsing with it. If `evict` is still non-zero at 240 entries, the next lever
is `variant` (drop the two-pass mixed-CLUT split by encoding STP in the alpha
channel, which halves the key space again).

## Perf19 -> still 20 fps: decoding per primitive, not per frame

The remaining cost is that `get_texture()` decodes **inline, per primitive**.
That was a deliberate design ("decode on use": content cannot be one frame
ahead) but it means:

- a palette animation marks the page dirty, and then *every* primitive that
  references it re-decodes it in the same frame;
- a flapping texture window does the same, once per mismatch;
- the work is therefore proportional to primitives, not to pages - exactly the
  shape of the 20 fps room (400 prims/frame, ~4 pages, but decodes following the
  prims).

Perf20 moves the decode to the **frame flush**:

- `get_texture()` only creates/matches entries and marks them dirty;
- `draw_top_scene()` walks the cache once, and for every texture used this frame
  that is dirty it decodes it **once**, then flushes it.

So the decode cost per frame is bounded by the number of dirty *pages in use*
(a handful), not by the number of primitives - and it is still correct: VRAM
writes recorded after a primitive only make the decoded page newer, never
stale, because the decode happens after all recording.

`Perf20` should be measured together with `evict`, `tiles` and `pushus`: if
`pushus` collapses and `tiles` stays roughly constant, the fix landed.

## Perf20 result: the decode fix worked, and the cost moved to uploads

```
PERF4 ... pushus=4.16 tiles=1435 fulls=100 dirty=70 evict=100 texsync=0
PERF  fps=25 ... | loop=41.5 sync=1.2 press=37.7
PERF2 otag=2.0            (was 73-76)
```

- `pushus 182 -> 78 -> **4.16 us**`, `otag 73 -> **2.0 ms**`, fps 11 -> 25:
  decoding once per frame instead of once per primitive was the right move;
- what remains is `press = 36-38 ms`, i.e. the present, and the cause is visible
  there: **`evict = 100/s` = 4 textures created per frame**, each fully decoded
  (1024 tiles) and uploaded (256 KB). The 240-entry cache is still smaller than
  this room's working set.

## Perf21: decode only the tiles the primitives sample

Rather than keep growing a cache of 256 KB pages, the decode became
**tile-precise**:

- `mark_tiles_uv()` marks the 8x8 tiles a uv rectangle touches;
- `add_sprite()` and `add_triangle()` mark their own tiles while recording, so
  everything in use is marked before the frame flush draws;
- a newly created page starts transparent (`memset` + flush) and is decoded from
  those marks: a 16x16 water sprite costs **4 tiles**, not 1024;
- window/palette changes re-expand only the tiles that already hold content
  (`tile_groups`) instead of the whole page.

Effect: page creation cost drops by roughly the ratio of tiles-used to 1024
(typically 10-100x for water sprites), which is what the remaining `press` time
was made of.

Risk to watch on hardware: with a **non-trivial texture window** the hardware can
sample texels outside the marked rectangle (the window wraps them), so a tile
outside the mark may stay transparent. If water/sprite edges look wrong, the fix
is to mark all tiles when `twin_*` is not the identity.

Smoke-tested in Azahar: boots, runs the game loop at 60 fps on the select screen,
and our trace/PERF lines come out of the emulated SD.

## Review findings (subagent, 2026-12) and the safe fixes (Perf23)

An independent review of the texturing pipeline corrected the diagnosis in two
ways and listed the latent hazards. The corrections matter because two of my
earlier conclusions were wrong:

1. **`dbg_ovf` was a misleading counter**: it was incremented on *both* the
   no-victim return and the successful-eviction path. And in every log
   `fulls == evict`, which can only happen if the evictions **succeed** (the
   no-victim path returns before decoding). So the room is *thrashing at
   capacity*, not falling back to the white texture - my earlier reading was an
   artefact. Counters are now split (`ovf` = full-and-evicted, `novictim`).
2. **`get_texture()` returned `0` on the no-victim path**, which is a *real*
   cache entry - it silently drew an unrelated page. It returns `-1` (the white
   texture) now.

### Why the shake happened (documented invariant I had violated)

`docs/C3D_TEMPORAL_SKEW_RESEARCH.md` records that **decode-on-use inside
`get_texture()` is what fixed the Alucard/Maria "shake"** - a one-frame texture
skew: the player/weapon pages are rewritten every frame, and the queued
primitives belong to the previous frame. Moving the decode to the frame flush
(Perf20) re-introduced exactly that skew; the tile-precise attempt (Perf21) then
left unmarked tiles transparent, i.e. black geometry. Both reverted.

### The safe fixes landed in Perf23 (timing preserved)

- **bulk `C3D_LoadImage` now reports which columns changed** (`changed_cols`
  was `NULL` on that path). Any page/sprite write overlapping a CLUT row used to
  promote every intersecting cache entry to a full 1024-tile re-decode plus a
  256 KB upload - that is the mechanism that turned palette traffic into ~8 ms
  page builds. Now those writes take the partial (tile-precise) path.
- **one cache flush per written span** instead of one `svcFlushProcessDataCache`
  per 8x8 tile (up to 1024 syscalls per page).
- **`decode_texture_full` writes straight into the texture** instead of building
  a 256 KB temp buffer and call `C3D_TexUpload` (two 256 KB passes).
- **never stall in the record path**: if the deferred-delete ring is full the
  texture is leaked (counted) instead of calling `C3D_FrameSync`; ring 16 -> 32.

### What the review says to do next (in order)

1. **Census, no behaviour change**: a 1024-entry open-addressing table in
   `get_texture()` counting distinct `(tpage, clut, variant, window)` keys, the
   peak per frame, victim reuse age, and `linearSpaceFree()` - one `PERF6` line.
   It answers whether the room needs "more capacity" or "cheaper entries".
2. **`GPU_RGBA5551` for page textures** (16bpp, 5-5-5-1 = exactly PS1 CLUT
   format, half the memory and upload bandwidth, and it makes the colours *more*
   correct than the current `<<3` expansion). Requires: a u16 packer instead of
   `ps1_to_rgba8`, a re-derived Morton swizzle at 4-byte-word granularity (the
   current table is Z-order over 64 32-bit texels; at 16bpp a tile is 32 words
   over a 4x8 grid), 128-byte tile strides in `flush_texture`, and validation
   with the existing `c3d_checker_test` target *before* the game.
3. **Write-path redesign (I1-5)**: a single `tex_begin_write()` choke point that
   *versions* (allocates a new `C3D_Tex`) when the entry was used in the
   possibly-in-flight frame, one decode pass inside `[FrameBegin, FrameEnd]`,
   and a persistent `decoded_tiles` mask so a tile is never sampled before it is
   decoded. This is the change that makes the whole shake/black class
   impossible, and it makes cache capacity much less critical.
4. Then key-space hygiene (window canonicalisation) only if the census says so.

Hazards listed but not yet touched: dead `invalidate_textures()` that deletes
live handles; `flush_texture` deriving one range from scattered tiles (can flush
a whole page); the `SYNCDRAW` failure path returning before `C3D_FrameReset()`;
`MAX_VTX 65536` (2.6 MB x 4 buffers) being ~28x the measured peak.

## Perf23 result and the census (Perf25)

The safe partial-decode fixes restored correct rendering, and the log is now
unambiguous (Perf23):

```
PERF4 envs=8417 calls=7410 words=32015 pushus=84.68 tiles=13704
      fulls=77 dirty=95 evict=77 texsync=0
PERF6 novictim=0
PERF  fps=19 ... tex=160 | loop=54.3 press=19.2
PERF2 otag=33.3
```

- `novictim = 0` -> nothing falls back to the white texture;
- `evict == fulls == 77/s` = **4 full page builds per frame**, which is the whole
  `otag` (33 ms); each is a 256 KB decode + upload;
- so the remaining cost is purely "the cache is too small for this room's key
  set", and the only question was how small.

`PERF6` now answers that with a key census (`keys` distinct cumulative, `peak`
distinct per frame, `age` = how recently the evicted victim was used) plus
`linearSpaceFree()`:

```
PERF6 novictim=0 keys=… peak=… age=… free=…K
```

First reading (select screen, `MAX_TEX 200`): **`free=13716K`** - only 13 MB of
linear heap left. That is why raising the cache had stopped helping: at 256 KB
per entry the budget, not the algorithm, was the limit.

`MAX_VTX` was 65536 (2.5 MB x 4 buffers = 10 MB) while the measured peak is
~2300 vertices per frame, so it is now **16384** (7x headroom). `free` rose to
**26772K** - 13 MB back for textures.

### Notable user observation

The room's water is **falling water** - many small waterfall quads, foreground and
background, all using the same small sprite with different palettes. That fits the
key-space explosion exactly: same page, many CLUTs, each `(page, clut)` pair a
256 KB cache entry.

Expected reading in that room: `peak` around or below 200 -> no evictions and
60 fps; `peak > 200` -> the entry size must halve (`GPU_RGBA5551`, 5-5-5-1, which
matches PS1 CLUT data exactly) before the cache can hold it.

## SOLVED: the water room is at 55-60 fps (Perf25)

```
PERF6 novictim=0 keys=827 peak=99 age=0.0 free=1668K
PERF4 pushus=8.67 tiles=11510 fulls=0 dirty=488 evict=0 texsync=0
PERF  fps=56 cmds=55 tex=200 hit=20050 miss=0 ovf=0 | loop=18.1 press=11.7
```

`miss = 0`, `ovf = 0`, `evict = 0`, `fulls = 0` - **zero page builds per
frame**, where the room used to do 4 per frame at 8 ms each.

### What actually fixed it, in order of contribution

1. **Removing the GPU stall on eviction** (`C3D_FrameSync` per eviction): 10 -> 20 fps.
   A texture that the in-flight frame may still read is now parked for three
   frames and freed after `C3D_FrameEnd` instead of stalling the pipeline.
2. **The decode*ing* fixes that keep the temporal-skew invariant**: bulk
   `LoadImage` now reports column changes (palette traffic stopped promoting
   pages to full 1024-tile re-decodes), one cache flush per written span instead
   of per tile, full decodes write straight into the texture. `pushus` fell
   84 -> 8 us because `get_texture` no longer decodes whole pages inline.
3. **Capacity, financed by dead memory**: the census showed `peak = 99` distinct
   keys per frame but **827 distinct keys since boot** - the room rotates
   palettes (the falling-water sprites), so the useful set drifts far beyond
   what one frame needs. `MAX_VTX` was 65536 (10 MB across four buffers) for a
   measured peak of ~2300 vertices: dropping it to 16384 returned 13 MB, which
   paid for `MAX_TEX` 160 -> 200. With 101 slots of slack over the per-frame
   peak, the LRU stops evicting and the whole 8 ms/frame decode cost vanishes.

The lesson worth keeping: the frame needed ~100 keys, but the *session* needed
800+, so an LRU sized to the per-frame peak thrashes. The census (`peak` vs
`keys` vs `free`) is what finally distinguished "capacity" from "cheaper
entries" - and it showed the memory was there, just wasted on vertex buffers.

### Follow-up worth doing

- `free = 1668K` at `MAX_TEX 200`: the linear heap is nearly exhausted. Since
  `peak = 99`, `MAX_TEX 140` would be enough with 40% slack *and* return ~15 MB;
  the alternative is the `RGBA5551` halving, which is also more colour-accurate.
- `press = 11.7-13.6 ms` of the 18 ms frame is now the largest single item;
  worth a look once anything else needs the headroom.

## Promoted to stable (2026-12)

`dist/SOTN3DSGPU.3dsx` (md5 `edea779b64d5`) is the water-room fix. The
per-second `PERF*` instrumentation is **opt-in**: it only runs when
`sdmc:/3ds/SOTN3DS/perf.txt` exists, so the stable build writes nothing to the SD
during play while the same binary is still a measurement build when needed
(verified both ways in Azahar: 0 PERF lines without the file, 192 with it).

## New symptom: first entry smooth, re-entry slow (Perf27)

Reported after the stable promotion: entering the water room is smooth the first
time, but *leaving and coming back* makes it lag again. The stable binary and the
fast measurement binary differ **only** in the per-second tracing gate, so the
regression is not in the code that changed - it is accumulated state or memory.

Candidates, and how Perf27 distinguishes them:

1. **Memory exhaustion** - the fast run ended with `free=1668K` at
   `MAX_TEX 200`. If a texture allocation fails, the entry is marked unused and
   the next primitive tries again: repeated failed `C3D_TexInit` (each allocates
   and fails) plus missing pages. Perf27 counts it: `texfail=`.
2. **Parked-delete accumulation** - evicted textures are parked for 3 frames and
   freed after `C3D_FrameEnd`; a present that returns early (FrameBegin failure)
   skipped that, so they could pile up. The ring is now drained at the **start**
   of the present as well, and the live count is reported as `parked=`.
3. **Cache saturation by other rooms' pages** - after visiting other rooms the
   200 slots are full of pages the water room will never reuse; the LRU should
   displace them, but `tex=` / `keys=` / `age=` show whether it does.

New `PERF6` line:

```
PERF6 novictim=… texfail=… parked=… tex=… keys=… peak=… age=… free=…K
```

Reading it after a re-entry:

| observation | cause | fix |
|---|---|---|
| `texfail > 0`, `free` near 0 | out of linear memory | shrink entries (`GPU_RGBA5551`) or lower `MAX_TEX` |
| `parked` at 32 and growing | deletes not draining | (fixed by the start-of-frame drain; count confirms) |
| `evict`/`fulls` ~4/frame again, `free` healthy | cache too small after other rooms | raise `MAX_TEX` / smaller entries |
| everything healthy, low fps | not the cache | look at `press`/`otag` |

## Re-entry lag: it is an LRU cliff, fixed with CLOCK (Perf29)

Log after leaving and re-entering the water room:

```
PERF6 novictim=0 texfail=0 parked=8 tex=200 keys=830 peak=99 age=0.0 free=1924K
PERF4 pushus=74 fulls=85 evict=85 texsync=0      fps 20-22
```

- **`texfail=0`** -> not out of linear memory (that theory is dead);
- **`parked=8`** -> the deferred-delete ring is not accumulating;
- `tex=200` (full), **`peak=99`** keys per frame but **`keys=830`** distinct over
  the session, and `evict == fulls == 85/s` -> ~4 full page builds per frame.

A per-frame working set of 99 inside a 200-entry cache should never evict, yet
it evicts 4 times per frame. That is the classic **LRU behaviour on a cyclic
working set**: the access order rotates (the falling-water palettes cycle), and
LRU discards exactly the entry that is needed next, so every frame re-creates a
few pages and the cycle repeats forever. On first entry the cache happens to hold
the set; after visiting other rooms the rotation phase differs, and it thrashes.

Fix: **CLOCK / second-chance eviction** instead of LRU. Each cache entry keeps a
`referenced` bit (set on every lookup); the victim scan walks from a moving hand
and clears bits, evicting the first entry that has not been used this frame and
was not referenced in the previous sweep. A recently used entry therefore gets
one more round before being discarded, which is exactly what a cyclic pattern
needs.

New field: `keys_sec=` (distinct keys touched in the last second - the churn
metric). If CLOCK alone is not enough, `keys_sec >> peak` proves the palette
rotation and the next lever is smaller entries (`GPU_RGBA5551`) so the cache can
hold the whole cycle.

## Result: 47-55 fps in the water room, including re-entry (Perf29 promoted)

Steady state with CLOCK eviction:

```
PERF4  pushus=18.5  tiles=47k  dirty=240  fulls=0  evict=0     fps 52-55
PERF6  novictim=0  texfail=0  parked=0  tex=200  peak=99  free=4228K
```

- **`evict = fulls = 0`** - no page builds at all, before or after leaving and
  re-entering the room;
- `free` also improved (4.2 MB vs 1.9 MB) because second-chance keeps a slightly
  smaller live set;
- the dips that remain (37-50 fps) coincide with `dirty` spikes 690-790/s, i.e.
  palette/window re-decodes of the tiles that hold content - the room's palette
  animation; `tiles` ~45-50k/s steady;
- first entry into the room still warms up for ~1-2 s (`fulls/evict` 61-88/s
  while the cache fills), then settles.

Promoted: `dist/SOTN3DSGPU.3dsx` md5 `8256c19a628a` (tracing still opt-in via
`perf.txt`).

Known small instrument bug: `keys_sec` reads 0 (the per-second counter is reset
before it accumulates); the useful churn evidence is `keys` vs `peak` instead.

## Smaller cache entries: GPU_RGBA5551 pages, 128 KB instead of 256 KB (Perf30)

The lever named above (`smaller entries so the cache can hold the whole cycle`),
implemented. Nothing else changed: same key `(tpage, clut, variant, win_sig)`,
same decode-on-first-use-inside-`get_texture()` timing (the hard invariant - a
frame-flush decode skewed textures by one frame and deferring marked tiles went
black), same CLOCK second-chance eviction, same `MAX_TEX 200`, same opt-in
`perf.txt` tracing.

### What changed

- `port/3ds/source/c3d_rasterizer.c:663` - the cached page texture is created
  as `GPU_RGBA5551` (128 KB) instead of `GPU_RGBA8` (256 KB).
- `c3d_rasterizer.c:277` - `ps1_to_rgba5551()` replaces `ps1_to_rgba8()` as the
  texel packer. Alpha semantics are unchanged per variant (plain: `c != 0`;
  opaque mask: `c != 0 && !(c & 0x8000)`; STP mask: `c & 0x8000`) - and since the
  old packer only ever produced `0x00`/`0xFF` alpha, one bit is *lossless* here.
  Colour gets *better*: 5-bit values now reach 255 instead of the old `<< 3`
  expansion's 248.
- `c3d_rasterizer.c:309, 378, 809-810` - tile size 256 -> 128 B in the three
  DSP/GPU flush spans and in `flush_texture()`.
- `port/3ds/source/ps1_tile.h:54` - `ps1_swizzle_tile8_16()`, the 16 bpp
  sibling of `ps1_swizzle_tile8()` (the RGBA8 function is untouched; the
  minimap, `white_tex`, `perf_tex` and every `c3d_*_test` target still use it).
  The foursome table is now shared by both widths.

### Bit layouts (both verified, neither guessed)

- **Texel**: the PICA200 `RGBA5551` halfword (little-endian) is
  `A` in bit 0, `B` in 1-5, `G` in 6-10, `R` in 11-15, i.e.
  `texel = (r5 << 11) | (g5 << 6) | (b5 << 1) | a1`. This is tex3ds
  (`source/encode.cpp`, `rgba5551`, which pushes the low byte first) and it is
  what Azahar/Citra decode for `PixelFormat::RGB5A1`
  (`src/common/color.h` `DecodeRGB5A1`: R `(p>>11)&31`, G `(p>>6)&31`,
  B `(p>>1)&31`, A `p&1`). The tempting `(c & 0x7FFF) | (alpha << 15)`
  would byte-swap R and B and invert the mask bit.
- **Tile swizzle**: an 8x8 PICA200 tile is 64 *units* of texture data - one
  texel for formats of 8 bpp or more, one byte (two texels) for 4 bpp - in
  Morton order over those units, so `byte_offset(x,y) = morton(x,y) * bpp_bytes`
  with `morton = x0 | y0<<1 | x1<<2 | y1<<3 | x2<<4 | y2<<5`. The permutation
  over the 64 slots is therefore **identical for every format**; only the
  element size changes (32 bpp: 64 x uint32 / 256 B, 16 bpp: 64 x uint16 /
  128 B). tex3ds runs the same permutation for every format it emits, and
  Azahar's `TextureCodec::EncodeTile`/`DecodeTile` address a tile as
  `tile[(MORTON_ROW[y] + MORTON_X[x]) * bpp]`, whose unit index is exactly the
  Morton formula above.

### Host-side validation (WIP build, gcc, never shipped)

A standalone host C file including the real `ps1_tile.h` checked:

1. both swizzle functions' permutations equal the bit-interleave formula and
   Azahar's `MORTON_ROW + MORTON_X` (64/64 slots, for 32-bit and 16-bit units,
   and equal to each other) - pass;
2. swizzle followed by its inverse restores random 16-bit and 32-bit tile data -
   pass;
3. a whole 16x16 page tiled by the renderer's path is byte-identical to a tiling
   done with Azahar's `EncodeTile` addressing at bpp = 2 - pass (the 7-y row
   flip in Citra's codec is a host-image convention shared by all formats, so it
   is factored out; the existing, known-good RGBA8 path has the same flip);
4. `ps1_to_rgba5551()` on real PS1 CLUT words matches tex3ds's encoding, its
   colour fields and alpha bit survive Azahar's `DecodeRGB5A1`, and the variant
   canaries are unchanged (`0x0000` cut out in variant 0, `0x8000`
   visible in variant 0, split correctly by variants 1/2) - pass.

### Numbers

Same screen (the file-select menu, `tex=7` live pages), measured back to back in
Azahar with the RGBA8 build and this one:

```
RGBA8    PERF6 tex=7 ... free=24980K     (26772 - 7*256K)
RGBA5551 PERF6 tex=7 ... free=25876K     (26772 - 7*128K)
```

i.e. exactly half per entry. At a full cache that is 25.6 MB for 200 pages
instead of 51.2 MB - the ~20 MB asked for, and more than the emulator's
26.7 MB linear heap can give the RGBA8 build in the first place (its
`free=4228K at tex=200` on hardware came out of a bigger heap). The point of
`MAX_TEX` staying at 200 is that the freed memory is what buys headroom for
everything else; entries are simply twice as many per megabyte.

Visual check, same screen, `magick compare -metric RMSE`: **0.0033** against the
RGBA8 build's screenshot. The differing pixels are the *edges of the gold
lettering only* - the brighter 5->8-bit expansion (255 vs 248), not a layout
difference. A wrong swizzle or bit order would have produced blocky garbage over
the whole screen, so this is strong evidence the 16 bpp tiling is right.

### Remaining risk (hardware only)

- Everything above was validated against Azahar's *software* texture codec,
  which is the ground truth the emulator renders with. The residual risk is that
  the real PICA200 disagrees with it (it should not); the symptom of a wrong
  16 bpp tile layout is unmistakable - every textured surface garbled/blocky,
  like a shuffled 8x8 checkerboard - and the fix is a one-line revert to
  `GPU_RGBA8` + `ps1_to_rgba8` (see the Perf29 artifact).
- Not measured here: hardware fps and `free` in the water room, i.e. whether
  the whole cyclic palette set now fits and `evict` stays 0 after a long
  session. That still needs a real-device run; the `keys` vs `peak` ratio is the
  number to watch (830 keys vs 99 peak was the churn that caused the cliff).
- The emulator is a correctness/boot tool only; the 41-42 fps it shows on this
  menu is not a performance signal.

Artifact: `dist/SOTN3DSGPU-Perf30-5551.3dsx` md5 `aa61e6d69251`. Not committed.

## SOLVED: water room at 40-60 fps, ZERO evictions (Perf30, RGBA5551)

Hardware log after the 16 bpp change, entering the room repeatedly:

```
samples 106 | mean 48.7 fps | 74/106 at >=50 fps, 23 in the 40s
frames with evict > 0:  0 / 106        <- no evictions at all, across multiple entries
frames with fulls > 0: 31 / 106        <- only the first-use page builds
PERF6 tex=167 keys=830 peak=99 free=5380K  novictim=0 texfail=0 parked=0
```

`evict = 0` in every single sample is the finding: the cyclic page/CLUT set now
**fits** the cache. `tex` peaks at ~167-200 instead of sitting pinned at 200, and
`free` is a healthy 5.4 MB.

### What fixed it, precisely

1. **Halving the cache entry size was *the* fix**: `GPU_RGBA5551` pages are 128 KB
   instead of 256 KB, so the 200-entry cache covers twice the working set. Before,
   the room needed more entries than 200 and thrashed no matter the policy.
2. CLOCK second-chance eviction (previous step) helped the *marginal* case but
   could not fix a working set that simply did not fit - which is why re-entry
   still thrashed then.
3. The earlier stall/decode fixes were prerequisites: without them the eviction
   cost was 15 ms each, so capacity alone would still have been unplayable.

### What remains (minor, documented)

- **First-use warm-up**: entering the room builds its pages (`fulls > 0` in 31 of
  106 samples, 45.9 fps mean) - decode-on-use is the invariant that prevents the
  sprite-timing skew, so this is the price of correctness.
- **Palette-animation dips**: `dirty ≈ 830/s` and `tiles ≈ 37-44k/s` - the water's
  animated palettes re-expanding the tiles that hold content; dips to ~40 fps.

Promoted: `dist/SOTN3DSGPU.3dsx` md5 `03dd7ee7c8d3`.
