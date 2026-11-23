// SPDX-License-Identifier: AGPL-3.0-or-later
// 3DS entry point for the native SOTN game target.
#include "3ds_compat.h"
#include <stdio.h>
#include <unistd.h>
#include <psyz.h>
#include "pc.h"
#include "iso_3ds.h"

// The HOME menu close path: the game loop does not poll the quit flag,
// so the PsyZ presenter calls this when APT says the app must close.
void Sotn3dsQuit(void) {
    static int quitting;
    if (quitting) {
        return;
    }
    quitting = 1;
    printf("closing...\n");
    fflush(stdout);
    Psyz_AudioDestroy();
    gfxExit();
    exit(0);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

#if defined(SOTN3DS_GPU)
    // C3D/citro2d render targets expect the normal BGR8 framebuffer.
    gfxInitDefault();
    // Stereo is decided per frame by the slider (osGet3DSliderState); the
    // right-eye render target only exists if 3D mode was on at init, so it
    // stays enabled. Slider at 0 = one pass, as before. See docs/STEREO3D_RESEARCH.md
    gfxSet3D(true);
#else
    // The software presenter writes RGB565; keep the bottom BGR8 for the
    // libctru console.
    gfxInit(GSP_RGB565_OES, GSP_BGR8_OES, false);
    gfxSet3D(false);
#endif
    osSetSpeedupEnable(true);
    // Reserve CPU time on the system core so the audio thread can live on
    // core 1 instead of competing with the game on core 0. 30 is the ONLY
    // value this firmware accepts: both 60 and 80 hard-freeze the system
    // minutes in. Do not retry other values.
    if (R_FAILED(APT_SetAppCpuTimeLimit(30))) {
        printf("warning: APT_SetAppCpuTimeLimit failed; audio stays on core 0\n");
    }
#if defined(SOTN3DS_GPU)
    // The bottom screen is the minimap in this build, so libctru's console
    // cannot own it (its framebuffer/format fighting showed up as stripes).
    // Boot messages go to the SD trace log instead.
    {
        extern void Sotn3dsTrace(const char* fmt, ...);
        Sotn3dsTrace("boot: SOTN 3DS native port (New 3DS speedup enabled)");
        Sotn3dsTrace("boot: data sdmc:/3ds/sotn/game.bin (ISO9660)");
        Sotn3dsTrace("boot: START + SELECT quits when the game returns");
    }
#else
    consoleInit(GFX_BOTTOM, NULL);
    consoleClear();
    printf("SOTN 3DS native port (New 3DS speedup enabled)\n");
    printf("data: sdmc:/3ds/sotn/game.bin (ISO9660)\n");
    printf("START + SELECT: quit when the game returns\n\n");
#endif

    if (chdir("sdmc:/3ds/sotn") != 0) {
#if defined(SOTN3DS_GPU)
        {
            extern void Sotn3dsTrace(const char* fmt, ...);
            Sotn3dsTrace("boot: ERROR cannot chdir to sdmc:/3ds/sotn");
        }
#else
        printf("error: cannot chdir to sdmc:/3ds/sotn\n");
        printf("stage the data with the builder first.\n");
#endif
        gfxExit();
        return 1;
    }

    if (!Sotn3dsIsoInit("sdmc:/3ds/sotn/game.bin")) {
        printf("error: cannot mount sdmc:/3ds/sotn/game.bin\n");
        gfxExit();
        return 1;
    }

#if defined(SOTN3DS_GPU)
    extern void Sotn3dsGpuInit(void);
    Sotn3dsGpuInit();
#endif
    printf("audio backend: %s\n",
           Psyz_AudioInit() == 0 ? "ready" : "unavailable");
    fflush(stdout);


    struct InitGameParams params = {0};
    params.diskPath = "sdmc:/3ds/sotn/game.cue";
    params.stage = -1;
    params.player = -1;
    params.demo = -1;
    params.scale = 1;
    if (!InitGame(&params)) {
#if defined(SOTN3DS_GPU)
        {
            extern void Sotn3dsTrace(const char* fmt, ...);
            Sotn3dsTrace("boot: ERROR InitGame failed");
        }
#else
        printf("error: InitGame failed\n");
#endif
        gfxExit();
        return 1;
    }
    MainGame();
    ResetGame();
    Psyz_AudioDestroy();
    gfxExit();
    return 0;
}
