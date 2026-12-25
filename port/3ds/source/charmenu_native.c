// SPDX-License-Identifier: AGPL-3.0-or-later
// SOTN Ultimate's pause menu for Richter and the Marias, compiled natively.
//
// On the mod's own builds the drawing code (mods/sotn-ultimate/src/menu/
// charmenu.c) is a PS1 overlay appended after ARC_F2.BIN
// (OFF_BIN_CHARMENU, ~24 KB, MOD_CHARMENU_OVL 0x7E): it is read into g_Pix[1..3]
// through the demo-key CD load when the menu opens, and the engine reaches it
// through a table of function pointers that begins with MOD_CHARMENU_MAGIC
// (ModCharMenuBlob, mods/sotn-ultimate/include/game_mod.h).
//
// That cannot work here twice over: the blob is MIPS code and this is an ARM
// build, and the demo-key load path is not compiled in (src/dra/cd.c is
// replaced by psyz + our ISO reader). Neither is a problem, because the reason
// the mod ships the menu as an overlay is PS1 RAM: "DRA has no room for it".
// The 3DS has room. So charmenu.c is compiled into this binary like any other
// source, and the blob table points at its functions directly. The engine code
// is unchanged - it still reads MOD_CHARMENU_BLOB->btnDraw(ctx) - it just
// reads it from RAM we filled at compile time instead of from the disc.
//
// The magic is what gates every call site (MOD_CHARMENU_OK()), so it is set
// here rather than by the loader. ModCharMenuInit() clears it on the mod's
// builds, waiting for the load; patch 0053 makes that one line conditional so
// the native table is never erased.
#include <game.h>

// mods/sotn-ultimate/src/menu/charmenu.c (the menu's drawing, both boxes and
// the status screen)
void CmMain(MenuContext* ctx, s32 x, s32 y);
void CmStats(MenuContext* ctx);
void CmSysDraw(MenuContext* ctx);
void CmSysStep(void);
void CmBtnDraw(MenuContext* ctx);
void CmBtnStep(void);
s32 CmPopDraw(MenuContext* ctx);
void CmCmdDraw(MenuContext* ctx);
void CmCmdStep(void);
void ModExitAskDraw(void* ctx, ModExitAsk* s);
u32 ModExitAskPad(u32 v, u32 tap, u32 now, ModExitAsk* s);

ModCharMenuBlob g_Sotn3dsCharMenuBlob = {
    MOD_CHARMENU_MAGIC,
    CmMain,
    CmStats,
    CmSysDraw,
    CmSysStep,
    CmBtnDraw,
    CmBtnStep,
    CmPopDraw,
    CmCmdDraw,
    CmCmdStep,
    ModExitAskDraw,
    ModExitAskPad,
};
