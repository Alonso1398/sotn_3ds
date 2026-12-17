// SPDX-License-Identifier: AGPL-3.0-or-later
// Census of the GPU primitive pools, once per second, when perf tracing is on.
//
// Background: the pause menu used to corrupt the next GpuBuffer because
// MenuDrawImg() wrote sprite 512 (MAX_SPRT_COUNT) into it and AddPrim() linked
// that header into the OT (docs/PAUSE_MENU_RESEARCH.md). MenuDrawImg is guarded
// now (patch 0055), but every other drawer in DRA and every pool (gt4, g4, gt3,
// line, tile, sprite, draw modes, env) is unguarded on the PlayStation too.
//
// Rather than pay for a bounds check on every AddPrim, this reads the game's
// own cursor after the frame (g_GpuUsage, reset at the top of the main loop in
// src/dra/42398.c) and only speaks up when a cursor is past its pool: free when
// nothing is wrong, and a hardware report tells us which pool and how far.
#include <game.h>

void Sotn3dsGpuPoolCensus(void) {
    static unsigned last_report;
    extern void Sotn3dsTrace(const char* fmt, ...) __attribute__((weak));
    extern unsigned g_Sotn3dsTFrameCount;
    struct {
        const char* name;
        u32 used;
        u32 max;
    } pools[] = {
        {"sp", g_GpuUsage.sp, MAX_SPRT_COUNT},
        {"gt4", g_GpuUsage.gt4, MAX_POLY_GT4_COUNT},
        {"g4", g_GpuUsage.g4, MAX_POLY_G4_COUNT},
        {"gt3", g_GpuUsage.gt3, MAX_POLY_GT3_COUNT},
        {"line", g_GpuUsage.line, MAX_LINE_G2_COUNT},
        {"sp16", g_GpuUsage.sp16, MAXSPRT16},
        {"tile", g_GpuUsage.tile, MAX_TILE_COUNT},
        {"dm", g_GpuUsage.drawModes, MAX_DRAW_MODES},
        {"env", g_GpuUsage.env, MAX_ENV_COUNT},
    };
    for (unsigned i = 0; i < sizeof(pools) / sizeof(pools[0]); i++) {
        if (pools[i].max == 0 || pools[i].used <= pools[i].max) {
            continue;
        }
        if (last_report == g_Sotn3dsTFrameCount) {
            return;
        }
        last_report = g_Sotn3dsTFrameCount;
        if (Sotn3dsTrace) {
            Sotn3dsTrace("GPU POOL OVERFLOW %s=%u max=%u", pools[i].name,
                         (unsigned)pools[i].used, (unsigned)pools[i].max);
        }
        return;
    }
}

static unsigned stuck6_frames;
// Engine/menu step transitions, traced when perf tracing is on (perf.txt):
// a pause that cannot resume shows exactly which MENU_STEP_* it stopped in
// (Engine_Menu=2; exit steps 3..13; MENU_STEP_RETURN_TO_GAMEPLAY=14).
void Sotn3dsGpuTraceState(void) {
    static u32 last_eng = 0xFFFFFFFFu, last_menu = 0xFFFFFFFFu;
    extern u32 g_GameEngineStep, g_MenuStep;
    extern void Sotn3dsTrace(const char* fmt, ...) __attribute__((weak));
    u32 eng = g_GameEngineStep, menu = g_MenuStep;
    if (eng == last_eng && menu == last_menu) return;
    last_eng = eng; last_menu = menu;
    if (Sotn3dsTrace) Sotn3dsTrace("STATE eng=%u menu=%u", (unsigned)eng, (unsigned)menu);
    stuck6_frames = 0;
}

// (declared above the trace function)
// TEMP-DIAG: when the menu sits in MENU_STEP_EXIT_6 (engine 2), report once a
// second what it is waiting on: pending gfx loads (func_800EB720) and g_CdStep.
void Sotn3dsMenuStuckProbe(void) {
    extern u32 g_GameEngineStep, g_MenuStep, g_CdStep;
    extern GfxLoad g_GfxLoad[0x10];
    extern void Sotn3dsTrace(const char* fmt, ...) __attribute__((weak));
    if (!(g_GameEngineStep == 2 && g_MenuStep == 6)) {
        stuck6_frames = 0;
        return;
    }
    if (++stuck6_frames < 60 || (stuck6_frames % 60) != 0) {
        return;
    }
    if (!Sotn3dsTrace) return;
    u32 mask = 0;
    int n = 0;
    const void* first_next = 0;
    u32 first_xy = 0;
    u32 first_kind = 0;
    for (int i = 0; i < 0x10; i++) {
        if (g_GfxLoad[i].kind) {
            mask |= 1u << i;
            n++;
            if (!first_next) {
                first_next = g_GfxLoad[i].next;
                first_kind = g_GfxLoad[i].kind;
                if (g_GfxLoad[i].next)
                    first_xy = (u32)((unsigned long*)g_GfxLoad[i].next)[0] & 0xFFFF;
            }
        }
    }
    Sotn3dsTrace("STUCK6 pending=%d mask=%x firstkind=%u firstxy=%x cdstep=%u",
                 n, (unsigned)mask, (unsigned)first_kind, (unsigned)first_xy,
                 (unsigned)g_CdStep);
}
