// SPDX-License-Identifier: AGPL-3.0-or-later
// Standalone C3D-only shader/texture test. No C2D drawing, no PS1 page.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include "vshader_shbin.h"


static u16 ps1_vram[1024 * 512];
static u32 ps1_page[256 * 256];
static u32 ps1_tiled[256 * 256];

static u16 ps1_sample(int u, int v, u16 tpage, u16 clut) {
    int tx = (tpage & 0xf) * 64;
    int ty = ((tpage >> 4) & 1) * 256 + v;
    int depth = (tpage >> 7) & 3;
    if (depth == 0) {
        u16 packed = ps1_vram[ty * 1024 + ((tx + u / 4) & 1023)];
        int index = (packed >> ((u & 3) * 4)) & 15;
        return ps1_vram[(((clut >> 6) & 511) * 1024) +
                        (((clut & 0x3f) * 16 + index) & 1023)];
    }
    if (depth == 1) {
        u16 packed = ps1_vram[ty * 1024 + ((tx + u / 2) & 1023)];
        int index = (packed >> ((u & 1) * 8)) & 255;
        return ps1_vram[(((clut >> 6) & 511) * 1024) +
                        (((clut & 0x3f) * 16 + index) & 1023)];
    }
    return ps1_vram[ty * 1024 + ((tx + u) & 1023)];
}

static u32 ps1_to_rgba8(u16 c) {
    u8 r = (u8)((c & 31) << 3);
    u8 g = (u8)(((c >> 5) & 31) << 3);
    u8 b = (u8)(((c >> 10) & 31) << 3);
    u8 a = (c & 0x8000) ? 0x00 : 0xFF;
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | a;
}

static void tile_rgba8(u32* dst, const u32* src) {
    int out = 0;
    for (int ty = 0; ty < 256; ty += 8) {
        for (int tx = 0; tx < 256; tx += 8) {
            for (int y = 0; y < 8; y++) {
                for (int x = 0; x < 8; x++) {
                    dst[out++] = src[(ty + y) * 256 + tx + x];
                }
            }
        }
    }
}

typedef struct {
    float x, y, z, w;
    float u, v;
    float r, g, b, a;
} Vtx;

static C3D_RenderTarget* target;
static C3D_Tex texture;
static DVLB_s* dvlb;
static shaderProgram_s program;
static C3D_AttrInfo attr;
static C3D_BufInfo buf;
static Vtx* verts;

static void draw(void) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C3D_FrameDrawOn(target);
    C3D_RenderTargetClear(target, C3D_CLEAR_ALL, C2D_Color32(0, 0, 32, 255), 0);

    C3D_BindProgram(&program);
    C3D_SetAttrInfo(&attr);
    C3D_SetBufInfo(&buf);
    C3D_TexBind(0, &texture);

    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);

    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                   GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                   GPU_ONE_MINUS_SRC_ALPHA);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_CullFace(GPU_CULL_NONE);
    C3D_DrawArrays(GPU_TRIANGLES, 0, 6);
    C3D_FrameEnd(0);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;

    gfxInitDefault();
    gfxSet3D(false);
    consoleInit(GFX_BOTTOM, NULL);
    consoleClear();
    printf("SOTN3DS C3D-only quad test\n");
    printf("START: exit\n");

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    target = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);

    // PS1 4-bit page at VRAM (256,0), CLUT at (0,0).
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
            ps1_page[v * 256 + u] = ps1_to_rgba8(ps1_sample(u, v, 4, 0));
        }
    }
    tile_rgba8(ps1_tiled, ps1_page);
    C3D_TexInit(&texture, 256, 256, GPU_RGBA8);
    C3D_TexUpload(&texture, ps1_tiled);
    C3D_TexSetFilter(&texture, GPU_NEAREST, GPU_NEAREST);

    dvlb = DVLB_ParseFile((u32*)vshader_shbin, vshader_shbin_size);
    if (!dvlb) {
        printf("shader parse failed\n");
        return 1;
    }
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &dvlb->DVLE[0]);

    AttrInfo_Init(&attr);
    AttrInfo_AddLoader(&attr, 0, GPU_FLOAT, 4);
    AttrInfo_AddLoader(&attr, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(&attr, 2, GPU_FLOAT, 4);
    verts = linearAlloc(6 * sizeof(Vtx));
    if (!verts) {
        printf("vertex alloc failed\n");
        return 1;
    }
    BufInfo_Init(&buf);
    BufInfo_Add(&buf, verts, sizeof(Vtx), 3, 0x210);

    static const float px[4] = {40, 360, 360, 40};
    static const float py[4] = {40, 40, 200, 200};
    static const float uu[4] = {0.0f, 1.0f, 1.0f, 0.0f};
    static const float vv[4] = {0.0f, 0.0f, 1.0f, 1.0f};
    static const int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; i++) {
        int k = idx[i];
        Vtx* v = &verts[i];
        v->x = px[k] / 200.0f - 1.0f;
        v->y = 1.0f - py[k] / 120.0f;
        v->z = 0.0f;
        v->w = 1.0f;
        v->u = uu[k];
        v->v = vv[k];
        v->r = v->g = v->b = v->a = 1.0f;
    }
    DSP_FlushDataCache(verts, 6 * sizeof(Vtx));
    printf("C3D quad ready\n");

    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) {
            break;
        }
        draw();
    }

    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
