// SPDX-License-Identifier: AGPL-3.0-or-later
// (UNUSED since 2026-12-17: every linked stage now has real palettes -
// NO1/NZ1/RNO1/RNZ1 via tools/gen_stage_palettes.py, TOP/RCAT via their
// upstream palette_def.c. Kept for reference; nothing calls it.)
//
// Old note: stages whose palette definition had not been extracted still
// publish a cluts[] table, and the engine indexes it blindly:
//
//   clut = g_api.o.cluts[arg0];   // src/dra/4A538.c:51
//   if (clut[0] == 0) return 1;
//
// Sotn3dsClutsFill pointed every entry at a single zeroed palette so
// `clut[0] == 0` took the "nothing to animate" path; that also silently
// disabled the initial palette bulk copy (wrong colours / invisible sprites).
typedef unsigned long u_long;

static u_long clut_dummy[16];

void Sotn3dsClutsFill(u_long** cluts, unsigned count) {
    unsigned i;

    for (i = 0; i < count; i++) {
        cluts[i] = clut_dummy;
    }
}
