# Research: the 15 ms game-logic budget (2026-11-19, deep pass)

Research-only. Answers "what is the game simulation CPU actually doing"
after the renderer was shown to cost ~2-3 ms (`prim`) + ~2 ms (`frame`).

## Frame anatomy (MainGame loop, src/dra/42398.c, verified in source)

Per frame, SOTN executes in order:

1. `ClearOTag(g_CurrentOT, OTSIZE)` — **0x200 = 512 entries** walked and
   reset per frame (trivial).
2. `DebugUpdate()` + `UpdateGame()` → `HandlePlay()` — entity updates,
   collisions, stage logic. **Prime suspect for the 15 ms.**
3. `RenderTilemap()` — builds up to ~hundreds of SPRT_16 primitives
   directly into buffer arrays (no OT walk). CPU-heavy-ish but bounded.
4. `RenderEntities()` — iterates `TOTAL_ENTITY_COUNT` slots; for
   player-drawn entities (`spriteSheetIdx & 0x8000`), does a
   **`LoadImage` per animated sprite per frame** (player + 3 afterimages
   + equipment parts, each ~48x48 VRAM halfwords) **plus two
   `ClearImage`s** (rect1/rect2 border wipes). Each `LoadImage` goes
   through `C3D_LoadImage` → row memcmp/memcpy + `mark_textures_dirty`
   (all-entries scan) — this is our old friend; we measured `ld` at
   ~18-30 ms/s total, so ~0.5 ms/frame; fine.
5. `RenderPrimitives()` — g_Api draw list (HUD/menu bits).
6. `UpdateCd()` — CD command state machine (poll).
7. `func_800E385C(ot)` — **OT compaction: walks all 512 entries every
   frame** and links empty ranges. O(OTSIZE) with early-exit pattern;
   measured cheap? unknown — needs a timer.
8. `DrawSync(0)` + `VSync(0)` (present happens here) + `GsClearVcount`.
9. `LoadPendingGfx()` — usually a no-op scan when nothing is queued.
10. `ReadPads()`, soft reset check.
11. `DrawOTag(g_CurrentOT)` — **pushes the whole OT** to PsyZ:
    `DrawOTag` → `addque` → walks the OT linked list and calls
    `C3D_PushPrim` per primitive (this IS the `prim` 2-3 ms; includes
    parsing + `get_texture` + `add_triangle`).
12. `func_800EA7CC()`, `func_801361F8()` (sound commands), CD timing.
13. GpuUsage max bookkeeping (nine 512-entry-array scans are NOT done;
    only 9 scalar compares — cheap).
14. `rand()`.

The **OT is the interchange format**: entities append primitives into
`g_CurrentBuffer->polyGT4/sprite16/...` arrays and link them into the
512-entry ordering table; `DrawOTag` then walks it every frame on the
CPU to feed the renderer.

## New optimization ideas (not previously considered)

### 1. OFF-SCREEN EARLY-OUT IN THE OT WALK (renderer, cheap, est. 1-2 ms)

`C3D_PushPrim` already bounds-rejects, but **after** parsing each
primitive. With NONBLOCK overlap the CPU cost of the OT walk is on the
critical path. Idea: hoist a quick screen-space check using the
primitive's first vertex word before full parse (for SPRT/TILE, x/y are
in word 1; cheap reject before texture work). Also `get_texture` is
already fast-pathed. Measure first: add a counter of rejected prims/s
to see the candidate pool.

### 2. TILEMAP PRIMITIVE INSTANCING (renderer, medium, big win potential)

`RenderTilemap()` re-emits ~240+ SPRT_16 primitives every frame for the
SAME static tiles (the tilemap only changes when the camera scrolls).
All tiles share one tpage/CLUT, so they render as one texture batch.
Idea: cache the built vertex range for the tilemap per camera position;
only rebuild when `g_cameraOffsetX/Y` or the layer config changes.
Scrolling at ~50 fps still rebuilds often, but the rebuild is
positional-shiftable: the vertex data is uniform except positions, so a
shift of the cached buffer (or updating positions only) is far cheaper
than re-parsing ~240 primitives. This could remove a large fraction of
the 24k prim calls/s (the tilemap is likely half of them — verify with
a per-source counter first).

### 3. SKIP THE BORDER ClearImages (game-side, tiny, low risk)

`RenderEntities` issues two `ClearImage` border wipes per player-drawn
sprite per frame (rect1/rect2, 1-4 halfwords wide). On PS1 these cleared
GPU garbage; PsyZ's VRAM is already clean after our own decodes skip
unchanged data (the memcmp makes clears of already-zero areas free).
Verify they are actually no-ops now (changed=0) — if so, they cost only
the `mark_textures_dirty` scan. With a per-page index (next idea) even
that goes away.

### 4. TEXTURE-CACHE HASH INDEX (renderer, medium, removes scan cost)

We deferred this when the no-decode diagnostic showed the scan was not
the bottleneck — that conclusion holds for LOADS, but `DrawOTag`'s
24k/s `get_texture` calls each scan ~entries; the one-entry fast path
hid most of it, and `prim` didn't drop measurably, so this is likely
NOT worth it now. Deprioritized (consistent with the measurement).

### 5. HANDLEPLAY PROFILING (game-side, necessary before touching logic)

Build a phase timer inside `HandlePlay`/entity update: entity loop
iterations, collision grid checks, per-subsystem. The 15 ms is mostly
here, and no known technique short of per-entity profiling tells us
where. SOTN decomp knowledge: entity updates are the classic hotspot
(300 entity slots walked twice per frame + O(n) collision pairs in busy
rooms). If entity iteration dominates, options: skip inactive slots
faster (animSet==0 check is first — already cheap), or move the second
pass (render) into the same loop (already is). Real wins likely require
data-driven per-stage analysis — expensive to engineer.

### 6. VSyncCallback + ReadPads ordering (trivial, negligible) — skip.

### 7. AUDIO (again, but specific): `func_801361F8` runs on main thread
every frame: `SpuGetAllKeysStatus` (24 volumex reads) + sound command
pumps. Cheap per the earlier alock trace; the 2 ms audio cost is the
mixer's FCRAM contention, not this. No new idea here other than
reducing voice reads (skip `SpuGetAllKeysStatus` when no SFX script is
playing — needs game-side analysis; low confidence).

### 8. NEW IDEA: SKIP DrawOTag OT WALK VIA DIRECT BUFFER RENDERING

The OT exists because PS1 the GPU hardware walked it. Our renderer could
walk the **typed primitive arrays** (`polyGT4[]`, `sprite16[]`, etc.)
directly — they're contiguous and typed, no linked-list chasing, no
re-parse of codes. `DrawOTag` currently re-parses each primitive's
header to decide its type. Iterating `g_GpuUsage`-counted typed arrays
with a tight per-type loop would cut parse overhead per primitive
substantially (est. 30-50% of `prim`). Risks: OT ORDER (z-ordering by
OT bucket). Order between primitive types would change (all GT4s, then
all SPRITEs...) — the current renderer submits in OT order and z via
vertex order; visually most 2D overlap in SOTN is painter's-algorithm
per entity, and OT buckets at same-depth would break. Requires
validating z-behavior per room. Medium risk, good reward.

## Recommended order

1. Phase timer inside the frame (extend the budget line): tilemap,
   entities, UpdateGame, OT walk, present. ONE build, definitive data.
2. Based on data: tilemap instancing (#2) if tilemap dominates prim;
   direct-typed-array rendering (#8) if OT walk parse dominates;
   HandlePlay profiling (#5) if entities/logic dominate.
3. Border-clear verification (#3) is a one-log-change freebie to
   include in the same build.

## Notes on measurement hygiene

- `prim` is measured inside `C3D_PushPrim` (parse+texture+emit), i.e.
  the OT-walk cost = prim + a small per-entry overhead; a timer around
  `DrawOTag` (in `MainGame` or the libgpu stub) would separate the
  linked-list walk from the parse.

## RESULT (2026-11-19): the 15 ms was the replay recorder

Phase timers showed the named phases summed to ~3 ms; the missing time was
inside `VSync(0)`'s callbacks (`vs ≈ 20 ms/frame`), specifically the
per-frame `VSync` callback chain. Root cause: `Replay_Init` defaults to
always-record on PC, and `RecordFrame()` does `fwrite(...)+fflush(file)`
to the SD card **every frame**. That synchronous SD write was the hidden
~17 ms and the source of SD/bus contention (moving dips, audio
micro-stutters).

Disabled default recording on 3DS (explicit replay/demo still works):
`patches/sotn-ultimate/0030-disable-3ds-replay-recording.patch`.

Result: game ran **120 fps uncapped**; a 60 Hz `gspWaitForVBlank` cap was
added. Stable 60 with ~2x headroom. The phase profiler did its job.
