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
