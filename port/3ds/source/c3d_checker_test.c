// SPDX-License-Identifier: AGPL-3.0-or-later
// Minimal dynamic checker test: one 256x256 texture, one quad.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include "vshader_shbin.h"
#include "ps1_tile.h"

typedef struct { float x, y, z, w, u, v, r, g, b, a; } Vtx;

static C3D_RenderTarget* target;
static C3D_Tex tex;
static DVLB_s* dvlb;
static shaderProgram_s program;
static C3D_AttrInfo attr;
static C3D_BufInfo buf;
static Vtx* verts;
static u32 linear[256 * 256];
static u32 tiled[256 * 256];

static u32 abgr(u8 r, u8 g, u8 b, u8 a) {
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | a;
}

int main(void) {
    gfxInitDefault();
    gfxSet3D(false);
    consoleInit(GFX_BOTTOM, NULL);
    consoleClear();
    printf("C3D dynamic checker test\nSTART: exit\n");

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    target = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);

    for (int y = 0; y < 256; y++) {
        for (int x = 0; x < 256; x++) {
            u8 r = 255, g = 0, b = 0;
            if (((x / 16) + (y / 16)) & 1) {
                r = 0; g = 255; b = 0;
            }
            if (x < 32 && y < 32) { r = 0; g = 0; b = 255; }
            if (x >= 224 && y < 32) { r = 255; g = 0; b = 255; }
            if (x < 32 && y >= 224) { r = 0; g = 255; b = 255; }
            if (x >= 224 && y >= 224) { r = 255; g = 255; b = 0; }
            if (x == y) { r = 255; g = 255; b = 255; }
            linear[y * 256 + x] = abgr(r, g, b, 255);
        }
    }
    ps1_tile_rgba8(tiled, linear, 256, 256);
    int ok = C3D_TexInit(&tex, 256, 256, GPU_RGBA8);
    printf("tex init=%d\n", ok);
    if (ok) {
        C3D_TexUpload(&tex, tiled);
        C3D_TexSetFilter(&tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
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

    float px[4] = {40, 360, 360, 40};
    float py[4] = {0, 0, 240, 240};
    float uu[4] = {0, 1, 1, 0};
    float vv[4] = {1, 1, 0, 0};
    int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; i++) {
        int k = idx[i];
        Vtx* v = &verts[i];
        int tw = target->frameBuf.width;
        int th = target->frameBuf.height;
        if (tw < th) {
            v->x = 1.0f - py[k] / (tw * 0.5f);
            v->y = 1.0f - px[k] / (th * 0.5f);
        } else {
            v->x = px[k] / (tw * 0.5f) - 1.0f;
            v->y = 1.0f - py[k] / (th * 0.5f);
        }
        v->z = 0; v->w = 1;
        v->u = uu[k]; v->v = vv[k];
        v->r = v->g = v->b = v->a = 1.0f;
    }
    DSP_FlushDataCache(verts, 6 * sizeof(Vtx));

    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
        C3D_FrameDrawOn(target);
        C3D_RenderTargetClear(target, C3D_CLEAR_ALL, 0xFF000000, 0);
        C3D_BindProgram(&program);
        C3D_SetAttrInfo(&attr);
        C3D_SetBufInfo(&buf);
        C3D_TexBind(0, &tex);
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
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
