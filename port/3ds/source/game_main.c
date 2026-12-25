// SPDX-License-Identifier: AGPL-3.0-or-later
// 3DS entry point for the native SOTN game target.
#include "3ds_compat.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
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

// Dev boot hook: sdmc:/3ds/SOTN3DS/boot.txt skips the SEL menus and starts
// directly in a stage. It exists so the emulator can reach gameplay at all -
// there is no synthetic input for SEL's file select (docs/EMULATOR_TESTING.md)
// - which is what reproducing a gameplay-only bug needs (docs/PAUSE_MENU_-
// RESEARCH.md). The player's install has no such file, and without it every
// field stays -1, which is the normal SEL boot.
//
//   stage=0x41        STAGE_NO3
//   player=1          0 Alucard, 1 Richter, 2 Maria (PLAYER_*)
//   demo=0x41         play a stage's attract demo instead of the stage
//   spawn=rnz1-big    spawn point name (src/pc/spawn_point.c; e.g. top-big /
//                     rtop-big = Castle Keep big room, nz1-big / rnz1-big =
//                     Clock Tower big room)
//
// "#" starts a comment; unknown keys are ignored.
static void ReadBootHook(struct InitGameParams* params) {
    static char spawn[64];
    FILE* f = fopen("sdmc:/3ds/SOTN3DS/boot.txt", "r");
    char line[128];

    if (!f) {
        return;
    }
    while (fgets(line, sizeof(line), f)) {
        char* eq = strchr(line, '=');
        char* key = line;
        long value;

        while (*key == ' ' || *key == '\t') {
            key++;
        }
        if (*key == '#' || !eq) {
            continue;
        }
        *eq = 0;
        value = strtol(eq + 1, NULL, 0);
        if (!strncmp(key, "spawn", 5)) {
            size_t n;
            strncpy(spawn, eq + 1, sizeof(spawn) - 1);
            spawn[sizeof(spawn) - 1] = 0;
            n = strlen(spawn);
            while (n > 0 && (spawn[n - 1] == '\n' || spawn[n - 1] == '\r' ||
                             spawn[n - 1] == ' ' || spawn[n - 1] == '\t')) {
                spawn[--n] = 0;
            }
            params->spawnPoint = spawn;
            continue;
        }
        if (!strncmp(key, "stage", 5)) {
            params->stage = (int)value;
        } else if (!strncmp(key, "player", 6)) {
            params->player = (int)value;
        } else if (!strncmp(key, "demo", 4)) {
            params->demo = (int)value;
        }
    }
    fclose(f);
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
        Sotn3dsTrace("boot: data sdmc:/3ds/SOTN3DS/game.bin (ISO9660)");
        Sotn3dsTrace("boot: START + SELECT quits when the game returns");
    }
#else
    consoleInit(GFX_BOTTOM, NULL);
    consoleClear();
    printf("SOTN 3DS native port (New 3DS speedup enabled)\n");
    printf("data: sdmc:/3ds/SOTN3DS/game.bin (ISO9660)\n");
    printf("START + SELECT: quit when the game returns\n\n");
#endif

    if (chdir("sdmc:/3ds/SOTN3DS") != 0) {
#if defined(SOTN3DS_GPU)
        {
            extern void Sotn3dsTrace(const char* fmt, ...);
            Sotn3dsTrace("boot: ERROR cannot chdir to sdmc:/3ds/SOTN3DS");
        }
#else
        printf("error: cannot chdir to sdmc:/3ds/SOTN3DS\n");
        printf("stage the data with the builder first.\n");
#endif
        gfxExit();
        return 1;
    }

    if (!Sotn3dsIsoInit("sdmc:/3ds/SOTN3DS/game.bin")) {
        printf("error: cannot mount sdmc:/3ds/SOTN3DS/game.bin\n");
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
    // The ISO9660 loader above already mounted game.bin, so use it directly as
    // the single-track disc. This also avoids a stale game.cue (for example one
    // still naming the original .bin) silently breaking CD/XA audio; a cue is
    // only a fallback for unusual layouts.
    params.diskPath = "sdmc:/3ds/SOTN3DS/game.bin";
    if (Psyz_CdSetDiskPath(params.diskPath) < 0) {
        params.diskPath = "sdmc:/3ds/SOTN3DS/game.cue";
        if (Psyz_CdSetDiskPath(params.diskPath) < 0) {
            printf("warning: could not load game.bin or game.cue; audio disabled\n");
        }
    }
    params.stage = -1;
    params.player = -1;
    params.demo = -1;
    params.scale = 1;
    ReadBootHook(&params);
    if (params.stage >= 0 || params.demo >= 0) {
        extern void Sotn3dsTrace(const char* fmt, ...);
        Sotn3dsTrace("boot: hook stage=%d player=%d demo=%d", params.stage,
                     params.player, params.demo);
    }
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
