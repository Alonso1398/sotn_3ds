// SPDX-License-Identifier: AGPL-3.0-or-later
// Bring-up target for the citro3d/C2D path. This is not the game renderer:
// it validates GPU initialization, top-screen render targets, colour output,
// triangle/rect drawing and frame pacing before the PS1 primitive backend is
// wired in.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include "checker_t3x.h"

static C3D_RenderTarget* top;
static C3D_Tex checker_tex;
static C2D_Image checker_img;
static C3D_Tex dyn_tex;
static C2D_Image dyn_img;
static Tex3DS_SubTexture dyn_sub;
static u32 dyn_src[256 * 256];
static u32 dyn_tiled[256 * 256];
static u16 ps1_vram[1024 * 512];
static u32 ps1_page[256 * 256];
static C3D_Tex ps1_tex;
static C2D_Image ps1_img;
static Tex3DS_SubTexture ps1_sub;

static u16 ps1_sample(int u, int v, u16 tpage, u16 clut) {
    int tx = (tpage & 0xf) * 64;
    int ty = ((tpage >> 4) & 1) * 256 + v;
    int depth = (tpage >> 7) & 3;
    if (depth == 0) {
        u16 packed = ps1_vram[ty * 1024 + ((tx + u / 4) & 1023)];
        int index = (packed >> ((u & 3) * 4)) & 15;
        int cx = ((clut & 0x3f) * 16 + index) & 1023;
        int cy = (clut >> 6) & 511;
        return ps1_vram[cy * 1024 + cx];
    }
    if (depth == 1) {
        u16 packed = ps1_vram[ty * 1024 + ((tx + u / 2) & 1023)];
        int index = (packed >> ((u & 1) * 8)) & 255;
        int cx = ((clut & 0x3f) * 16 + index) & 1023;
        int cy = (clut >> 6) & 511;
        return ps1_vram[cy * 1024 + cx];
    }
    return ps1_vram[ty * 1024 + ((tx + u) & 1023)];
}

static u32 ps1_to_abgr8(u16 c) {
    u8 r = (u8)((c & 31) << 3);
    u8 g = (u8)(((c >> 5) & 31) << 3);
    u8 b = (u8)(((c >> 10) & 31) << 3);
    u8 a = (c & 0x8000) ? 0x00 : 0xFF;
    // C3D_RGBA8 expects bytes A,B,G,R in memory; on little-endian this is
    // the u32 value R<<24 | G<<16 | B<<8 | A.
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | a;
}

// Convert a linear ABGR8 image into the PICA200 8x8-tile layout.
static void tile_abgr8(u32* dst, const u32* src, int w, int h) {
    int out = 0;
    for (int ty = 0; ty < h; ty += 8) {
        for (int tx = 0; tx < w; tx += 8) {
            for (int y = 0; y < 8; y++) {
                for (int x = 0; x < 8; x++) {
                    dst[out++] = src[(ty + y) * w + tx + x];
                }
            }
        }
    }
}

static void draw_frame(int frame) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C2D_TargetClear(top, C2D_Color32(0x10, 0x10, 0x20, 0xFF));
    C2D_SceneBegin(top);

    // Background bands.
    for (int i = 0; i < 8; i++) {
        C2D_DrawRectSolid(0, i * 30, 0, 400, 30,
                          C2D_Color32(i * 24, 64, 255 - i * 24, 255));
    }

    // Moving quad.
    int x = (frame * 3) % 360;
    C2D_DrawRectSolid(x, 90, 0, 40, 40, C2D_Color32(0xF8, 0x1F, 0xF8, 0xFF));
    C2D_DrawTriangle(200, 40, C2D_Color32(0xFF, 0x00, 0x00, 0xFF), 360, 200,
                     C2D_Color32(0x00, 0xFF, 0x00, 0xFF), 40, 200,
                     C2D_Color32(0x00, 0x00, 0xFF, 0xFF), 0.0f);
    C2D_DrawImageAt(checker_img, 100, 40, 0, NULL, 1.0f, 1.0f);
    C2D_DrawImageAt(dyn_img, 20, 100, 0, NULL, 0.5f, 0.5f);
    C2D_DrawImageAt(ps1_img, 270, 100, 0, NULL, 0.5f, 0.5f);

    C2D_Flush();
    C3D_FrameEnd(0);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    // citro2d/citro3d expect the normal BGR8 framebuffer; the game
    // presenter separately opts into RGB565.
    gfxInitDefault();
    gfxSet3D(false);
    consoleInit(GFX_BOTTOM, NULL);
    consoleClear();
    printf("SOTN3DS citro3d bring-up\n");
    printf("Top: GPU rects + triangle\n");
    printf("START: exit\n");

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    C2D_Prepare();
    top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    {
        Tex3DS_Texture t3x = Tex3DS_TextureImport(
            checker_t3x, checker_t3x_size, &checker_tex, NULL, false);
        if (!t3x) {
            printf("texture import failed\n");
            return 1;
        }
        checker_img.tex = &checker_tex;
        checker_img.subtex = Tex3DS_GetSubTexture(t3x, 0);
        printf("texture: %ux%u\n", checker_img.subtex->width,
               checker_img.subtex->height);
    }

    // Dynamic CPU texture: ABGR8, 8x8 tiled. Four quadrants plus a
    // diagonal should make any layout error immediately obvious.
    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
            u8 r = (x < 128) ? 0xFF : 0x00;
            u8 g = (y < 128) ? 0xFF : 0x00;
            u8 b = ((x + y) & 16) ? 0xFF : 0x00;
            u32 abgr = ((u32)r << 24) | ((u32)g << 16) |
                       ((u32)b << 8) | 0xFFu;
            dyn_src[y * 256 + x] = abgr;
        }
    }
    tile_abgr8(dyn_tiled, dyn_src, 256, 256);
    C3D_TexInit(&dyn_tex, 256, 256, GPU_RGBA8);
    C3D_TexUpload(&dyn_tex, dyn_tiled);
    C3D_TexSetFilter(&dyn_tex, GPU_NEAREST, GPU_NEAREST);
    dyn_sub = (Tex3DS_SubTexture){256, 256, 0.0f, 0.0f, 1.0f, 1.0f};
    dyn_img.tex = &dyn_tex;
    dyn_img.subtex = &dyn_sub;
    printf("dynamic texture: 256x256 tiled\n");

    // PS1 4-bit page at VRAM (256,0), 16-colour CLUT at (0,0).
    for (int i = 0; i < 16; i++) {
        ps1_vram[i] = (u16)(((i * 2) & 31) | (((i * 3) & 31) << 5) |
                            (((i * 5) & 31) << 10));
    }
    for (int v = 0; v < 256; v++) {
        for (int u = 0; u < 256; u++) {
            int idx = ((u / 16) + (v / 16)) & 15;
            u16* word = &ps1_vram[v * 1024 + 256 + u / 4];
            *word = (u16)((*word & ~(15 << ((u & 3) * 4))) |
                          (idx << ((u & 3) * 4)));
        }
    }
    for (int v = 0; v < 256; v++) {
        for (int u = 0; u < 256; u++) {
            ps1_page[v * 256 + u] =
                ps1_to_abgr8(ps1_sample(u, v, 4, 0));
        }
    }
    tile_abgr8(dyn_tiled, ps1_page, 256, 256);
    C3D_TexInit(&ps1_tex, 256, 256, GPU_RGBA8);
    C3D_TexUpload(&ps1_tex, dyn_tiled);
    C3D_TexSetFilter(&ps1_tex, GPU_NEAREST, GPU_NEAREST);
    ps1_sub = (Tex3DS_SubTexture){256, 256, 0.0f, 0.0f, 1.0f, 1.0f};
    ps1_img.tex = &ps1_tex;
    ps1_img.subtex = &ps1_sub;
    printf("PS1 4-bit CLUT page: 256x256\n");

    int frame = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        draw_frame(frame++);
    }

    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
