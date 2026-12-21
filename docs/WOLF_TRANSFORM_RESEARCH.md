# Wolf transformation / Wolf Rush visual glitch — investigation note (2026-12-21)

Status: open, not fixed. Logged after promoting Summon Spirit to stable.

## Hardware observations

- Confirmed preexisting on `e438b6565321` (2026-12-18): during wolf
  transformation the first frames show Alucard normally, then the player sprite
  vanishes halfway through (when it should start looking like a wolf) and
  reappears as a visible wolf when the transformation finishes. Wolf Rush makes
  the player sprite disappear as well.
- Updated report after the Summon Spirit fix (2026-12-21): after a fresh game
  load, the wolf transformation animation is still invisible. However, after
  casting Summon Spirit, a square/effect appears in the transformation area.
  Death/game-over transition capture is now fixed by the Summon Spirit change;
  wolf transformation is not.

## Strong lead: shared VRAM scratch page 0x118 / V=0xC0

- Wolf transformation effect quads are built by `func_8012F178` in
  `src/dra/wolfForm.c:1221` (called from `Entity...` around line 1717). They
  sample:
  - `TPAGE 0x118`
  - `V_OFFSET 0xC0` (`v0..v3` = `0xC0..0xFF`), `u = 0..0x3F`
- Summon Spirit's `MoveImage(&D_80138424, 0x200, 0x1C0)` copies a 63x63
  framebuffer region to exactly that same VRAM area: page 0x118 starts at
  `(0x200,0x100)`, and dest `(0x200,0x1C0)` is local V=0xC0.
- This explains the new report: before any Summon Spirit, page 0x118/V0xC0 is
  empty/stale in the C3D path, so the wolf-effect quads sample nothing and the
  animation looks invisible. After Summon Spirit writes a framebuffer capture
  there, the wolf quads sample that leftover capture and show a square.

## Next steps

1. Find what is supposed to populate page 0x118 / V=0xC0 for wolf
   transformation: inspect `src/dra/wolfForm.c` `func_8012C97C` /
   `func_8012F178`, `src/dra/71830.c` `StoreImage` uses and any GPU/VRAM copy
   around `Player_MorphWolf` / Wolf Rush. Search for `MoveImage`, `LoadImage`,
   `StoreImage`, `ClearImage`, `0x118`, `0x1C0` in all wolf/morph paths.
2. Trace VRAM page 0x118 writes in Azahar around wolf morph and compare with
   the software renderer/PS1: if the game relies on another framebuffer-source
   copy (or a texture/overlay load) that C3D drops, implement it alongside the
   framebuffer `MoveImage` capture path.
3. Verify whether clearing page 0x118/V0xC0 makes the wolf quads blank (stale
   capture theory) and whether triggering the expected copy restores the
   intended transformation effect, including Wolf Rush.
4. This is separate from the already-fixed offscreen draw-area HUD duplicate
   (`docs/C3D_OFFSCREEN_DRAW_AREA_RESEARCH.md`); the warg-death offscreen area
   fix did not address the player sprite vanish / square.
