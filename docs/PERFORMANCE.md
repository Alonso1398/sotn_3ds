# Performance findings

Last updated: 2026-11-13

## Baseline

- Software-rendered 3DSX: **8–15 fps**, varying by room.
- C3D prototype archived separately; it was slower and visually broken.
- Audio disabled via `sdmc:/3ds/sotn/noaudio`: **9–10 fps**. Audio is not
  the FPS bottleneck (though it does chop when the CPU is saturated).

## Measurements

Instrumentation added:

- `psx=…ms calls=… fq=… tri=… spr=… ln=…`
  - average wall time per `Draw_PushPrim` call and primitive counts
- `raster=…ms/frame` (misleading; software rasterization happens in
  `Draw_PushPrim`, not `Psyz_GpuExeque`)
- `fps=… present=…ms`
- `audio=…ms/call` (wall time; includes thread preemption)

Observed (software build):

- `psx` ~0.10–0.20 ms per call
- ~4,000–5,500 `Draw_PushPrim` calls per second
- `present` ~10–17 ms, including the vblank wait
- `fastq=0` — the axis-aligned quad fast path was never hit
- `audio` ~62–67 ms/call, but disabling audio did not improve FPS

The wall-clock sum of `psx` calls is roughly 0.5–0.9 s/s, so the software
primitive rasterizer is a major cost. The `audio` number is unreliable
because it includes main-thread preemption.

## Attempts and results

| Attempt | Result |
| --- | --- |
| `-O3` | already in use |
| `-flto`, `-g0` | no clear FPS gain |
| Axis-aligned quad fast path | `fastq=0`; path never used |
| Direct sprite writes + 32-bit edge math | user saw ~19–20 fps |
| Incremental scanline triangle | no FPS gain; Alucard became invisible |
| C3D page-decoding prototype | slower and visually broken; archived |

The incremental triangle experiment has been reverted. The last known-good
software triangle rasterizer is restored.

## Conclusions

1. **Do not continue blind micro-optimizations.** We need per-path data.
2. The axis-aligned quad path did not cover SOTN’s actual primitives.
3. The sprite/32-bit direct-write change produced the only observed gain;
   preserve it.
4. A correct GPU backend needs the VRAM+CLUT shader design documented in
   `C3D_PROTOTYPE.md`; the archived prototype is not representative.
5. Audio is not the FPS cause, but CPU saturation causes audio chopping.

## Next data-driven steps

1. Add **per-primitive-type timing and pixel counts** (textured triangles,
   untextured triangles, sprites, lines). The current counts reset before
   they are printed correctly; fix and print total times, not per-call
   averages.
2. Add **CPU-cycle** timers (`svcGetSystemTick`) around raster paths so
   preemption does not distort audio/raster numbers.
3. Microbenchmark each raster path on hardware with a synthetic scene.
4. Verify whether the 3DSX is at 804 MHz/L2; if not, test a 804 MHz CIA.
5. Only then choose: optimize the dominant software path, use multiple
   cores, or implement the proper VRAM+CLUT PICA shader.

## Useful switches

- Create `sdmc:/3ds/sotn/noaudio` to disable audio for profiling.
- `dist/SOTN3DS.3dsx` — software build (default).
- `dist/SOTN3DSGPU.3dsx` — archived C3D experiment, not recommended.

## GPU stress benchmark result

`dist/SOTN3DSC3DStress.3dsx` draws 1000 textured quads with one GPU
texture, alternating between one batched draw and 1000 separate draw
calls.

Hardware result: **batch = 60 fps**, **many (1000 separate draw calls) =
45 fps**. The game only issues on the order of tens of draw calls per
frame, so draw-call overhead should not be a blocker. The test image is
intentionally dense/overlapping, so it is not a visual reference.

This confirms that the 3DS GPU can handle game-scale primitive counts.
The archived C3D game prototype was slow because of CPU page decoding and
RGBA8 uploads, not because of GPU draw throughput.

Conclusion: a proper GPU backend is viable if it uses:

- one PS1 VRAM texture on the GPU
- CLUT/index decoding in the fragment shader
- dirty-region VRAM uploads
- batched primitives
- a 1024x512 PS1-style render target

The next renderer work should follow that architecture; further software
rasterizer micro-optimizations are lower value.

## C3D performance spike (placeholder textures)

`dist/SOTN3DSGPUPerf.3dsx` keeps the game loop/parser/draw path but replaces
every textured page with one permanent GPU texture, removing all CPU page
decoding/upload work.

Result: **~29–30 fps**. The image is placeholder/psychedelic but the player,
enemies and spirit positions are recognizable.

Interpretation:

- Removing CPU page decode/uploads raises the GPU game build from the
  prototype's worse-than-software result to ~30 fps.
- The GPU stress benchmark already showed 60 fps for 1000 quads, so the
  remaining ~30 fps ceiling is not GPU geometry throughput. It is game
  logic / CPU work (and audio), or C3D state/draw overhead.
- A proper VRAM+CLUT shader should preserve roughly this 30 fps level while
  fixing the visuals; it will not magically reach 60 without also
  optimizing the game loop/GTE/audio.

Audio still chops at 30 fps; CPU load remains the limiting factor.

The simple CD/load room reaches **50+ fps** under the same placeholder GPU
build, while the Alchemy Lab is ~30 fps. This confirms room/game-logic
complexity is a major part of the remaining cost, not just rendering.

The placeholder GPU build is useful as a **playability/performance
reference**: its psychedelic textures are easier to navigate than the
archived prototype's garbled sprites, but it is not a release renderer.
