// SPDX-License-Identifier: AGPL-3.0-or-later
// Native ModResHeader table for the statically-linked v1.6 resident systems.
// Upstream loads these as a PS1 BIN/ULTIMATE.BIN overlay; on 3DS they are
// ordinary C objects (see tools/gen_3ds_sources.py and resident/resident.c).
#include <game.h>

extern void ModResFrame(void);
extern u32 ModPadRead(u32 bios);
extern s32 ModRicMoves(s32 checks, const ModRicApi* api);
extern const ModSoundTrack g_ModSoundTracks[];
extern s32 ModXaLoop(void);
extern s32 ModCredits(s32 op, void* a, void* b);
extern s32 ModResJpSfx(s32 psp);
extern Primitive* ModResHudHearts(Primitive* prim, Primitive* holder);
extern void ModResHearts(void);
extern s32 ModResBalance(void);
extern void ModResStats(MenuContext* ctx);
extern void ModResLevels(void);
extern const char* ModResFrameName(s32 row, s32 v);
extern s32 ModResFileTag(s32 op, void* a, void* p, s32 slot);
extern void ModResMapCell(u8* buf, s32 x, s32 y);
extern void ModResBoot(s32 lba);
extern void ModMainDraw(MenuContext* ctx, s32 x, s32 y);
extern void ModExitSound(MenuContext* ctx);
extern s32 ModOptRows(s32 kind);
extern void ModOptDraw(MenuContext* ctx, s32 kind, s32 row, s32 w, u32 locks);
extern s32 ModOptInput(s32 kind, s32 row, u32 locks);
extern void ModCharBanksApply(void);
extern u32 ModMoviePad(u32 bios);

char g_Sotn3dsSysOptBar[40] = "Game balance and boss versions";

ModResHeader g_Sotn3dsModRes = {
    .magic = MOD_RES_MAGIC,
    .frame = ModResFrame,
    .pad = ModPadRead,
    .ricMoves = ModRicMoves,
    .soundTracks = g_ModSoundTracks,
    .xaLoop = ModXaLoop,
    .credits = ModCredits,
    .jpSfx = ModResJpSfx,
    .hudHearts = ModResHudHearts,
    .hearts = ModResHearts,
    .balance = ModResBalance,
    .stats = ModResStats,
    .levels = ModResLevels,
    .levelFlags = 0,
    .frameName = ModResFrameName,
    .fileTag = ModResFileTag,
    .mapCell = ModResMapCell,
    .boot = ModResBoot,
    .mainDraw = ModMainDraw,
    .exitSound = ModExitSound,
    .optRows = ModOptRows,
    .optDraw = ModOptDraw,
    .optInput = ModOptInput,
    .charBanks = ModCharBanksApply,
    .optScreen = 0,
    .moviePad = ModMoviePad,
};
