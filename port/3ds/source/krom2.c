// SPDX-License-Identifier: AGPL-3.0-or-later
// Krom2RawAdd: the SJIS glyph-bitmap lookup the 12x16 menu text is built from.
//
// On the PlayStation this is a BIOS call (a81.c: vector 0x51) that returns 30
// bytes - 15 rows of 2 bytes, a 16x15 bitmap - for an SJIS character code.
// src/dra/menu.c func_800F98AC / func_800F99B8 ask func_80106A28() for each
// glyph, which expands those bits to 4bpp and uploads the 12x16 cell into
// VRAM page tpage 6/7 as the menu draws. Both renderers are `#ifdef VERSION_PC
// NOT_IMPLEMENTED; return; #endif` because a PC has no BIOS: that is why the
// pause and menu text was garbled on this port (docs/TEXT_RENDERING_RESEARCH.md).
//
// The PSP release has no BIOS either and replaced Krom2RawAdd with its own
// glyph tables (src/main_psp/280FC.c): three raw 1bpp bitmaps extracted from
// the PSP disc's PS.ELF (tools/extract_psp_font.py ->
// src/main_psp/gen/D_psp_*.h, gitignored disc data). This file is that
// implementation, with the index tables from 280FC.c, so the 3DS port can
// drop the two VERSION_PC stubs (patch 0058) and draw the real text.
//
// Glyph table sizes (config/assets.pspeu.yaml, rawgfx 16 x H x 1bpp):
//   D_psp_089467C4 0x047EB8  15720 B  hiragana / katakana
//   D_psp_0894A52C 0x04BC20  88952 B  kanji
//   D_psp_089600A4 0x061798   7412 B  greek / cyrillic / symbols
#include <stdint.h>
#include <string.h>

typedef uint8_t u8;
typedef uint16_t u16;
typedef int32_t s32;

static const u8 font_glyphs_8140[] = {
#include "../../../src/main_psp/gen/D_psp_089467C4.h"
};
static const u8 font_glyphs_889F[] = {
#include "../../../src/main_psp/gen/D_psp_0894A52C.h"
};
static const u8 font_glyphs_8540[] = {
#include "../../../src/main_psp/gen/D_psp_089600A4.h"
};

// The PSP port's range tables (src/main_psp/280FC.c sources). Each pair is
// {first SJIS code of the run, index of that run's first glyph}.
static const u16 idx_089466AC[][2] = {
    {0x8140, 0x0000}, {0x8180, 0x003F}, {0x81B8, 0x006C}, {0x81C8, 0x0074},
    {0x81DA, 0x007B}, {0x81F0, 0x008A}, {0x81FC, 0x0092}, {0x824F, 0x0093},
    {0x8260, 0x009D}, {0x8281, 0x00B7}, {0x829F, 0x00D1}, {0x8340, 0x0124},
    {0x8380, 0x0163}, {0x839F, 0x017A}, {0x83BF, 0x0192}, {0x8440, 0x01AA},
    {0x8470, 0x01CB}, {0x8480, 0x01DA}, {0x849F, 0x01EC},
};
static const u16 idx_089466F8[][2] = {
    {0x8540, 0x0000}, {0x8546, 0x0005}, {0x8548, 0x0006}, {0x854B, 0x0008},
    {0x8550, 0x0009}, {0x85A0, 0x0015}, {0x85B0, 0x0022}, {0x8640, 0x002F},
    {0x8643, 0x0031}, {0x8645, 0x0032}, {0x8647, 0x0033}, {0x864A, 0x0035},
    {0x864E, 0x0038}, {0x8660, 0x003A}, {0x869F, 0x004A}, {0x86B8, 0x0062},
    {0x8740, 0x00A0}, {0x875C, 0x00BB}, {0x8764, 0x00C2},
};
static const u16 idx_08946744[][2] = {
    {0x889F, 0x0000}, {0x8940, 0x005E}, {0x899F, 0x00BC}, {0x8A40, 0x011A},
    {0x8A9F, 0x0178}, {0x8B40, 0x01D6}, {0x8B9F, 0x0234}, {0x8C40, 0x0292},
    {0x8C9F, 0x02F0}, {0x8D40, 0x034E}, {0x8D9F, 0x03AC}, {0x8E40, 0x040A},
    {0x8E9F, 0x0468}, {0x8F40, 0x04C6}, {0x8F9F, 0x0524}, {0x9040, 0x0582},
    {0x909F, 0x05E0}, {0x9140, 0x063E}, {0x919F, 0x069C}, {0x9240, 0x06FA},
    {0x929F, 0x0758}, {0x9340, 0x07B6}, {0x939F, 0x0814}, {0x9440, 0x0872},
    {0x949F, 0x08D0}, {0x9540, 0x092E}, {0x959F, 0x098C}, {0x9640, 0x09EA},
    {0x969F, 0x0A48}, {0x9740, 0x0AA6}, {0x979F, 0x0B04}, {0x9840, 0x0B62},
};

// SJIS code -> glyph index in its table (-1 = not a character the tables hold).
static s32 psp_sjis_index(u16 ch16) {
    u8 ch[2];
    s32 idx = 0;
    s32 res = 0;

    memcpy(ch, &ch16, 2);
    switch (ch[1]) {
    case 0x81:
        if (ch[0] >= 0x40 && ch[0] < 0x7F) idx = 0;
        else if (ch[0] >= 0x80 && ch[0] < 0xAD) idx = 1;
        else if (ch[0] >= 0xB8 && ch[0] < 0xC0) idx = 2;
        else if (ch[0] >= 0xC8 && ch[0] < 0xCF) idx = 3;
        else if (ch[0] >= 0xDA && ch[0] < 0xE9) idx = 4;
        else if (ch[0] >= 0xF0 && ch[0] < 0xF8) idx = 5;
        else if (ch[0] == 0xFC) idx = 6;
        else { res = -1; break; }
        res = ch16 - idx_089466AC[idx][0] + idx_089466AC[idx][1];
        break;
    case 0x82:
        if (ch[0] >= 0x4F && ch[0] < 0x59) idx = 7;
        else if (ch[0] >= 0x60 && ch[0] < 0x7A) idx = 8;
        else if (ch[0] >= 0x81 && ch[0] < 0x9B) idx = 9;
        else if (ch[0] >= 0x9F && ch[0] < 0xF2) idx = 10;
        else { res = -1; break; }
        res = ch16 - idx_089466AC[idx][0] + idx_089466AC[idx][1];
        break;
    case 0x83:
        if (ch[0] >= 0x40 && ch[0] < 0x7F) idx = 11;
        else if (ch[0] >= 0x80 && ch[0] < 0x97) idx = 12;
        else if (ch[0] >= 0x9F && ch[0] < 0xB7) idx = 13;
        else if (ch[0] >= 0xBF && ch[0] < 0xD7) idx = 14;
        else { res = -1; break; }
        res = ch16 - idx_089466AC[idx][0] + idx_089466AC[idx][1];
        break;
    case 0x84:
        if (ch[0] >= 0x40 && ch[0] < 0x61) idx = 15;
        else if (ch[0] >= 0x70 && ch[0] < 0x7F) idx = 16;
        else if (ch[0] >= 0x80 && ch[0] < 0x92) idx = 17;
        else if (ch[0] >= 0x9F && ch[0] < 0xBF) idx = 18;
        res = ch16 - idx_089466AC[idx][0] + idx_089466AC[idx][1];
        break;
    case 0x85:
    case 0x86:
        res = (ch16 - 0x8000) - 0x540;
        break;
    case 0x87:
        if (ch[0] >= 0x40 && ch[0] < 0x5B) idx = 16;
        else if (ch[0] >= 0x5C && ch[0] < 0x63) idx = 17;
        else if (ch[0] >= 0x64 && ch[0] < 0x97) idx = 18;
        else { res = -1; break; }
        res = ch16 - idx_089466F8[idx][0] + idx_089466F8[idx][1];
        break;
    default:
        if (ch[1] >= 0x99 || (ch[1] == 0x98 && ch[0] >= 0x73) || ch[1] < 0x88 ||
            (ch[1] == 0x88 && ch[0] < 0x9F) || ch[0] >= 0xFD || ch[0] < 0x40 ||
            (ch[0] > 0x7E && ch[0] < 0x80)) {
            res = -1;
        } else {
            s32 row = (ch[1] - 0x88) * 2;
            s32 half = ch[0] < 0x7F ? 0 : 1;
            s32 k = row + half - 1;
            res = ch16 - idx_08946744[k][0] + idx_08946744[k][1];
        }
        break;
    }
    if (res == -1) {
        res = 0; // (the PSP port's behaviour: unknown codes get glyph 0)
    }
    return res;
}

// PS1 BIOS call: 30 bytes (15 rows x 2) for the SJIS code, or (u8*)-1.
unsigned long Krom2RawAdd(unsigned short sjiscode) {
    const u8* table;

    if (sjiscode >= 0x8140 && sjiscode < 0x84BF) {
        table = font_glyphs_8140;
    } else if (sjiscode >= 0x8540 && sjiscode < 0x8797) {
        table = font_glyphs_8540;
    } else if (sjiscode >= 0x889F && sjiscode < 0x9873) {
        table = font_glyphs_889F;
    } else {
        return (unsigned long)(uintptr_t)-1;
    }
    s32 glyph = psp_sjis_index(sjiscode);
    if (glyph < 0) {
        return (unsigned long)(uintptr_t)-1;
    }
    return (unsigned long)(uintptr_t)&table[glyph * 30];
}
