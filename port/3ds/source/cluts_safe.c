// SPDX-License-Identifier: AGPL-3.0-or-later
// Stages whose palette definition has not been extracted (the decomp has no
// gen/palette_def.h for them - see docs/STAGE_LINKS.md) still publish a
// cluts[] table, and the engine indexes it blindly:
//
//   clut = g_api.o.cluts[arg0];   // src/dra/4A538.c:51
//   if (clut[0] == 0) return 1;
//
// A one-element stub therefore crashes on any arg0 > 0 (the pointer read is
// out of bounds, then dereferenced). Sotn3dsClutsFill points every entry at a
// single zeroed palette: `clut[0] == 0` is the "nothing to animate" case the
// palette code already returns early on, so palette *animation* becomes a
// no-op while the stage's own display colours (from the tiledef cluts) are
// unaffected.
typedef unsigned long u_long;

static u_long clut_dummy[16];

void Sotn3dsClutsFill(u_long** cluts, unsigned count) {
    unsigned i;

    for (i = 0; i < count; i++) {
        cluts[i] = clut_dummy;
    }
}
