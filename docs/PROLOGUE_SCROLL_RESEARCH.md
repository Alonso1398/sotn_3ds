# Post-Dracula prologue scroll: `???` text and wrong colors (2026-12-22)

## Reproduction

Temporary dev hook (`stage=0x1F`, `prologue=1` → sets
`Game_PrologueEnd` once ST0 is in play) reached `PrologueScroll()` in Azahar.
Before fixes the rolling text read `It was Richter Belmont...` with every
glyph rendered as `?` (or invisible), and the text/logo palette was leftover
dark red instead of the intended white/gray-on-dark prologue scroll.

## Two bugs

### 1. Every glyph rendered as `?` — patch `0082`

`func_801B11E8(ch)` in `src/st/st0/3101C_psx.c` had the same `VERSION_PC`
stub as SEL credits:

```c
#else
    jCh = 'A';
#endif
    return g_api.func_80106A28(jCh, 0);
```

`text12`'s `Krom2RawAdd()` maps printable ASCII via the private `0x87xx`
form; plain `0x41` (`'A'`) fell to `sjis_to_ascii`'s default `'?'`. Patch
`0082` maps raw ASCII to `0x8700 | (u8)ch` (space still returns NULL so glyph
advance stays 2 px), matching the SEL credits fix (`0081`).

### 2. Wrong prologue palette/colors — patch `0083`

`HandlePrologueEnd()` loads `F_PROLO0.BIN` with `LoadFileSim(6,
SimFileType_System)` (`SIM_11`). `LoadFilePc()` in `src/pc/sim_pc.c` handled
`SIM_STAGE_CHR`, `SIM_12`, `SIM_13` etc., but had **no `SIM_11` case**; it
fell through to `LoadFileSimToMem(SIM_11)`, which reads the hardcoded
`SIM_CHR0` PC buffer instead of the actual `sim.addr` file content. So the
F_PROLO0 tileset/palette was never loaded; the prologue text/logo used
leftover CLUT data (dark red palette instead of the intended white/gray
text on dark background).

Patch `0083` adds `case SIM_11` in `LoadFilePc()` using
`sim->addr`/`file->length`, with the same StoreImage/LoadImage palette steps
as the original `SIM_11` path (`g_Clut[2]` → `D_800ACDB0`).

## Validation

Azahar with temporary `prologue=1` hook (removed before test artifact):
- rolling prologue text now shows real glyphs: `It was Richter Belmont, / the
  legendary vampire hunter, / who succeeded in finally ending / the menace of
  Count Dracula, / the Dark Priest Shaft...`
- text/palette is now white/gray (correct prologue palette), not dark red;
  runs at 60 fps.

Promoted from `dist/SOTN3DSGPU-v15-PrologueFix.3dsx`, md5
`5893861dcf75c39151721cde479a29cb` (77 SOTN / 20 psyz patches; includes
ending fixes `0076`-`0081` already promoted to stable `dfbd51f8d4a5` plus
prologue `0082`/`0083`). User hardware-confirmed: the prologue scroll looks
perfect. Test artifact removed; stable at that time
`dist/SOTN3DSGPU.3dsx` md5 `5893861dcf75c39151721cde479a29cb` (later
superseded by `04b6a0f75e3b0f59a448e6f20e662bf2`).
