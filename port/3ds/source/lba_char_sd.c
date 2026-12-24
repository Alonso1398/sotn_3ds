// SPDX-License-Identifier: AGPL-3.0-or-later
// g_LbaSdRihVh..g_LbaSdMarVb and ModCharSdLocs(): the CD descriptors for
// Richter's and the Marias' voice banks.
//
// On the PlayStation the descriptors live in src/dra/cd.c and ModCharSdLocs()
// is a function defined in mods/sotn-ultimate/src/disc/cd_mod_char_sd.h, which
// cd.c includes in place. This port does not compile cd.c at all - the CD
// driver is replaced by psyz and the port's own ISO reader (iso_3ds.c reads
// the disc through the ISO9660 directory, not by LBA) - so both are missing
// from the link.
//
// The Richter/Maria pause menu needs them: mods/sotn-ultimate/src/menu/
// charmenu.c (compiled in by charmenu_native.c) points the four descriptors at
// a character's two banks, links them on to the stage's bank and starts the
// load, which is how a Dub change in its Extra settings screen takes effect
// ("CharBanks"). The function below is the mod's own, not a reimplementation:
// the header cd.c includes is the one compiled here.
//
// The one thing that cannot be taken from the tree is the disc layout: on the
// mod's own builds OFF_BIN_* comes from the include/lba_us.h that its disc
// build regenerates (tools/sotn-assets/mods/lba.go). The 3DS is built against
// the retail-generated lba_us.h in this tree, which stops at the retail files,
// so cd_mod_files.h would leave every OFF_BIN_* at 0 and ModCharSdLocs would
// point the descriptors at sector 0. The values below are the v1.5 image's
// own: the LBA of each file in its ISO9660 directory (sector numbers, as
// lba.go emits them), read from the disc and cross-checked against a value
// this tree already knows from that image - BIN/DEMOKEY.BIN at 0x7415, the
// descriptor in port/3ds/source/lba_demokey.c.
#include <dra.h>
#include <lba.h>

// The mod's disc layout, as its own disc build generates it for v1.5.
#ifndef OFF_BIN_MARIA
#define OFF_BIN_MARIA 0xBB9E // BIN/MARIA.BIN (the Saturn Maria)
#endif
#ifndef OFF_BIN_MARIA_SD
#define OFF_BIN_MARIA_SD 0xBC26 // BIN/MARIA_SD.BIN (her JP voice)
#endif
#ifndef OFF_BIN_MARIA_SD_PSP
#define OFF_BIN_MARIA_SD_PSP 0xBC68 // BIN/MARIA_SD_PSP.BIN (PSP dub)
#endif
#ifndef OFF_BIN_MARIA_SD_PS1
#define OFF_BIN_MARIA_SD_PS1 0xBCAA // BIN/MARIA_SD_PS1.BIN (PS1 dub)
#endif
#ifndef OFF_BIN_MARIA2
#define OFF_BIN_MARIA2 0xBD2E // BIN/MARIA2.BIN (the PSP Maria)
#endif
#ifndef OFF_BIN_MARIA2_SD
#define OFF_BIN_MARIA2_SD 0xBD97 // BIN/MARIA2_SD.BIN (her voice)
#endif
#ifndef OFF_BIN_RIH_PSP
#define OFF_BIN_RIH_PSP 0xBF64 // BIN/RIH_PSP.BIN (Richter, PSP dub)
#endif
#ifndef OFF_BIN_JP_SD
#define OFF_BIN_JP_SD 0xC79E // BIN/JP_SD.BIN (the JP dub's banks)
#endif

// MOD_JP_SD_RIH, MOD_JP_SD_MAR2, MOD_MAR_SD_SECTORS and the default OFF_BIN_*
// fallbacks (the "first compile of make disk" cases): the mod's own header. It
// also brings that folder's static helpers (ModJpSfx, ModMarSfxPrio,
// ModRicCostumeApply); nothing here calls them, and cd.c - their only caller -
// is not built, so they are dead in this binary.
#include "cd_mod_files.h"

// ModCharSdLocs() walks these four as an array (&g_LbaSdRihVh, then sd[1]..
// sd[3]), which src/dra/cd.c guarantees by defining them one after another in
// one translation unit. This build compiles with -fdata-sections, so by
// default each would get a section of its own and the linker would order them
// freely - sd[1..3] then landed in unrelated .data. One named section per
// descriptor is not enough either: GCC is free to reorder top-level variables
// at -O. So they share a section here and the file is compiled with
// -fno-toplevel-reorder (port/3ds/CMakeLists.txt), which emits them in
// declaration order. Checked in the linked ELF: the four are 0x10 apart, in
// this order.
#define MOD_CHAR_SD __attribute__((section(".data.sotn3ds_char_sd")))

// The descriptors, exactly as src/dra/cd.c's US block has them: BIN/SD_RIH.VH,
// VB (Richter, vab 1) then BIN/SD_MAR.VH, VB (the prologue's Maria, vab 2).
MOD_CHAR_SD CdFile g_LbaSdRihVh = {0x612D, 19, 0x01020, 1, 1, 0x16, 21};
MOD_CHAR_SD CdFile g_LbaSdRihVb = {0x6130, 17, 0x0E190, 1, 1, 0xFF, 0};
MOD_CHAR_SD CdFile g_LbaSdMarVh = {0x614D, 19, 0x00E20, 2, 2, 0xFF, 23};
MOD_CHAR_SD CdFile g_LbaSdMarVb = {0x614F, 17, 0x0CEA0, 2, 2, 0xFF, 0};

// ModCharSdLocs(): the dub's sectors for those four, and unlink them from the
// stage bank (see the header).
#include "cd_mod_char_sd.h"

// src/dra/cd.c calls this static helper from cd_mod_files.h when the player
// overlay loads; the 3DS static build does not compile cd.c, so expose it for
// src/pc/sim_pc.c. It applies Saturn/PSP Maria sound priorities and puts
// Seiryuu's loop (0x889) on channels 22/23 for Saturn Maria so her dragon can
// release it with SFX_UNUSED_79C.
void Sotn3dsModMarSfxPrio(s32 maria) { ModMarSfxPrio(maria); }
