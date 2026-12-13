// SPDX-License-Identifier: AGPL-3.0-or-later
// g_LbaBinDemokey: the load descriptor for the demo-key file.
//
// It lives in src/dra/cd.c on the PlayStation, which this port does not
// compile: the CD driver is replaced by psyz and the port's own ISO reader
// (iso_3ds.c reads the disc through the ISO9660 directory, not by LBA).
//
// v1.5 borrows this descriptor for the Richter/Maria pause menu
// (mods/sotn-ultimate/src/menu/menu_mod_charmenu.h, "the load borrowed"): the
// menu's drawing code is a PS1 overlay appended after ARC_F2.BIN, loaded into
// g_Pix[1..3] through the demo-key CD load with the size raised to
// MOD_CHARMENU_SIZE. The values below are src/dra/cd.c's US ones, kept so the
// descriptor means the same thing if that path is ever used.
//
// The 3DS does not use it: the menu code is compiled natively (RAM is not the
// constraint it is on PS1), MOD_CHARMENU_MAGIC is set at init and
// ModCharMenuLoaded() never starts a load. Only the symbol has to exist, and
// the sector here is real on the v1.5 disc so the value is not a lie:
// BIN/DEMOKEY.BIN is at LBA 0x7415 (verified against the image's directory,
// see docs/BUILDING.md).
#include <dra.h>

CdFile g_LbaBinDemokey = {0x7415, 4, 0x02000, 0, 0, 0xFF, 0};
