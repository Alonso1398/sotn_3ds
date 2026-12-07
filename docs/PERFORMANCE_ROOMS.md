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

One line per second, written to `sdmc:/3ds/sotn/trace.log`:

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
