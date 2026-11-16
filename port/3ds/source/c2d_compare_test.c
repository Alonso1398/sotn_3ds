// SPDX-License-Identifier: AGPL-3.0-or-later
// C2D-only comparison: static tex3ds vs dynamic tiled checker.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include "ps1_tile.h"
#include "checker128_t3x.h"

static C3D_Tex static_tex, dynamic_tex;
static C2D_Image static_img, dynamic_img;
static Tex3DS_SubTexture dynamic_sub;

static u32 pack(u8 r, u8 g, u8 b, u8 a) {
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | a;
}

static void fill(u32* dst) {
    for (int y = 0; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
            u8 r = 0, g = 255, b = 0;
            if (((x / 16) + (y / 16)) & 1) { r = 255; g = 0; b = 0; }
            if (x < 16 && y < 16) { r = 0; g = 0; b = 255; }
            if (x >= 112 && y < 16) { r = 255; g = 0; b = 255; }
            if (x < 16 && y >= 112) { r = 0; g = 255; b = 255; }
            if (x >= 112 && y >= 112) { r = 255; g = 255; b = 0; }
            if (x == y) { r = 255; g = 255; b = 255; }
            dst[y * 128 + x] = pack(r, g, b, 255);
        }
    }
}

int main(void) {
    gfxInitDefault();
    gfxSet3D(false);
    consoleInit(GFX_BOTTOM, NULL);
    consoleClear();
    printf("C2D static vs dynamic\nSTART: exit\n");

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    C3D_RenderTarget* top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);

    Tex3DS_Texture t3x = Tex3DS_TextureImport(
        checker128_t3x, checker128_t3x_size, &static_tex, NULL, false);
    if (!t3x) { printf("static import failed\n"); return 1; }
    static_img.tex = &static_tex;
    static_img.subtex = Tex3DS_GetSubTexture(t3x, 0);

    static u32 linear[128 * 128], tiled[128 * 128];
    fill(linear);
    ps1_tile_rgba8(tiled, linear, 128, 128);
    int ok = C3D_TexInit(&dynamic_tex, 128, 128, GPU_RGBA8);
    printf("dynamic init=%d\n", ok);
    if (ok) {
        C3D_TexUpload(&dynamic_tex, tiled);
        C3D_TexSetFilter(&dynamic_tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&dynamic_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        dynamic_sub = *static_img.subtex;
        dynamic_img.tex = &dynamic_tex;
        dynamic_img.subtex = &dynamic_sub;
        printf("static sub: %u,%u uv=(%.2f,%.2f)-(%.2f,%.2f)\n",
               dynamic_sub.width, dynamic_sub.height, dynamic_sub.left,
               dynamic_sub.top, dynamic_sub.right, dynamic_sub.bottom);
    }

    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        C3D_FrameBegin(0);
        C2D_TargetClear(top, C2D_Color32(20, 20, 40, 255));
        C2D_SceneBegin(top);
        C2D_DrawImageAt(static_img, 10, 10, 0, NULL, 1.5f, 1.5f);
        if (ok) {
            C2D_DrawImageAt(dynamic_img, 210, 10, 0, NULL, 1.5f, 1.5f);
        }
        C2D_Flush();
        C3D_FrameEnd(0);
    }
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
