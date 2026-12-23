# Persistent white sprites after the Alucard prologue (2026-12-18)

Field reproduction: New Game with Alucard -> play the Richter prologue -> when
Alucard starts running into the Entrance (NO3), most sprites are white squares
immediately (HUD, Alucard, enemies; background sometimes survives). Pausing
does not help. Trace: `dumps/trace.log` (90 KB, hardware, stable
`f537b224f9fc`).

## Trace evidence

- During ST0 prologue the cache grows to **`tex=200`/200** (all 128 KB
  `GPU_RGBA5551` page entries) and linear memory falls to **`free=1156K`**;
  `novictim=0`, `texfail=0`.
- The first second after `MODULE open=no3`:
  `tex=200 hit=3989 miss=3096 ovf=240`, `evict=240 texsync=168`,
  `novictim=2856 texfail=191`, `free` then settles at `4100K`.
- Every following second while playing:
  `tex=200 hit~11000 miss~7400 ovf=0`, `evict=0`,
  `PERF6 novictim~7000-10000`, `texfail=0`, `free=4100K`.
  `miss == novictim` and `fulls=0`: every cache miss falls back to the white
  texture. The white squares are the renderer's no-victim fallback, not VRAM
  corruption or a temporal-skew issue.

## Root cause

The prologue fills the 200-entry cache with old stage pages, leaving ~1.1 MB
linear memory. When NO3 starts, its working set (~28-100 page/CLUT/window keys;
a fresh direct NO3 boot needs only `tex=28..99`, `peak=99`, `novictim=0`) must
evict prologue entries:

1. Evicted textures are normally parked in `pending_delete` for 3 frames so
   NONBLOCK GPU frames cannot reference them. At the transition, many
   evictions happen while free memory is only ~1.1 MB; `C3D_TexInit` fails for
   191 new entries (`texfail=191`).
2. A failed allocation leaves that cache slot `used=0`, **but `get_texture()`
   never reused unused slots**: it only allocated new slots while
   `texture_count < MAX_TEX`, and the eviction scan skipped `!used` entries.
   Once `texture_count` reached 200 with surviving/poisoned slots, the cache
   stayed permanently full of dead slots.
3. When `pending_delete` ring (32) filled, `queue_texture_delete()` dropped the
   old handle (leak) instead of draining it.
4. The surviving slots are all used early in every frame, so later misses see
   `last_used_frame == gpu_frame` on every used entry and return `victim < 0`
   (`novictim`), white texture forever. Pausing does not reset the cache.

## Fix (`port/3ds/source/c3d_rasterizer.c`)

- Reuse `used == 0` slots before evicting/allocating; this unpisons the cache.
- On parked-delete ring overflow, drain parked deletes synchronously (GPU sync
  once, rare transition path) instead of leaking the handle.
- On `C3D_TexInit` failure:
  1. drain parked deletes with one `C3D_FrameSync` and retry;
  2. if still failing (no parked deletes), evict one old cache entry
     synchronously to reclaim 128 KB and retry once.
- Keep decode-on-use timing, CLOCK eviction, key format, and hot-path
  allocation unchanged.

## Validation (Azahar, correctness only)

- Fresh direct boot NO3 (`stage=0x41`) before/after: unchanged 60 fps,
  `tex=2 -> 29`, `miss=0`, `novictim=0`, `texfail=0`, `free=23188K`.
- Simulated prologue-full state: prefill 198 cached 256x256 RGBA5551 pages
  (`free=1172K`), direct boot NO3: all misses evict old entries,
  `ovf=26`, `novictim=0`, `texfail=0`, 60 fps.
- Same with linear heap drained to `free=20K` (12 extra 128 KB allocations):
  the first allocation failures hit the sync-drain/eviction fallback,
  `texfail=0`, `novictim=0`, 60 fps.

**Hardware-confirmed (2026-12-18) without performance loss and promoted to
stable:** `dist/SOTN3DSGPU.3dsx` = `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5
`8746345661c8eabf8fa2c72e3947f67a` (renderer-only, 65 SOTN patches / 19 psyz
patches; supersedes `f537b224f9fc`). Test build
`SOTN3DSGPU-v15-WhiteSquareFix.3dsx` removed after promotion.
