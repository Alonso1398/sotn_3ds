// SPDX-License-Identifier: AGPL-3.0-or-later
// Static tex3ds vs dynamic tiler, same 128x128 checker.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include "vshader_shbin.h"
#include "ps1_tile.h"
#include "checker128_t3x.h"

typedef struct { float x, y, z, w, u, v, r, g, b, a; } Vtx;

static C3D_RenderTarget* target;
static C3D_Tex static_tex, dynamic_tex;
static DVLB_s* dvlb;
static shaderProgram_s program;
static C3D_AttrInfo attr;
static C3D_BufInfo buf;
static Vtx* verts;

static u32 pack(u8 r, u8 g, u8 b, u8 a) {
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | a;
}

static void fill_pattern(u32* dst) {
    for (int y = 0; y < 128; y++) {
        for (int x = 0; x < 128; x++) {
            u8 r = 255, g = 0, b = 0;
            if (((x / 16) + (y / 16)) & 1) { r = 0; g = 255; b = 0; }
            if (x < 16 && y < 16) { r = 0; g = 0; b = 255; }
            if (x >= 112 && y < 16) { r = 255; g = 0; b = 255; }
            if (x < 16 && y >= 112) { r = 0; g = 255; b = 255; }
            if (x >= 112 && y >= 112) { r = 255; g = 255; b = 0; }
            if (x == y) { r = 255; g = 255; b = 255; }
            dst[y * 128 + x] = pack(r, g, b, 255);
        }
    }
}

static void quad(Vtx* v, float x, float y, float w, float h) {
    float px[4] = {x, x + w, x + w, x};
    float py[4] = {y, y, y + h, y + h};
    float uu[4] = {0, 1, 1, 0};
    float vv[4] = {1, 1, 0, 0};
    int idx[6] = {0, 1, 2, 0, 2, 3};
    for (int i = 0; i < 6; i++) {
        int k = idx[i];
        Vtx* o = &v[i];
        int tw = target->frameBuf.width;
        int th = target->frameBuf.height;
        if (tw < th) {
            o->x = 1.0f - py[k] / (tw * 0.5f);
            o->y = 1.0f - px[k] / (th * 0.5f);
        } else {
            o->x = px[k] / (tw * 0.5f) - 1.0f;
            o->y = 1.0f - py[k] / (th * 0.5f);
        }
        o->z = 0; o->w = 1;
        o->u = uu[k]; o->v = vv[k];
        o->r = o->g = o->b = o->a = 1.0f;
    }
}

int main(void) {
    gfxInitDefault();
    gfxSet3D(false);
    consoleInit(GFX_BOTTOM, NULL);
    consoleClear();
    printf("static tex3ds vs dynamic\nSTART: exit\n");

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    target = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);

    Tex3DS_Texture t3x = Tex3DS_TextureImport(
        checker128_t3x, checker128_t3x_size, &static_tex, NULL, false);
    if (!t3x) { printf("static import failed\n"); return 1; }
    C3D_TexSetFilter(&static_tex, GPU_NEAREST, GPU_NEAREST);

    static u32 linear[128 * 128];
    static u32 tiled[128 * 128];
    fill_pattern(linear);
    ps1_tile_rgba8(tiled, linear, 128, 128);
    int ok = C3D_TexInit(&dynamic_tex, 128, 128, GPU_RGBA8);
    printf("dynamic init=%d\n", ok);
    if (ok) {
        C3D_TexUpload(&dynamic_tex, tiled);
        C3D_TexSetFilter(&dynamic_tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&dynamic_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    }

    dvlb = DVLB_ParseFile((u32*)vshader_shbin, vshader_shbin_size);
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &dvlb->DVLE[0]);
    AttrInfo_Init(&attr);
    AttrInfo_AddLoader(&attr, 0, GPU_FLOAT, 4);
    AttrInfo_AddLoader(&attr, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(&attr, 2, GPU_FLOAT, 4);
    verts = linearAlloc(12 * sizeof(Vtx));
    BufInfo_Init(&buf);
    BufInfo_Add(&buf, verts, sizeof(Vtx), 3, 0x210);
    quad(&verts[0], 20, 20, 120, 120);
    quad(&verts[6], 260, 20, 120, 120);
    DSP_FlushDataCache(verts, 12 * sizeof(Vtx));

    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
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
        C3D_TexBind(0, &static_tex);
        C3D_DrawArrays(GPU_TRIANGLES, 0, 6);
        if (ok) {
            C3D_TexBind(0, &dynamic_tex);
            C3D_DrawArrays(GPU_TRIANGLES, 6, 6);
        }
        C3D_FrameEnd(0);
    }
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
