// SPDX-License-Identifier: AGPL-3.0-or-later
// Standalone C3D-only shader/texture test. No C2D drawing, no PS1 page.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include "vshader_shbin.h"
#include "checker_t3x.h"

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

    Tex3DS_Texture t3x = Tex3DS_TextureImport(
        checker_t3x, checker_t3x_size, &texture, NULL, false);
    if (!t3x) {
        printf("texture import failed\n");
        return 1;
    }
    const Tex3DS_SubTexture* sub = Tex3DS_GetSubTexture(t3x, 0);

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
    (void)sub;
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
