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

## Root cause found (2026-12-15): the 12x16 text path is `VERSION_PC`-stubbed

Two separate text renderers exist in `src/dra/menu.c`:

| renderer | font | state on this port |
|---|---|---|
| `MenuDrawStr` -> `MenuDrawChar` -> `MenuDrawImg`, 8x8, `tpage 0x1E` (VRAM x=896,y=256), `clut 0x196` | small 8x8 sheet, **uploaded once** | **works**: the page is populated in VRAM and contains a correct 128-glyph 8x8 sheet (verified by rendering the VRAM dump) |
| `func_800F66BC`, 12x16, `tpage 6/7` (VRAM x=384/448, y=0), `clut 0x1A1` | **built at draw time**, not a static sheet | **garbled** |

The 12x16 path writes its glyph cells into VRAM *as it draws*:

- `func_800F97DC()` points the upload cursor at `g_Pix[0]`, VRAM x = `0x180`
  (384 = tpage 6), y = 0 -> that is exactly the page `func_800F66BC` samples;
- `func_800F98AC(str, y)` / `func_800F99B8(str, y, ...)` walk the string, ask
  `func_80106A28(ch16, 0)` for a 16x15 glyph bitmap and `LoadTPage` it into
  `(0x180 + x, y)` (12x16 cell, `x += 3` words);
- `func_80106A28` builds the bitmap from `Krom2RawAdd(ch)` — the **PS1 BIOS
  SJIS font call** (with a tiny built-in fallback table `D_800AC914` for a few
  symbols), and maps ASCII to full-width SJIS (`ch + 0x8220`).

**Both `func_800F98AC` and `func_800F99B8` carry `#ifdef VERSION_PC
NOT_IMPLEMENTED; return; #endif`** (`src/dra/menu.c:2493` and `:2551`, the two
`NOT_IMPLEMENTED` in that file), because on the PC target `Krom2RawAdd` is a
BIOS function with no implementation (psyz has `Krom2RawAdd` only as
`INCLUDE_ASM`, `tools/psyz/decomp/src/libapi/a81.c`). So on this port the 12x16
glyph cells are **never uploaded** -> page 6/7 keeps whatever was there ->
text drawn through that path samples unrelated VRAM. That is exactly the
"some letters fine (8x8 renderer path / fixed strings), some consistent wrong
glyphs (12x16 path)" split seen in the hardware photos.

27 call sites use `ShowText` / `func_800F98AC` (`src/dra/menu.c`: item names,
descriptions, help text, save/room labels, ...), so this affects most menus.

### What a fix needs

1. A `Krom2RawAdd` for the 3DS. Options:
   - port the **PSP implementation** (`src/main_psp/280FC.c:161`): it uses three
     JIS glyph tables (`D_psp_089467C4`, `D_psp_089600A4`, `D_psp_0894A52C`,
     in `src/main_psp/gen/D_psp_*.h` — **not in this tree**: they come from the
     PSP disc via the asset pipeline, `config/assets.pspeu.yaml`); the PSP ISO
     is available (`/run/media/luis/.../psy-cvdp.iso`);
   - or generate a 15-row 12x16 bitmap font ourselves for ASCII/SJIS-punctuation
     and return the fallback glyph for kanji (no Sony BIOS data needed).
2. Drop the `#ifdef VERSION_PC` early returns in `func_800F98AC` /
   `func_800F99B8` (they are the only thing keeping the path dead).
3. `Krom2RawAdd` returns 30 bytes (15 rows x 2 bytes) per glyph; the result goes
   through `func_80106A28`'s 4-bit expansion, then `LoadTPage` into page 6.

The dependency is the font data, not the code: everything downstream of
`Krom2RawAdd` already runs on the PS1/PSP builds.

## Fix in place (build `v15-Krom2`, md5 `f2cc3e8767c9`)

- `tools/extract_psp_font.py` pulls the three glyph tables out of the PSP disc's
  `PS.ELF` (`disks/psp/PS.ELF`, offsets/sizes from `config/assets.pspeu.yaml`,
  raw 1bpp: 16x7860, 16x44476, 16x3706 -> 15720 / 88952 / 7412 bytes, each verified
  against the next entry's offset) into `build/upstream/src/main_psp/gen/`
  (gitignored disc data, regenerated by the user from their own PSP ISO);
- `port/3ds/source/krom2.c` is the PSP `Krom2RawAdd` (src/main_psp/280FC.c):
  the SJIS range tables + the three glyph tables, 30 bytes per glyph;
- patch `0058` turns the two `VERSION_PC` early returns in `func_800F98AC` /
  `func_800F99B8` into `defined(VERSION_PC) && !defined(SOTN3DS)`, so the
  renderers now upload real glyph cells into page 6/7.

Verified in the emulator: the renderers are reached and call
`func_80106A28()`; with the fix the glyph provider returns a table glyph for
SJIS codes instead of the all-same fallback. What the emulator run could not
show is a full screen of 12x16 text (Alucard's pause menu draws its labels
with the *8x8* `MenuDrawStr` and only exercises the 12x16 path with a dummy
width string); needs a hardware look at item descriptions / the Saturn Maria
menu.

Note for later: `D_800A2D64 = "ＡＴＤＥＦ"` and `D_800A2D10 = "装備技..."` are
UTF-8 string literals in the decompiled source (the original ROM has SJIS
bytes); anything drawn straight from them (e.g. that width measure) is read as
SJIS pairs of UTF-8 bytes and will pick the fallback glyph. That is a
decomp-source encoding artefact, not a port bug.

### Attempted fix reverted (2026-12-15, PSP font tables)

`tools/extract_psp_font.py` + `port/3ds/source/krom2.c` + patch `0058` were tried
and **reverted**: the three glyph tables at the offsets
`config/assets.pspeu.yaml` gives for this PSP `PS.ELF` turn out to be **kanji**
bitmaps (index 0x9D, which the PSP index tables say is full-width 'A', renders
as a kanji-looking glyph), i.e. the disc's `PS.ELF` layout does not match the
offsets the decomp's `main_psp` target expects (different PSP region/build).
Un-stubbing the 12x16 renderers with those tables made text worse: every glyph
came out as a random kanji, and the equipment screen filled with them.

So the two `VERSION_PC` early returns in `func_800F98AC`/`func_800F99B8` are
back, and the glyph page is once again not filled - text is back to its
pre-attempt state. Notes for the next attempt:
- the PSP glyph data must come from the *matching* PSP build (check the region
  of the ISO against `config/assets.pspeu.yaml`; `pspeu` = EU?), or
- generate a 12x16 bitmap font ourselves (option 2 from above) and map ASCII in
  `func_800F99B8` (it converts ASCII -> full-width SJIS before asking
  `func_80106A28`); no disc dependency, no kanji, but glyph shapes are ours.
- note the strings some call sites pass are ASCII single-byte (99B8 handles them)
  while the JP literals in the decompiled source are UTF-8 and will never decode
  as SJIS (see the note above) - only 99B8's ASCII path is worth fixing first.

## Status after the 2026-12-15 session

- The PSP-table `Krom2RawAdd` attempt was reverted (wrong region: kanji).
- The magic restore in `ModCharMenuInit` (`0054`) was kept: Richter/Maria's
  native pause menu draws its text + portrait again (still garbled, as all
  12x16 text) instead of blank.
- Next text step: our own 12x16 ASCII bitmap font via `Krom2RawAdd` (option 2),
  or find the matching PSP build for option 1. Do not raise the sprite pool
  before text is fixed (WORKAROUNDS #10).

## Root cause of wrong glyphs (2026-12-17): 3DS build skipped `sotn_str`

Hardware clues: pause-menu money shows `$1` as `DQ` and `$25` as `DRU`;
enemy names show a lowercase-looking first letter then kana-like glyphs;
uppercase → lowercase shapes, lowercase → kana/punctuation.

That is exactly a missing 0x20-ish glyph-table offset:
- 8x8 text (`MenuDrawStr` → `MenuDrawChar`) indexes the 8x8 font sheet by the
  byte value in the string. SOTN strings are *not* ASCII: `_S("...")` literals
  were re-encoded by `tools/sotn_str` into glyph-table indices (`TABLE` in
  `tools/sotn_str/src/main.rs`: mostly ASCII − 0x20, but `'$'=0x04`,
  `'1'=0x11`, `'2'=0x12`, `'5'=0x15`, kana at 0x60+, ...).
- Upstream's CMake runs `sotn_str` as `C_COMPILER_LAUNCHER` (`sotn_str_apply`)
  on the PC target and every overlay. The 3DS target (`port/3ds/CMakeLists.txt`)
  is built outside that CMake and never ran it, so `_S()` strings stayed raw
  ASCII: `'$'` (0x24) picked table glyph 0x24 = `'D'`, `'1'` (0x31) = `'Q'`,
  `'2'` = `'R'`, `'5'` = `'U'` → `$1`→`DQ`, `$25`→`DRU`. Uppercase ASCII
  (0x41-0x5A) lands on the lowercase glyphs (0x41='a'..0x5A='z'), lowercase
  ASCII (0x61-0x7A) on kana/punctuation (0x61='。' ...), which matches the
  enemy-name report.

Fix: `port/3ds/CMakeLists.txt` now builds host `sotn_str` (cargo, in
`${CMAKE_BINARY_DIR}/sotn_str/release/sotn_str` — cargo emits a bare binary, not
`.elf` even under the 3DS toolchain) and sets
`C_COMPILER_LAUNCHER "${SOTN_STR_BIN};cc"` on `sotn3ds-game` with a dependency
on the custom target. All 1557 game objects were rebuilt through the launcher;
verified in the preprocessed output: `g_MenuStr[0]` is
`"\x21\x2C\x35\x23\x21\x32\x24\xFF"` (ALUCARD). Boot/title smoke-tested in
Azahar (60 fps, same draw counts). Test artifact
`dist/SOTN3DSGPU-v15-TextEnc.3dsx` md5 `994fa3365455`.

Still separate/open (same area):
- the 12x16 renderer (`func_800F99B8`/`func_800F98AC`) is still `VERSION_PC`
  stubbed because glyphs come from BIOS `Krom2RawAdd`; item names/descriptions
  drawn through it stay blank/garbled until a font provider exists;
- `func_801B1FD8` in `src/st/sel/318CC.c` (SEL's 8x8 string drawer) is also a
  `VERSION_PC` `return` stub (patch 0020 only silences its stderr) — SEL text
  like file select / PRESS START is invisible until implemented.

## 12x16 font provider added (2026-12-17, test build `d7071c8e79c1`)

The 12x16 renderers (item/equip descriptions via `func_800F99B8`/`98AC` in
`src/dra/menu.c`, save/load & file-select messages via `func_801B1FD8`/
`func_801B2108` in `src/st/sel/318CC.c`) are un-stubbed on SOTN3DS:

- `src/dra/66590.c`: the real `func_80106A28` (BIOS-bitmap -> 12x16 4bpp
  expander) now compiles on SOTN3DS; the `src/pc/stubs.c` copy is skipped.
- `port/3ds/source/text12.c` (generated by `tools/gen_font12.py` from DejaVu
  Sans Mono Bold, Bitstream Vera license) provides:
  - `Krom2RawAdd()`: 16x15 1bpp glyphs for printable ASCII, BIOS format
    (15 rows x 2 bytes, MSB leftmost); also maps the Shift-JIS punctuation
    codes used by the generated item tables (`0x8143`，`0x8144`．`0x8168`”...)
    and our private `0x87,<ascii>` codes.
  - `Sotn3dsText12Normalize()`: the renderers receive a mix of UTF-8 source
    literals (`"Displays enemy’s name"`, `"１ of ５ Treasures．"`), raw
    Shift-JIS `\x` byte strings from `gen/us/equipment.h`, and plain ASCII.
    This decodes UTF-8 (validated) or SJIS pairs or ASCII and re-encodes into
    the pair/single-byte form the renderers expect (letters/space single for
    DRA, every glyph 2-byte for SEL's `func_801B1FD8`). U+201D / SJIS 0x8168
    is emitted literally so `func_800F99B8`'s doubled-quote skip still works.
- patch `0058-3ds-12x16-font.patch`; parity 52 patches; title/boot smoke test in
  Azahar unchanged (60 fps).

Test artifact: `dist/SOTN3DSGPU-v15-Text12.3dsx` md5 `d7071c8e79c1`.

## Popup text cut at first space (2026-12-17, test build `c9d70c2b638e`)

`BottomCornerText()` (`src/st/popup.h`: enemy names on hit / item & gold
pickup popups) had an extra `if (ch == 0) break;` from patch `0027` (it was
there for PC NUL-terminated strings). After sotn_str, 0x00 is the **space
glyph** and the terminator is `0xFF 0x00`, so every multi-word popup stopped
at its first space ("Axe Armor" -> "Axe"). Patch `0027` now keeps only the
64-byte copy bound and the trailing NUL of `toPrint`; `ch == 0` is copied and
the draw loop renders it as a 4px space. Test artifact
`dist/SOTN3DSGPU-v15-PopupFix.3dsx`.
