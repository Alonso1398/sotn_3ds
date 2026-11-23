# SESSION STATE — READ THIS FIRST after compaction (2026-11-18, evening update)

> **If you are resuming after compaction: read this file, then
> `docs/C3D_60FPS_RESEARCH.md` (the active plan), then `docs/CURRENT_STATE.md`.**

## What we are working on RIGHT NOW

**Goal: 60 fps on the GPU renderer.** Stable is ~30-34 fps everywhere.

**AUDIO IS DONE (2026-11-18 evening):** batching fixed the 60-fps music
stall; SFX fixed (voice slot release + SPU lock); voices fixed (mode-2
guard); music loops acceptably (baked -256 sector calibration, see
`docs/C3D_XA_LOOP_KNOWN_ISSUE.md` — parked by user decision, do not
revisit unless asked). `dist/SOTN3DSGPU.3dsx` = LoopFinal lineage with
all audio fixes.

**NEXT: 60 fps via texture-cache indexing** (`docs/C3D_60FPS_RESEARCH.md`
Part 1): `get_texture()`/`mark_textures_dirty()` scan all ~160 cache
entries on every VRAM write (dozens/frame). Hash by (tpage, clut), skip
dirty-marking when a write's memcmp shows no change, memcmp-gate palette
writes. Measured headroom: no-decode + noaudio reached ~60, so after
decode-cost work we should get near 60 with everything on.

The measured matrix that defines the problem:

| config | FPS |
|---|---|
| latest stable, audio ON | ~30 |
| latest stable, `noaudio` | ~30–34 |
| no-decode diagnostic (pages decode once, then frozen), audio ON | ~30 in music rooms, high in no-music rooms |
| no-decode diagnostic + `noaudio` | **near 60** |

So: **decode fixed costs + audio contention are the two blockers, roughly
additive.** The full plan with evidence is
**`docs/C3D_60FPS_RESEARCH.md`** (commit `0ffe55d`) — this is the roadmap.

## AGREED NEXT STEPS (user approved: "sounds good")

1. **Audio thread fix (one-liner, do FIRST)**: `3ds_audio.c`
   `threadCreate(AudioThread, NULL, 32*1024, 0x2C, -2, false)` — priority
   0x2C is HIGHER than the game thread and affinity -2 lets it run on core 0
   preempting the game. Fix: pin to core 1 (requires calling
   `APT_SetAppCpuTimeLimit` at boot, e.g. in `game_main.c`) and/or lower
   priority (0x2F+). Then: increase XA prebuffering (CD ring refill in
   bigger chunks), make the CD ring SPSC lock-free (audio mixer and ~20
   `libcd.c` call sites contend on one `RecursiveLock` today).
2. **Texture cache indexing (SECOND)**: `get_texture()` and
   `mark_textures_dirty()` linearly scan all ~160 `TexCache` entries on
   EVERY VRAM write (dozens per frame: 4 player/afterimage slot
   `LoadImage`s + border `ClearImage`s + palette `LoadClut` ticks).
   Entries are now fat (~160 bytes: used_mask[4], pending_tiles[16]).
   Fix: hash/index by (tpage, clut) so writes touch only hit entries; skip
   dirty-marking entirely when a write's memcmp shows no change; memcmp-gate
   palette writes.
3. Measure after each; update `docs/PERFORMANCE.md`.

## Stable build / state

- `dist/SOTN3DSGPU.3dsx` — current stable GPU build, rebuilt at commit
  `b0ea7ce` (includes everything below). **~30 fps, visually good.**
- `dist/SOTN3DS.3dsx` — software renderer fallback (~19 fps), still builds.
- Latest commits: `0ffe55d` (60fps research) > `b0ea7ce` (popup crash fix) >
  `f81d531` (frame pacing analysis) > `f35a5c4` (HUD boot research) >
  `105a434` (afterimage tile mask).

## What is FIXED and working (do not regress)

GPU renderer pipeline, all hardware-verified:
- decode-on-use in `get_texture()` (fixed the one-frame texture skew =
  Alucard "shake" — this timing must be preserved)
- 512→**1024-bit pending tile mask** (`u64 pending_tiles[16]`), fixed
  intermittent black-square afterimages
- one-tile dilation of pending masks; LRU eviction on cache overflow
- vertex-color passthrough for textured prims (blue afterimages; some
  previously invisible enemies became visible — KEEP)
- depth-scaled dirty rects (halfwords→texels, ×4/×2/×1 by tpage depth)
- row memcmp/memcpy fast path in `C3D_LoadImage`
- area rejection before `get_texture()` (off-screen prims don't decode)
- hoisted `decode_tile_fast()` (page/CLUT/depth outside pixel loop)
- temporary HUD palette-skip (`if (t->tpage == 0x1F) continue;` in
  `mark_textures_dirty` CLUT path — remove when HUD loading is fixed)
- opaque black clear (0x000000FF), V-flip (1 - v/256), draw-area scissor
- quiet logs (only `gpu_fps=` per second + errors); PsyZ-side cleanups in
  `patches/psyz/0003-quiet-3ds-logs.patch`
- popup crash: `patches/sotn-ultimate/0027-popup-text-bounds.patch`
  (BottomCornerText buffer overflow with plain C-string enemy names —
  HD names aren't 0xFF-0 terminated; hardware-verified fix)

## Key facts (learned the hard way)

- **SOTN is a 60 Hz game** (`VSync(0)`); our 30 is CPU-bound, NOT
  SYNCDRAW/GPU: perf stats showed `sync=0 draw=0 frame=18ms`, dec≈2–3ms.
- The 3DS direct boot (NZ0, in `src/dra/game_handlers.c` `Play_Init`
  `#if defined(SOTN3DS)`) skips `LoadGfxAsync(ANIMSET_DRA(1))` etc. —
  that's why the HUD page is empty (researched; fix postponed by user).
- Afterimages: 3 entities via `g_PlayerDraw[1..3]`, tpage 0x18, per-frame
  `LoadImage` per slot — cost is now handled by pending tile masks.
- Palette engine (`src/dra/4A538.c`) runs always (op 0x17); `LoadClut`
  writes rows 0xF0–0xFF which overlap tpages — the CLUT `h<=2` gate and
  used-index masks handle most; HUD page gated as above.
- Failed approaches (do NOT retry): citro3d render-target-texture
  offscreen paths (freeze: `C3D_RenderTargetCreateFromTex` needs VRAM tex;
  VRAM target + transfer both froze); RGBA5551 textures (purple image,
  needs tex3ds validation first); per-tile `DSP_FlushDataCache` (slower);
  half-texel V (rugged look); geometry 1px expansion; per-index tile maps
  for palette path (index 0 used by every tile → whole page dirty).
- `MAX_TEX 160` × 256 KiB = 40 MiB linear (heap is ~24–32 MiB) — LRU
  eviction exists but has never triggered (`ovf=0`).
- Diagnostic techniques: `sdmc:/3ds/sotn/noaudio` file disables audio;
  stats builds print `gpu_fps/full/part/dec/sync/draw/frame`; the user
  photographs the bottom screen (model can't reliably read photos — ask for
  transcriptions of counter lines, or SD-log them).

## Postponed TODOs (documented, not urgent)

- HUD loading fix (`docs/C3D_HUD_BOOT_RESEARCH.md`) + remove 0x1F skip
- MP-recovery outline: PS1 blend equations (tpage bits 5–6) unimplemented
- Pixel-perfect 1:1 aspect option (seam-free; stretched mode has tile seams
  from fractional ×1.25 scale — `SOTN3DSGPU1to1Center.3dsx` proved it)
- History-dependent slowdown after exploring (cache growth)
- Bottom-screen map, stereoscopic 3D (later, per ROADMAP)

## Build/test loop

- Build: `cd build/upstream && export DEVKITPRO=/opt/devkitpro && cmake
  --build build/3ds-gpu --parallel 8`; copy result to `dist/<NAME>.3dsx`.
- **PsyZ 3DS backend source lives in `build/upstream/tools/psyz/psyz/...`
  (patched tree); permanent changes there must be captured as
  `patches/psyz/*.patch`** (see 0002 trace, 0003 quiet-logs patterns).
  Same for game source: `patches/sotn-ultimate/*.patch` (0027 pattern).
- User copies a `.3dsx` to `sdmc:/3ds/sotn/`, plays, reports FPS/photos of
  the `gpu_fps=...` console line.


---

## FINAL UPDATE (2026-11-19): stable ~50 fps, audio mostly done

- Stable `dist/SOTN3DSGPU.3dsx`: NONBLOCK overlap + coalesced/range
  texture flushes + partial palette tiles + all audio fixes + HOME close.
  **~49–50 fps idle**, dips while moving.
- Read `CURRENT_STATE.md` (updated) and
  `C3D_60FPS_ARCHITECTURE_RESEARCH.md` for the full performance story.
- Audio known issue: loop start is correct (-256) but after 2–3 loops music
  sometimes restarts early; see `C3D_XA_LOOP_KNOWN_ISSUE.md` (threshold vs
  clock drift hypotheses).
- Failed on hardware: VRAM streaming, APT 60/80, NDSP 2048, offscreen
  targets. Do not retry without new evidence.


---

## FINAL (2026-11-19 night): 60 fps achieved

- Root cause of remaining 15-20 ms: default replay recording wrote +
  fflush'ed to SD every frame. Disabled on 3DS -> 120 fps uncapped;
  added 60Hz VBlank cap -> **stable 60 fps**.
- Stable: `dist/SOTN3DSGPU.3dsx`. Renderer optimizations kept (headroom,
  future 3D/map).
- Known: rare micro-stutters; early music loop after 2-3 passes; HUD.
- Stereo 3D is now feasible (2x headroom); software renderer still not.

---

## FINAL (2026-11-19, end of second session): FULL-BOOT MILESTONE

Read `docs/NO3_BOOT_CRASH_RESEARCH.md` FIRST — it is the running log of
the full-boot work. Summary of where things stand:

### Working (hardware-proven)
- Full normal boot: title → main menu → character select/config →
  new game (Richter) → Castle Entrance (NO3), at 60 fps.
- Save + load (fresh saves on current builds).
- All prior fixes intact (60 fps stable `dist/SOTN3DSGPU.3dsx` is the
  direct-boot gameplay build; `dist/SOTN3DSGPUFullGame7.3dsx` is the
  clean full-boot build — no diagnostic prints, gpu_fps only).

### The full-boot fix chain (all patches committed)
- 0031: character-select primitive bounds (crash)
- 0032: dub-text rodata write skipped on 3DS (crash)
- NO3 stage linked (game_sources/cmake/dup-syms + 3ds_module registry
  "no3" entry) — module-not-available crash
- 0033: NO3 native mod gfx/sprite/clut tables (PS1-pointer + RicInit
  rodata-write crashes)
- subWeapon clamp in DrawHudSubweapon (old-save crash, silent)

### Open (next session, in order)
1. **CD-room destinations wrong** (load a room of the same stage
   instead of the destination stage). Mechanism partially understood:
   the room-boundary path (`SetNextRoomToLoad` → tilesetId==0xFF →
   teleport) mis-resolves. Next step: a DEDUPED room trace (only print
   on change; the last one spammed every frame) showing x/y, stage,
   found room, teleport index for one lab→entrance crossing. My earlier
   case-2/3 walk-out hook experiment was REVERTED (it caused mid-room
   transitions). g_UseDisk must stay 0 (2 crashes the title CD init).
2. Maria: needs pl_maria.c + src/maria/* linked + USE_PLAYER_MARIA.
3. Old Alucard save (from first-test builds) still bad — new saves fine.
4. Title logo black (raw VRAM presentation needed); menu darker
   (blend); room transitions white (clear color).
5. Deferred: ST0 prologue stage linking (Alucard new game), np3/rno3
   native mod tables when those stages get linked.

### Process notes
- The g_UseDisk=2 revert once didn't reach the build tree (missed
  `cp -a port/3ds/. build/upstream/port/3ds/`) — wasted a test round.
  Always verify the build tree copy after repo-side edits.
- The budget/phase prints are REMOVED (user request); only gpu_fps
  remains. Re-add behind a flag if needed.

---

## Tech debt register

`docs/WORKAROUNDS.md` lists every place we made something *work* by avoiding
a problem instead of fixing it - with the proper fix for each: dub-text
early return (.rodata menu strings), first-boot stats init, poisoned-save
policy, subweapon clamp, NP3 palette patch, the mod's PS1-layout tables,
the generic module plumbing and the minimap's own map painter.

Read it before touching balancing/dub/menu code, saves, or the map.
