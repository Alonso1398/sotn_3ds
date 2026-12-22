# Research: HUD invisibility — direct boot skips Play_Init's gfx loads

Written 2026-11-18 (research mode, no code changed). Final research pass on
the HUD question plus the CD-room frame-rate question.

## Part A: HUD invisibility root cause (CONFIRMED in source)

The HUD sprites are **not** drawn from a static bank — the HUD page
(tpage 0x1F, VRAM 0x3C0/0x120 region) is filled by **`Play_Init`'s async gfx
loads**, which our direct-boot shortcut skips:

`src/dra/game_handlers.c` `HandlePlay()`:

```c
case Play_Init:
    LoadGfxAsync(ANIMSET_DRA(1));   // shared entity bank 1 (HUD gfx)
    LoadGfxAsync(ANIMSET_OVL(0));   // overlay bank 0
    func_800EA5E4(ANIMSET_OVL(0));
    g_GameStep++;
```

But our 3DS direct boot (same file, `#if defined(SOTN3DS)`) short-circuits
it:

```c
case Play_Init:
    if (g_StageId == STAGE_NZ0) {
        g_GameStep = Play_PrepareNextStage;   // <- skips the loads above
        break;
    }
```

`ANIMSET_DRA(1)` = `g_GfxSharedBank[1]` = **`D_800A384C`**
(`src/dra/d_37d8.c`): a `GFX_BANK_COMPRESSED` bank that decompresses
`text_item_up` into **(256, 800), 128×128** — VRAM x 256, y 800 = page
0x1F's region in texel space (y 800 ≈ the HUD page row range). The HUD
sprite tables (`g_HudSpriteU/V/…` in `5F60C.c`) sample that exact region
(the MP bar/numbers/decoration rects fall inside (256,800)-(384,928)).

The things that DO render confirm this: the **MP fill bar** is drawn with
`func_800EB4F8(D_800C52F8[…], …, 0x3C0, 0x120)` (a direct `LoadTPage` into
page 0x1F, not via the bank), and the **subweapon icon** likewise — those
writes happen unconditionally and land in the same page. Everything routed
through the skipped `ANIMSET_DRA(1)` bank is missing.

So: **HUD invisibility is a direct-boot artifact, exactly as suspected.**
Software shows the same missing HUD because the data is never loaded —
renderer-independent.

### Fix (small)

In the 3DS direct-boot branch of `Play_Init`, perform the same loads before
jumping:

```c
if (g_StageId == STAGE_NZ0) {
    LoadGfxAsync(ANIMSET_DRA(1));
    LoadGfxAsync(ANIMSET_OVL(0));
    func_800EA5E4(ANIMSET_OVL(0));
    g_GameStep = Play_PrepareNextStage;
    break;
}
```

(or simpler: delete the `break` shortcut and let the normal `Play_Init` body
run once — verify nothing else in that case is boot-path-sensitive).

**After this fix, also remove the temporary HUD palette-skip workaround**
(`if (t->tpage == 0x1F) continue;` in `mark_textures_dirty`), since the HUD
will become real content whose palette animations (MP shimmer, glows) must
invalidate again. With the pending-tile masks in place the cost should now
be small (only the HUD tiles that use changed palette entries get
redecoded) — verify FPS stays ~30; if it drops, that is the cue to
implement per-index tile maps properly for page 0x1F.

**RESOLVED (2026-12-22):** `Play_Init` now loads the HUD gfx banks, and the
`tpage == 0x1F` palette skip was removed in the red-door glow fix
(`docs/RED_DOOR_GLOW_RESEARCH.md`). That skip was also freezing the closed
red door's `PAL_CC_RED_EFFECT_B` (`0x16D`) glow animation; removing it kept
60 fps with unchanged decode counters.

## Part B: CD room 30 vs earlier 45–60

Most likely **not a regression**:

- The earlier 45–60 measurements predate the fixed-1024-tile and
  decode-on-use work, when that room's small page set decoded cheaply but
  other rooms paid more; headroom numbers shifted as the decode pipeline
  changed.
- SOTN's logic runs at 30 Hz (`VSync` pacing in `MainGame`); 45–60 in the
  placeholder build was present-rate overshoot, not game speed.
- Current: every room including CD room sits at the logic cap (~30) with
  decode work now correctly bounded — the *right* behavior.

If desired, a stats build can confirm `dec_ms` is near zero in the CD room;
but there is nothing left to win there while game logic paces at 30.

## Part C: recommendation — where to focus next

1. Apply the `Play_Init` fix (Part A) — small, restores the full HUD.
2. Remove the HUD palette-skip workaround; verify FPS with real HUD.
3. MP-recovery blue outline: implement the PS1 blend equations
   (`tpage` bits 5–6: average/add/subtract/quarter-add) — the last
   documented visual-correctness item.
4. Pixel-perfect 1:1 aspect option + seam-free scaled mode.
5. Then features: bottom-screen map, stereoscopic 3D (GPU path makes both
   viable at 30 fps).

---

## Part B revised: are we soft-capped at 30 fps? (IMPORTANT)

The user is right to push on this. What the source actually shows:

**There is NO 30 Hz cap in the game loop.** `MainGame` (`src/dra/42398.c`)
calls `VSync(D_8003C73C)` where `D_8003C73C = 0` (mode 0 = single vblank
wait). SOTN's game logic is paced to **vblank = 60 Hz on NTSC**; g_Timer
increments per loop. (PsyZ even documents "VSync(n>1) paces a single frame,
not n vblanks" — with mode 0 every call waits exactly one vblank.)

**Why we see 30:** on 3DS, `VSync(0)` → `Psyz_VideoVSync(0)` →
`Sotn3dsPresent()`:

- software path: `gfxSwapBuffers(); gspWaitForVBlank();` — 60-capable
- **GPU path: `C3D_FrameBegin(C3D_FRAME_SYNCDRAW)` … `C3D_FrameEnd(0)`**

`C3D_FRAME_SYNCDRAW` performs `C3D_FrameSync()` **before** drawing — it
blocks until the *previous* frame's GPU work completes, then presents. If the
CPU work (game logic + decode + primitive parse) plus this sync exceeds one
vblank (16.6 ms), the present **misses** the next vblank and effectively
presents on every other vblank → a hard "30 fps look". So our 30 is a
*pacing artifact of SYNCDRAW + per-frame CPU time*, not a logic cap.

This also reframes Part B: the CD room's earlier 45–60 meant CPU+GPU work
fit inside a vblank; now ~30 means we're just over the 16.6 ms budget in
that room too (probably the same decode/parse work as elsewhere, previously
hidden by overshoot). **The ceiling to chase is 60 fps**, which means
halving the ~16+ ms frame budget.

### What the budget is made of (measured/known)

- decode work: now small (pending-tile masks; dec_ms ~1–2 ms during
  movement)
- primitive parse + vertex build: `C3D_PushPrim` for every prim every frame
  (thousands of calls; was measurable as `psx=` earlier)
- game logic + entities + tilemap build: the bulk; runs in one thread
- `C3D_FRAME_SYNCDRAW` serialisation: adds the previous frame's GPU time
  to every frame's CPU time
- audio thread on another core

### Options to reach 60 (ranked, with rough effort)

1. **Drop SYNCDRAW, use `C3D_FRAME_NONBLOCK` + proper double buffering**
   (vertices are already a persistent linear buffer; needs a second vertex
   buffer so the GPU reads frame N while the CPU builds N+1). Removes the
   serialization; likely 30 → 35–45 alone. Low risk, well-understood.
2. **`gspWaitForVBlank` accounting**: `Sotn3dsGpuPresent` currently does not
   itself wait (C3D does via FrameEnd transfer). Verify the actual wait
   point; a manual early-vblank-wait structure can prevent present thrash.
3. **Second-core decode + primitive parse offload** (APT time-limit thread,
   documented in earlier research): moves decode and possibly the prim →
   vertex conversion off the main core. The audio thread already proves the
   second core works.
4. **Optimise the parse path**: `Draw_PushPrim` re-parses every packet every
   frame (software-style). A dirty-flagged OT (rebuild only when the game
   re-adds prims) or caching vertex ranges per OT entry is bigger surgery
   but attacks the largest CPU cost.
5. **Frame pacing fallback**: if 60 is not reachable for all rooms, an
   optional 30-locked mode (present every other vblank) at least makes 30
   *consistent* (no 25–30 wobble), which reads better than fluctuation.

### Verification steps before implementing

- stats build with `frame_ms=` (total loop time) + `dec_ms`: confirm the
  16.6 ms budget split in the CD room and Alchemy Lab
- quick experiment: `C3D_FRAME_NONBLOCK` only (no double buffer) to see the
  direction of the change (may tear; purely diagnostic)

Recommendation: do the HUD fix (Part A) first — it's small and independent —
then pursue 60 fps via option 1 (NONBLOCK + double buffer), then 3/4 if
needed. Update docs/PERFORMANCE.md afterwards with the new budget numbers.
