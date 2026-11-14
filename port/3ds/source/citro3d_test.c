// SPDX-License-Identifier: AGPL-3.0-or-later
// Bring-up target for the citro3d/C2D path. This is not the game renderer:
// it validates GPU initialization, top-screen render targets, colour output,
// triangle/rect drawing and frame pacing before the PS1 primitive backend is
// wired in.
#include <3ds.h>
#include <citro2d.h>
#include <stdio.h>
#include "checker_t3x.h"
#include "vshader_shbin.h"

static C3D_RenderTarget* top;
static DVLB_s* shader_dvlb;
static shaderProgram_s shader_program;
static C3D_AttrInfo shader_attr;
static C3D_BufInfo shader_buf;
typedef struct {
    float x, y, z, w;
    float u, v;
    float r, g, b, a;
} ShaderVertex;
static ShaderVertex* shader_vertices;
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
static C2D_Image ps1_quad_img;
static Tex3DS_SubTexture ps1_quad_sub;

typedef struct {
    int x, y, u, v;
} Ps1QuadVertex;

static int sign11(u32 v) { return ((int)(v & 0x7ff) << 21) >> 21; }

// Minimal GP0 0x2C textured quad (flat colour) parser. Returns false for
// anything not matching the subset we are validating here.
static bool parse_ps1_textured_quad(
    const u32* w, int words, Ps1QuadVertex v[4], u16* tpage, u16* clut) {
    if (words < 9 || (w[0] >> 24) != 0x2C) {
        return false;
    }
    for (int i = 0; i < 4; i++) {
        u32 xy = w[1 + i * 2];
        u32 uv = w[2 + i * 2];
        v[i].x = sign11(xy);
        v[i].y = sign11(xy >> 16);
        v[i].u = uv & 0xff;
        v[i].v = (uv >> 8) & 0xff;
        if (i == 0) {
            *clut = uv >> 16;
        } else if (i == 1) {
            *tpage = uv >> 16;
        }
    }
    return true;
}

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
    C2D_DrawImage(ps1_quad_img,
                  &(C2D_DrawParams){{300, 8, 96, 96}, {0, 0}, 0.0f, 0.0f},
                  NULL);

    C2D_Flush();

    // Arbitrary PS1-style textured quad through the PICA200 shader.
    // Positions are screen pixels converted to clip space; UVs are normalized.
    for (int i = 0; i < 6; i++) {
        static const int idx[6] = {0, 1, 2, 0, 2, 3};
        static const float px[4] = {210, 330, 330, 210};
        static const float py[4] = {120, 120, 220, 220};
        static const float uu[4] = {0.0f, 0.5f, 0.5f, 0.0f};
        static const float vv[4] = {0.0f, 0.0f, 0.5f, 0.5f};
        int k = idx[i];
        ShaderVertex* v = &shader_vertices[i];
        v->x = px[k] / 200.0f - 1.0f;
        v->y = 1.0f - py[k] / 120.0f;
        v->z = 0.0f;
        v->w = 1.0f;
        v->u = uu[k];
        v->v = vv[k];
        v->r = v->g = v->b = v->a = 1.0f;
    }
    DSP_FlushDataCache(shader_vertices, 6 * sizeof(ShaderVertex));
    C3D_BindProgram(&shader_program);
    C3D_SetAttrInfo(&shader_attr);
    C3D_SetBufInfo(&shader_buf);
    C3D_TexBind(0, &ps1_tex);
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
    shader_dvlb = DVLB_ParseFile((u32*)vshader_shbin, vshader_shbin_size);
    if (!shader_dvlb) {
        printf("shader parse failed\n");
        return 1;
    }
    shaderProgramInit(&shader_program);
    shaderProgramSetVsh(&shader_program, &shader_dvlb->DVLE[0]);
    AttrInfo_Init(&shader_attr);
    AttrInfo_AddLoader(&shader_attr, 0, GPU_FLOAT, 4);
    AttrInfo_AddLoader(&shader_attr, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(&shader_attr, 2, GPU_FLOAT, 4);
    shader_vertices = linearAlloc(6 * sizeof(ShaderVertex));
    if (!shader_vertices) {
        printf("vertex alloc failed\n");
        return 1;
    }
    BufInfo_Init(&shader_buf);
    BufInfo_Add(&shader_buf, shader_vertices, sizeof(ShaderVertex), 3, 0x210);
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
    ps1_quad_img.tex = &ps1_tex;
    ps1_quad_img.subtex = &ps1_quad_sub;
    {
        // GP0 0x2C textured quad, flat colour. Source rectangle (0,0)-(127,127)
        // of the PS1 page, drawn to a 96x96 destination.
        const u32 packet[] = {
            0x2C000000,
            (u32)(sign11(300) & 0x7ff) | ((u32)(sign11(8) & 0x7ff) << 16),
            0 | (0 << 8) | (0 << 16),
            (u32)(sign11(396) & 0x7ff) | ((u32)(sign11(8) & 0x7ff) << 16),
            127 | (0 << 8) | (4 << 16),
            (u32)(sign11(396) & 0x7ff) | ((u32)(sign11(104) & 0x7ff) << 16),
            127 | (127 << 8),
            (u32)(sign11(300) & 0x7ff) | ((u32)(sign11(104) & 0x7ff) << 16),
            0 | (127 << 8),
        };
        Ps1QuadVertex v[4];
        u16 tpage, clut;
        if (parse_ps1_textured_quad(packet, 9, v, &tpage, &clut)) {
            int u0 = v[0].u, v0 = v[0].v;
            int u1 = v[2].u, v1 = v[2].v;
            ps1_quad_sub = (Tex3DS_SubTexture){
                (u16)(u1 - u0), (u16)(v1 - v0),
                u0 / 256.0f, v0 / 256.0f, u1 / 256.0f, v1 / 256.0f};
            printf("PS1 quad: tpage=%u clut=%u uv=%d,%d..%d,%d\n",
                   tpage, clut, u0, v0, u1, v1);
        }
    }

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
