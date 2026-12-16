# Garbled menu text (open) — what is known so far

**Symptom**: menu / HUD / save-slot text renders garbled everywhere (seen with
Alucard's pause menu; `NO3_BOOT_CRASH_RESEARCH.md` "Open: text rendering is
garbled everywhere" from 2026-11-20). Not a v1.5 regression — the issue predates
the sync and is unchanged by it (v1.4 -> v1.5 touched no font/clut code, and the
regenerated stage data is byte-identical).

## What the text is

`MenuDrawStr` (`src/dra/menu.c`, `func_800F66BC`) draws text **one sprite per
character** through `MenuDrawImg`:

```c
MenuDrawImg(ctx, x, y, 12, 16, (ch & 0xF) * 12, (ch >> 5) * 16,
            0x1A1, /* clut index */ (ch & 0x10) ? 7 : 6, ...);
```

- the glyph sheet is a **4bpp** texture page: `tpage` 6 or 7 -> `tpage & 0xF`
  gives VRAM word columns 384 (`tpage 6`) / 448 (`tpage 7`), row 0..255;
- the palette is the game's palette id `0x1A1` -> resolved `clut` `0x3E81`
  (`x = 16` entries, `y = 250`) on the run that was traced;
- glyph cell 12x16, 16 columns x 8 rows = 192x128 texels = 48 words x 128 rows.

(Note `MenuDrawImg` was unguarded against the 0x200-sprite pool; a full menu
screen needs > 512 sprites, which is why the pause menu used to hang. Fixed:
patch 0055 (bound) and patch 0057 (`MAX_SPRT_COUNT` 0x800 on the 3DS).

## Measured in the emulator (2026-12-15)

With a temporary VRAM dump (whole 1024x512, 15bpp) and a decoded page dump in
`c3d_rasterizer.c` (removed again; see git history `3dde35f`..`5ba8c50` around
the investigation):

- starting a room directly (boot hook) and pausing: `get_texture()` is called
  for `tpage=6, clut=0x3e81`, i.e. the text really samples page 6 — and **page 6
  is empty in VRAM** (0 non-black texels in the raw read; a thin strip of noise
  at the bottom rows is the CLUT row at y=250 bleeding into the dump crop);
- a normal boot to SEL (title) dumps the same: page 6 and page 7 are empty
  already there;
- the glyphs are therefore **never uploaded**, they are not a decode bug: the
  texture decoder reads the same VRAM the game uploaded into.

So the question is **who is supposed to load the glyph sheet into tpage 6/7**.
Checked and ruled out:
- `g_FontImage` / `font_eu` in `src/dra/692E8.c` is `VERSION_PSP` only (128x128
  to x=896,y=256 = the 0x1E page, not 6/7);
- the DRA shared gfx banks (`d_37d8.c`: `g_GfxSharedBank[0..4]`) load
  `text_item_up` at x=800,y=256 (4bpp, 128x128), not the text page;
- `g_Vram` (`d_CD80.c`) has no RECT at x=0x180;
- `LoadPendingGfx` (`4AEA4.c`) handles 4 pending compressed loads per frame
  with `j < 4` over `g_Pix[0..3]` — structure looks right.

Next candidates:
- the page may be uploaded by a path that does not go through `LoadTPage`/our
  VRAM copy (e.g. `StoreImage`/`MoveImage`-style, or DMA from the stage's
  `F_*` file): search for a load of `0x180` words x `0x000` rows, or for the
  glyph data itself (`gen/font_eu.h` in `src/maria/pl_main.c` is what the
  *PSP Maria* overlay uses);
- or the glyphs come from a `SIM_*` case in `src/dra/47BB8.c` that this port
  does not compile (`#if !defined(MOD_SATURN)` — the mod replaces the sim
  loader), and the replacement (`src/pc/sim_pc.c`) does not perform the same
  upload. This is the most likely place: the whole `LoadFileSim` switch is
  `MOD_SATURN`-disabled in this build.

## Related: title screen before the main menu is black

Also known (`HANDOFF.md`, "Konami logo / raw-VRAM screens black"): those screens
draw no OT primitives; they just present raw VRAM. Our C3D renderer only draws
the OT, so nothing is presented. A VRAM-presentation path (blit the visible VRAM
area when the frame had no primitives) would cover the logo/intro title too.
