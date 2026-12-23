// SPDX-License-Identifier: AGPL-3.0-or-later
// Debug-only primitive trace. Enable with -DSOTN3DS_TRACE_PRIMS.
#ifndef SOTN3DS_PRIM_TRACE_H
#define SOTN3DS_PRIM_TRACE_H

#if defined(SOTN3DS_TRACE_PRIMS)

#include <stdio.h>

static FILE* g_prim_trace_fp;
static int g_prim_trace_count;
static int g_prim_trace_vram_last = -1;

static void PrimTraceOpen(const char* backend) {
    if (g_prim_trace_fp) return;
    char path[96];
    snprintf(path, sizeof(path), "sdmc:/3ds/SOTN3DS/prim_%s.log", backend);
    g_prim_trace_fp = fopen(path, "w");
    if (g_prim_trace_fp) {
        fprintf(g_prim_trace_fp,
                "# backend=%s\n"
                "# P idx code kind tpage clut n x,y,u,v ... [w h] "
                "area=x0,y0,x1,y1 off=x,y grid=s,t win=mx,my,ox,oy\n",
                backend);
    }
}

static unsigned long long PrimTraceHashVram(const unsigned short* v, int n) {
    unsigned long long h = 1469598103934665603ULL;
    for (int i = 0; i < n; i++) {
        h ^= v[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void PrimTraceVram(const char* backend, const unsigned short* v, int w,
                          int h) {
    if (g_prim_trace_count != 1 && g_prim_trace_count != 160 &&
        g_prim_trace_count != 320) {
        return;
    }
    if (g_prim_trace_vram_last == g_prim_trace_count) return;
    g_prim_trace_vram_last = g_prim_trace_count;
    PrimTraceOpen(backend);
    if (!g_prim_trace_fp) return;
    fprintf(g_prim_trace_fp, "V %d %016llx\n", g_prim_trace_count,
            PrimTraceHashVram(v, w * h));
    fflush(g_prim_trace_fp);
}

static void PrimTracePrim(const char* backend, int code, char kind,
                          unsigned tpage, unsigned clut, int n, const int* xy,
                          const int* uv, int w, int h, int area_x0,
                          int area_y0, int area_x1, int area_y1, int off_x,
                          int off_y, int grid_s, int grid_t,
                          const int* win) {
    PrimTraceOpen(backend);
    if (!g_prim_trace_fp || g_prim_trace_count >= 320) return;
    fprintf(g_prim_trace_fp, "P %d %02x %c tp=%03x cl=%03x n=%d", 
            g_prim_trace_count++, code, kind, tpage, clut, n);
    for (int i = 0; i < n; i++) {
        fprintf(g_prim_trace_fp, " %d,%d,%d,%d", xy[i * 2], xy[i * 2 + 1],
                uv[i * 2], uv[i * 2 + 1]);
    }
    if (kind == 'S') fprintf(g_prim_trace_fp, " wh=%d,%d", w, h);
    fprintf(g_prim_trace_fp,
            " area=%d,%d,%d,%d off=%d,%d grid=%d,%d win=%d,%d,%d,%d\n",
            area_x0, area_y0, area_x1, area_y1, off_x, off_y, grid_s,
            grid_t, win[0], win[1], win[2], win[3]);
    if ((g_prim_trace_count & 7) == 0) fflush(g_prim_trace_fp);
}

#else

#define PrimTraceOpen(backend) ((void)0)
#define PrimTracePrim(...) ((void)0)
#define PrimTraceVram(...) ((void)0)

#endif
#endif
