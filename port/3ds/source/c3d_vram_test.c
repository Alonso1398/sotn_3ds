// SPDX-License-Identifier: AGPL-3.0-or-later
// Milestone 1: full PS1 VRAM texture through C3D.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include "vshader_shbin.h"
#include "ps1_tile.h"

#define VRAM_W 1024
#define VRAM_H 512

typedef struct {
    float x, y, z, w;
    float u, v;
    float r, g, b, a;
} Vtx;

static C3D_RenderTarget* target;
static C3D_Tex vram_tex;
static C3D_Tex small_tex;
static int vram_ok;
static int small_ok;
static C3D_BufInfo small_buf;
static Vtx* small_verts;
static DVLB_s* dvlb;
static shaderProgram_s program;
static C3D_AttrInfo attr;
static C3D_BufInfo buf;
static Vtx* verts;

static u16 vram[VRAM_W * VRAM_H];
static u32 linear[VRAM_W * VRAM_H];
static u32 tiled[VRAM_W * VRAM_H];

static u32 ps1_rgba8(u16 c) {
    u8 r = (u8)((c & 31) << 3);
    u8 g = (u8)(((c >> 5) & 31) << 3);
    u8 b = (u8)(((c >> 10) & 31) << 3);
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | 0xFF;
}

static void draw(void) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C3D_FrameDrawOn(target);
    C3D_RenderTargetClear(target, C3D_CLEAR_ALL, 0xFF000000, 0);
    C3D_BindProgram(&program);
    C3D_SetAttrInfo(&attr);
    C3D_SetBufInfo(&buf);
    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                   GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                   GPU_ONE_MINUS_SRC_ALPHA);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_CullFace(GPU_CULL_NONE);
    if (vram_ok) {
        C3D_TexBind(0, &vram_tex);
        C3D_SetBufInfo(&buf);
        C3D_DrawArrays(GPU_TRIANGLES, 0, 6);
    }
    if (small_ok) {
        C3D_TexBind(0, &small_tex);
        C3D_SetBufInfo(&small_buf);
        C3D_DrawArrays(GPU_TRIANGLES, 0, 6);
    }
    C3D_FrameEnd(0);
}

int main(int argc, char** argv) {
    (void)argc;
    (void)argv;
    gfxInitDefault();
    gfxSet3D(false);
    consoleInit(GFX_BOTTOM, NULL);
    consoleClear();
    printf("C3D VRAM texture test\n");
    printf("1024x512 PS1 VRAM\n");
    printf("START: exit\n");

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    target = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);

    // Fill a recognisable 16-bit PS1 VRAM pattern.
    for (int y = 0; y < VRAM_H; y++) {
        for (int x = 0; x < VRAM_W; x++) {
            u16 c;
            if (y < 240 && x < 256) {
                c = (u16)(((x / 16) & 1) ? 0x7C00 : 0x03E0);
            } else if (x < 256) {
                c = (u16)(((y / 16) & 1) ? 0x7FFF : 0x001F);
            } else {
                c = (u16)(x ^ y);
            }
            vram[y * VRAM_W + x] = c;
        }
    }
    for (int i = 0; i < VRAM_W * VRAM_H; i++) {
        linear[i] = ps1_rgba8(vram[i]);
    }
    ps1_tile_rgba8(tiled, linear, VRAM_W, VRAM_H);
    vram_ok = C3D_TexInit(&vram_tex, VRAM_W, VRAM_H, GPU_RGBA8);
    printf("vram tex init=%d (%dx%d)\n", vram_ok, VRAM_W, VRAM_H);
    if (vram_ok) {
        C3D_TexUpload(&vram_tex, tiled);
        C3D_TexSetFilter(&vram_tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&vram_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    }
    // Also upload the same top-left 256x256 region as a small reference.
    static u32 small_linear[256 * 256];
    static u32 small_tiled[256 * 256];
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++)
            small_linear[y * 256 + x] = linear[y * VRAM_W + x];
    ps1_tile_rgba8(small_tiled, small_linear, 256, 256);
    small_ok = C3D_TexInit(&small_tex, 256, 256, GPU_RGBA8);
    printf("small tex init=%d\n", small_ok);
    if (small_ok) {
        C3D_TexUpload(&small_tex, small_tiled);
        C3D_TexSetFilter(&small_tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&small_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    }

    dvlb = DVLB_ParseFile((u32*)vshader_shbin, vshader_shbin_size);
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &dvlb->DVLE[0]);
    AttrInfo_Init(&attr);
    AttrInfo_AddLoader(&attr, 0, GPU_FLOAT, 4);
    AttrInfo_AddLoader(&attr, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(&attr, 2, GPU_FLOAT, 4);
    verts = linearAlloc(6 * sizeof(Vtx));
    BufInfo_Init(&buf);
    BufInfo_Add(&buf, verts, sizeof(Vtx), 3, 0x210);
    small_verts = linearAlloc(6 * sizeof(Vtx));
    BufInfo_Init(&small_buf);
    BufInfo_Add(&small_buf, small_verts, sizeof(Vtx), 3, 0x210);
    {
        float sx[4] = {300, 380, 380, 300};
        float sy[4] = {10, 10, 90, 90};
        float su[4] = {0, 1, 1, 0};
        float sv[4] = {0, 0, 1, 1};
        int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int i = 0; i < 6; i++) {
            int k = idx[i];
            Vtx* v = &small_verts[i];
            v->x = sx[k] / 200.0f - 1.0f;
            v->y = 1.0f - sy[k] / 120.0f;
            v->z = 0; v->w = 1;
            v->u = su[k]; v->v = sv[k];
            v->r = v->g = v->b = v->a = 1.0f;
        }
        DSP_FlushDataCache(small_verts, sizeof(small_verts));
    }

    // Draw the 256x240 PS1 display area as a centered 320x240 quad.
    float px[4] = {40, 360, 360, 40};
    float py[4] = {0, 0, 240, 240};
    float uu[4] = {0, 256.0f / VRAM_W, 256.0f / VRAM_W, 0};
    float vv[4] = {240.0f / VRAM_H, 240.0f / VRAM_H, 0, 0};
    int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; i++) {
        int k = idx[i];
        Vtx* v = &verts[i];
        v->x = px[k] / 200.0f - 1.0f;
        v->y = 1.0f - py[k] / 120.0f;
        v->z = 0;
        v->w = 1;
        v->u = uu[k];
        v->v = vv[k];
        v->r = v->g = v->b = v->a = 1.0f;
    }
    DSP_FlushDataCache(verts, 6 * sizeof(Vtx));

    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        draw();
    }
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
