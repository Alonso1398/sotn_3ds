// SPDX-License-Identifier: AGPL-3.0-or-later
// Milestone B validation: VRAM texture + per-frame staged updates.
//
// Pattern the game renderer needs: a 256x256 RGBA8 texture living in VRAM,
// updated each frame from a linear staging buffer with a GPU copy
// (C3D_SyncTextureCopy / direct CPU write), then sampled at 60 fps.
//
// Checks:
//   1. C3D_TexInitVRAM succeeds and the texture samples correctly.
//   2. Per-frame full-texture staged copies are fast enough (measured ms).
//   3. Animated tiles (a moving colored band) update visibly each frame.
//   4. No freezes / correct behavior across minutes of frames.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include <string.h>
#include "vshader_shbin.h"
#include "ps1_tile.h"

#define TEX_W 256
#define TEX_H 256
#define TEX_BYTES (TEX_W * TEX_H * 4)

typedef struct {
    float x, y, z, w;
    float u, v;
    float r, g, b, a;
} Vtx;

static C3D_RenderTarget* target;
static C3D_Tex vram_tex;
static C3D_Tex stage_tex;
static C3D_BufInfo buf;
static Vtx* verts;
static DVLB_s* dvlb;
static shaderProgram_s program;
static C3D_AttrInfo attr;

// linear staging (FCRAM) and tiled scratch
static u32 tiled[TEX_W * TEX_H];

static u32 make_texel(int x, int y, int frame) {
    u8 r = (u8)x, g = (u8)y, b = 0;
    // Animated band: position depends on the frame. If updates work, the
    // band visibly sweeps across the texture every second.
    int band = (frame * 4) % TEX_W;
    int d = x - band;
    if (d < 0) d += TEX_W;
    if (d < 16) {
        r = 255;
        g = (u8)(255 - d * 16);
        b = 0;
    }
    return ((u32)r << 24) | ((u32)g << 16) | ((u32)b << 8) | 0xFF;
}

static void build_staged(int frame) {
    static u32 linear[TEX_W * TEX_H];
    for (int y = 0; y < TEX_H; y++)
        for (int x = 0; x < TEX_W; x++)
            linear[y * TEX_W + x] = make_texel(x, y, frame);
    ps1_tile_rgba8(tiled, linear, TEX_W, TEX_H);
    DSP_FlushDataCache(tiled, TEX_BYTES);
}

static void draw(int frame) {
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
    C3D_TexBind(0, &vram_tex);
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
    printf("VRAM texture staged-update test\n");
    printf("START: exit\n\n");

    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    target = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);

    // Linear staging texture (FCRAM) and the VRAM destination.
    if (!C3D_TexInit(&stage_tex, TEX_W, TEX_H, GPU_RGBA8)) {
        printf("stage tex init FAILED\n");
        goto loop;
    }
    C3D_TexSetFilter(&stage_tex, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(&stage_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    if (!C3D_TexInitVRAM(&vram_tex, TEX_W, TEX_H, GPU_RGBA8)) {
        printf("VRAM tex init FAILED\n");
        goto loop;
    }
    C3D_TexSetFilter(&vram_tex, GPU_NEAREST, GPU_NEAREST);
    C3D_TexSetWrap(&vram_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
    printf("VRAM tex init ok\n");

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

    // Full-screen quad sampling the whole texture.
    {
        float px[4] = {0, 320, 320, 0};
        float py[4] = {0, 0, 240, 240};
        float uu[4] = {0, 1, 1, 0};
        float vv[4] = {0, 0, 1, 1};
        int idx[6] = {0, 1, 2, 0, 2, 3};
        for (int i = 0; i < 6; i++) {
            int k = idx[i];
            Vtx* v = &verts[i];
            v->x = px[k] / 160.0f - 1.0f;
            v->y = 1.0f - py[k] / 120.0f;
            v->z = 0;
            v->w = 1;
            v->u = uu[k];
            v->v = vv[k];
            v->r = v->g = v->b = v->a = 1.0f;
        }
        DSP_FlushDataCache(verts, 6 * sizeof(Vtx));
    }

    {
        int frame = 0;
        unsigned fps_frames = 0;
        unsigned long long fps_last = 0;
        unsigned long long copy_ms = 0;
        unsigned long long copy_max = 0;
        unsigned long long cp_last = 0;
        printf("running...\n");
        while (aptMainLoop()) {
            hidScanInput();
            if (hidKeysDown() & KEY_START) {
                break;
            }
            unsigned long long t0 = osGetTime();
            build_staged(frame);
            // Update the linear staging texture, then copy to VRAM.
            C3D_TexUpload(&stage_tex, tiled);
            // stage_tex.data is already tiled (C3D_TexUpload tiling);
            // RAW_COPY moves it into VRAM without another format pass.
            u32 dim = GX_BUFFER_DIM(TEX_W, TEX_H);
            C3D_SyncTextureCopy(
                (u32*)stage_tex.data, dim, (u32*)vram_tex.data, dim,
                TEX_BYTES,
                GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(1) |
                    GX_TRANSFER_RAW_COPY(1) |
                    GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                    GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGBA8) |
                    GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO));
            unsigned long long dt = osGetTime() - t0;
            copy_ms += dt;
            if (dt > copy_max) copy_max = dt;
            cp_last = osGetTime();
            draw(frame);
            (void)cp_last;
            frame++;
            fps_frames++;
            unsigned long long now = osGetTime();
            if (fps_last == 0) {
                fps_last = now;
            } else if (now - fps_last >= 1000) {
                printf("fps=%u copy=%.2fms max=%llums\n", fps_frames,
                       (double)copy_ms / fps_frames,
                       (unsigned long long)copy_max);
                fflush(stdout);
                fps_frames = 0;
                copy_ms = 0;
                copy_max = 0;
                fps_last = now;
            }
        }
    }
loop:
    while (aptMainLoop()) {
        hidScanInput();
        if (hidKeysDown() & KEY_START) break;
        gspWaitForVBlank();
    }
    C3D_TexDelete(&vram_tex);
    C3D_TexDelete(&stage_tex);
    C2D_Fini();
    C3D_Fini();
    gfxExit();
    return 0;
}
