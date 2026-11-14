// SPDX-License-Identifier: AGPL-3.0-or-later
// GPU stress benchmark: one texture, many textured quads. Alternates
// between one batched draw and one draw call per quad.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include "vshader_shbin.h"
#include "checker_t3x.h"

#define QUADS 1000
#define VERTS (QUADS * 6)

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

static void draw(int many_calls) {
    C3D_FrameBegin(C3D_FRAME_SYNCDRAW);
    C3D_FrameDrawOn(target);
    C3D_RenderTargetClear(target, C3D_CLEAR_ALL, 0xFF000000, 0);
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
    if (many_calls) {
        for (int q = 0; q < QUADS; q++) {
            C3D_DrawArrays(GPU_TRIANGLES, q * 6, 6);
        }
    } else {
        C3D_DrawArrays(GPU_TRIANGLES, 0, VERTS);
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

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    target = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);

    Tex3DS_Texture t3x = Tex3DS_TextureImport(
        checker_t3x, checker_t3x_size, &texture, NULL, false);
    if (!t3x) {
        printf("texture import failed\n");
        return 1;
    }
    C3D_TexSetFilter(&texture, GPU_NEAREST, GPU_NEAREST);

    dvlb = DVLB_ParseFile((u32*)vshader_shbin, vshader_shbin_size);
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &dvlb->DVLE[0]);
    AttrInfo_Init(&attr);
    AttrInfo_AddLoader(&attr, 0, GPU_FLOAT, 4);
    AttrInfo_AddLoader(&attr, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(&attr, 2, GPU_FLOAT, 4);
    verts = linearAlloc(VERTS * sizeof(Vtx));
    BufInfo_Init(&buf);
    BufInfo_Add(&buf, verts, sizeof(Vtx), 3, 0x210);

    for (int q = 0; q < QUADS; q++) {
        float bx = (q % 40) * 0.045f - 0.9f;
        float by = (q / 40) * 0.16f - 0.8f;
        float w = 0.04f, h = 0.14f;
        float px[4] = {bx, bx + w, bx + w, bx};
        float py[4] = {by, by, by + h, by + h};
        float uu[4] = {0, 1, 1, 0};
        float vv[4] = {0, 0, 1, 1};
        int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int i = 0; i < 6; i++) {
            int k = idx[i];
            Vtx* v = &verts[q * 6 + i];
            v->x = px[k];
            v->y = py[k];
            v->z = 0;
            v->w = 1;
            v->u = uu[k];
            v->v = vv[k];
            v->r = v->g = v->b = v->a = 1.0f;
        }
    }
    DSP_FlushDataCache(verts, VERTS * sizeof(Vtx));

    unsigned long long mode_start = osGetTime();
    unsigned frames = 0;
    int many = 0;
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        draw(many);
        frames++;
        unsigned long long now = osGetTime();
        if (now - mode_start >= 1000) {
            printf("%s fps=%u\n", many ? "many" : "batch", frames);
            fflush(stdout);
            frames = 0;
            mode_start = now;
        }
        if (now - mode_start >= 0 && (now / 5000) != ((now - 1) / 5000)) {
            many = !many;
        }
    }
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
