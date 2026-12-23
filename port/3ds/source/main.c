// SPDX-License-Identifier: AGPL-3.0-or-later
// First 3DS bring-up target: libctru + PsyZ software rasterizer + NDSP +
// input + a sanity check of sdmc:/3ds/SOTN3DS/game.bin.
#include "3ds_compat.h"
#include <stdio.h>
#include <string.h>

#include <libetc.h>
#include <psyz.h>

extern void MyPadInit(int mode);
extern void Psyz_PadsPoll(void);

#define SECTOR 2352
#define PVD_LBA 16
#define USER_OFFSET 24

static void check_disc(void) {
    const char* path = "sdmc:/3ds/SOTN3DS/game.bin";
    FILE* f = fopen(path, "rb");
    if (!f) {
        printf("game.bin: not found at %s\n", path);
        return;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    unsigned char pvd[8] = {0};
    fseek(f, (long)PVD_LBA * SECTOR + USER_OFFSET, SEEK_SET);
    size_t got = fread(pvd, 1, sizeof(pvd), f);
    fclose(f);
    printf("game.bin: %ld bytes\n", size);
    if (got >= 6 && pvd[0] == 1 && !memcmp(pvd + 1, "CD001", 5)) {
        printf("ISO9660 PVD: OK\n");
    } else {
        printf("ISO9660 PVD: missing (got %u bytes)\n", (unsigned)got);
    }
}

static void draw_test_frame(int frame) {
    // Clear the whole draw area, then a moving 20-pixel band.
    Psyz_GpuWriteGP0(0x02000000 | 0x00102040); // clear, dark blue
    Psyz_GpuWriteGP0(0x00000000);
    Psyz_GpuWriteGP0((240 << 16) | 320);

    const u32 color = 0x00FFFFFF;
    Psyz_GpuWriteGP0(0x02000000 | color);
    Psyz_GpuWriteGP0((u32)((frame * 3 % 240) << 16));
    Psyz_GpuWriteGP0((20 << 16) | 320);

    Psyz_GpuExeque();
    Psyz_VideoVSync(0);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    gfxInitDefault();
    osSetSpeedupEnable(true);
    consoleInit(GFX_BOTTOM, NULL);
    consoleClear();
    printf("SOTN 3DS / PsyZ bring-up\n");
    printf("START exits\n\n");

    check_disc();

    MyPadInit(0);
    if (Psyz_AudioInit() < 0) {
        printf("audio: unavailable (DSP firmware?)\n");
    } else {
        printf("audio: NDSP ready\n");
    }

    int frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        Psyz_PadsPoll();
        draw_test_frame(frame++);
    }

    Psyz_AudioDestroy();
    gfxExit();
    return 0;
}
