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
