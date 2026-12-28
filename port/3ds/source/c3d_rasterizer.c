// SPDX-License-Identifier: AGPL-3.0-or-later
// C3D-only PS1 primitive renderer: CPU VRAM/pages, GPU triangles/quads.
#include "3ds_compat.h"
#include <psyz.h>
#include <citro3d.h>
#include <citro2d.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "rasterizer.h"
#include "vshader_shbin.h"
#include "ps1_tile.h"
#include "prim_trace.h"
#include "3ds_settings.h"
#include "wide_3ds.h"

// GameState / Stages enums are 1-byte under the ARM EABI (see game.h);
// declaring them int made wide_stage_active read g_StageId's byte as part of
// g_GameState and never match Game_Play.
extern unsigned char g_GameState;
extern unsigned char g_StageId;

#ifndef CLAMP
#define CLAMP(v, lo, hi) ((v) < (lo) ? (lo) : ((v) > (hi) ? (hi) : (v)))
#endif

#define VRAM_W 1024
#define VRAM_H 512

// DIAGNOSTIC: per-second budget split.
static unsigned long long bud_dec;      // ms in decode_texture_rect
static unsigned dbg_idx_hit, dbg_idx_miss, dbg_decode_calls;
static unsigned long long bud_flush;    // ms in flush_texture
static unsigned long long bud_vblank;   // ms in gspWaitForVBlank
static unsigned bud_fulls;               // full page decodes
static unsigned bud_tiles;               // 8x8 tile decodes
static unsigned long long bud_ld;        // ms in LoadImage/ClearImage
static unsigned bud_ldcalls;             // VRAM write calls
static unsigned long long bud_frame;     // ms in Sotn3dsGpuPresent
static unsigned long long bud_sync;      // ms waiting in C3D_FrameBegin
static unsigned long long bud_loop;      // ms between present starts
static unsigned long long bud_last_present;
static unsigned bud_frames;
static unsigned bud_stereo; // frames that ran the two-eye pass
// Measured peak is ~2300 vertices per frame (PERF: verts=2100-2400), so 16384
// leaves 7x headroom. At 40 B per vertex and four buffers (two eye buffers,
// double-buffered) the old 65536 cost 10 MB of linear heap for geometry that is
// never used; that memory is needed by the texture cache instead.
#define MAX_VTX 16384
#define MAX_CMD 8192
#define MAX_TEX 200

typedef struct {
    int x, y;
    int u, v;
    int r, g, b;
} SwVertex;

typedef struct {
    float x, y, z, w;
    float u, v;
    float r, g, b, a;
} GpuVertex;

typedef struct {
    int tex;
    int first;
    int count;
    int blend; // PS1 semi-transparency mode (0..3), see blend_mode()
} GpuCmd;

typedef struct {
    u16 tpage, clut;
    // Texture-window signature this entry was decoded with. The window changes
    // *sampling*, so a different window needs a different decoded texture -
    // it must be part of the cache key, not an invalidation of everything.
    u32 win_sig;
    // 0 = plain (cutout only), 1 = opaque-mask, 2 = STP-mask. The two masks
    // split a mixed CLUT: PS1 blends per texel only where the CLUT entry's
    // STP bit (0x8000) is set, and draws the rest opaque.
    u8 variant;
    C3D_Tex tex;
    int used;
    int initialized;
    // dirty: 0 = clean, 1 = rectangle, 2 = whole 256x256 page.
    int dirty;
    int dx0, dy0, dx1, dy1;
    int page_x, page_y;
    int clut_x, clut_y;
    int updates;
    int texel_scale;
    u64 used_mask[4]; // CLUT indices referenced by this page (4bpp/8bpp)
    u8 tile_groups[1024]; // per 8x8 tile: bit g = uses a CLUT index in [g*32,g*32+32)
    u64 pending_tiles[16]; // 32x32 page tiles needing decode (1024 tiles)
    int tile_pending;
    // Palette-index page cache: for 4bpp/8bpp pages, store the CLUT index of
    // each texel (tile-linear, swizzled). A palette-only change (animated
    // CLUTs: Clock Tower gears, candles, ...) then only needs a LUT expand,
    // not a full index/CLUT/variant/morton decode per tile. Optional and
    // capacity-bounded: allocated on the first re-decode of a page.
    u8* idx;
    u64 idx_valid[16]; // per tile: idx bytes are valid for current VRAM page
    unsigned last_used_frame;
    u8 referenced; // CLOCK second-chance bit
    u8 needs_flush; // decoder wrote data; flush once before this frame's draws
    u8 flush_full;  // full upload: C3D_TexFlush; else flush the tile range
    u16 flush_first, flush_last;
} TexCache;

static u16 vram[VRAM_W * VRAM_H];
// Two rotating vertex buffers with static per-buffer BufInfo: with
// C3D_FRAME_NONBLOCK the GPU renders frame N-1 while the CPU builds N.
static GpuVertex* vertices[2];
static C3D_BufInfo vbuf[2];
// Right-eye geometry (stereo, CPU side): the same vertices shifted by their
// depth, so the shader stays a pass-through. Double-buffered for the same
// reason as vertices[] - a single buffer is overwritten by the CPU while the
// GPU still draws the previous frame's right eye (tearing, colour flashes).
static GpuVertex* vertices_r[2];
static C3D_BufInfo vbuf_r[2];
static int have_right;
static int stereo_active;              // build the right eye this frame
static float stereo_sx, stereo_sy;     // clip-space shift per unit depth
static GpuCmd cmds[MAX_CMD];
static int vcount, ccount;
static C3D_RenderTarget* top;
static C3D_RenderTarget* top_right;
static int u_stereo = -1;
// Parallax of the farthest plane, in screen pixels, at slider = 1.0.
#define STEREO_MAX_PX 5.0f
// Depth of the primitive being recorded, from the OT slot (0 .. 0.5).
static float cur_depth;
// OT slots at or above this belong to the HUD/UI (see C3D_PushPrim): they get
// one fixed front-most depth so the HUD reads as a plane in front of the
// scene. +/-0.5 is the full depth range, so 0.5 is "closest to the viewer".
#define SOTN3DS_HUD_SLOT_MIN 0x1E0
#define SOTN3DS_HUD_DEPTH 0.5f
static DVLB_s* dvlb;
static shaderProgram_s program;
static C3D_AttrInfo attr;
static TexCache textures[MAX_TEX];
static int texture_count;
static unsigned gpu_frame;
static unsigned dbg_ovf;
static unsigned dbg_hits, dbg_misses, dbg_decodes, dbg_uploads, dbg_dirty;
// Semi-transparency classification cost: clut_mask_class() scans up to 256 CLUT
// entries per textured semi-transparent primitive, which is exactly the load a
// water-effect room generates.
static unsigned dbg_class_calls, dbg_class_entries;
// Primitives that needed the two-pass split (mixed opaque/STP CLUT), and the
// total draws issued - the two numbers that show a doubling.
static unsigned dbg_two_pass, dbg_draws;
// Evictions that had to delete a texture, and how many needed a GPU stall.
static unsigned dbg_evict, dbg_texsync;
// dbg_ovf used to be incremented on BOTH the no-victim return and the
// successful-eviction path, which made "ovf == miss" look like every miss
// failed. Split: novictim = the miss could not be served (white texture).
static unsigned dbg_novictim;
static unsigned dbg_texfail; // C3D_TexInit failures (out of linear memory)
// Key census: the number of DISTINCT (tpage, clut, variant) keys the frame
// touches, which is what MAX_TEX has to hold. Without this, "raise the cache"
// is guesswork.
#define CENSUS_SLOTS 2048
static u64 census_key[CENSUS_SLOTS];
static u32 census_frame_of[CENSUS_SLOTS];
static unsigned census_used, census_frame_count, census_peak;
static unsigned census_sec, census_sec_count;
static unsigned dbg_evict_age_sum, dbg_evict_age_n;

static void census_touch(u32 key) {
    u32 h = (key * 2654435761u) & (CENSUS_SLOTS - 1);
    for (unsigned i = 0; i < 16; i++, h = (h + 1) & (CENSUS_SLOTS - 1)) {
        if (census_key[h] == key) {
            if (census_frame_of[h] != gpu_frame) {
                census_frame_of[h] = gpu_frame;
                census_frame_count++;
            }
            return;
        }
        if (census_frame_of[h] == 0xFFFFFFFFu) { // empty (frame ids never hit it)
            break;
        }
    }
    if (census_used < CENSUS_SLOTS) {
        for (unsigned i = 0; i < 16; i++, h = (h + 1) & (CENSUS_SLOTS - 1)) {
            if (census_frame_of[h] == 0xFFFFFFFFu || census_frame_of[h] == 0) {
                census_key[h] = key;
                census_frame_of[h] = gpu_frame;
                census_used++;
                census_frame_count++;
                census_sec_count++; // new key => churn
                return;
            }
        }
    }
}
// Game-frame timing filled by the game loop (src/dra/42398.c): the two parts of
// the frame that are NOT our present, so a slow room can be attributed.
unsigned long long g_Sotn3dsTUpdate, g_Sotn3dsTRender;
unsigned long long g_Sotn3dsTSubmit; // DrawOTag: our vertex building
unsigned long long g_Sotn3dsTDrawOTag, g_Sotn3dsTEa7cc, g_Sotn3dsT1361;
// Time inside our own primitive push (the OT dispatch calls it for every prim).
unsigned long long g_Sotn3dsTPushTime; // filled by the psyz call site
unsigned g_Sotn3dsTPushCalls;
unsigned g_Sotn3dsTPrimEnvs;    // OT entries with content, per second
unsigned g_Sotn3dsTMultiDispatch; // entries that pushed more than one prim
unsigned g_Sotn3dsTWords;         // GPU words dispatched, per second
// Histogram of the primitive opcode class (code >> 5) seen this second, to see
// which primitive type floods a slow room.
static unsigned dbg_code_hist[8];
unsigned g_Sotn3dsTFrameCount;
static C3D_Tex white_tex;
static C3D_Tex perf_tex;
static int perf_tex_ready;

static int draw_offset_x, draw_offset_y;
// 3DS display scaling mode. Loaded from sotn3ds.cfg and changed from the
// bottom-screen Settings tab. 4:3 is the historical centered 320x240 fit;
// no-stretch centers the native game frame 1:1 inside the 400x240 top screen.
#define TOP_CANVAS_W 400
#define TOP_CANVAS_H 240
#define MENU_CANVAS_W 384 // DISP_MENU_W: pause, file/player select, endings...
static int display_no_stretch;
static int display_wide;

static int wide_stage_active(int src_w, int src_h) {
    // Wide view is gameplay-only in this pass: 256x240 stage frames while
    // Game_Play (Game_Play == 2), excluding the ST0 prologue.
    return display_wide && src_w == 256 && src_h <= TOP_CANVAS_H &&
           g_GameState == 2 && g_StageId != 0x1F;
}

// Menu frames are always presented natively on 3DS: 384x240 centered 1:1
// (8 px side pillars) with full height, independent of the gameplay display
// mode and of the Ultimate Screen Classic/Full option. 512-wide title frames
// do not fit 1:1 and keep the 4:3 fit fallback until reviewed separately.
static int native_fit(int src_w, int src_h) {
    if (src_w == MENU_CANVAS_W && src_h <= TOP_CANVAS_H) {
        return 1;
    }
    if (wide_stage_active(src_w, src_h)) {
        return 1;
    }
    return display_no_stretch && src_w <= TOP_CANVAS_W &&
           src_h <= TOP_CANVAS_H;
}

static float display_map_x(float sx, int src_w, int src_h) {
    if (native_fit(src_w, src_h)) {
        // Integer offsets: odd source heights (Classic Screen stage clip is
        // 207 rows) must not land vertices on half-pixel boundaries, or
        // abutting background tiles sample across seams.
        return (float)((TOP_CANVAS_W - src_w) / 2) + sx;
    }
    return 40.0f + sx * 320.0f / (float)src_w;
}

static float display_map_y(float sy, int src_w, int src_h) {
    if (native_fit(src_w, src_h)) {
        return (float)((TOP_CANVAS_H - src_h) / 2) + sy;
    }
    return sy * 240.0f / (float)src_h;
}

static int display_map_x_int(int sx, int src_w, int src_h) {
    if (native_fit(src_w, src_h)) {
        return (TOP_CANVAS_W - src_w) / 2 + sx;
    }
    return 40 + sx * 320 / src_w;
}

static int display_map_y_int(int sy, int src_w, int src_h) {
    if (native_fit(src_w, src_h)) {
        return (TOP_CANVAS_H - src_h) / 2 + sy;
    }
    return sy * 240 / src_h;
}
// Tilemap sprites are added to OT slots order..order+23 (one per texture page);
// stereo depth must use the layer's base order, not the per-page slot, or
// adjacent tiles get different parallax shifts in the right eye.
static int tile_slot_depth[512];
// Half-texel bias for primitives whose U or V is constant: the GPU samples at
// pixel centres, which naturally adds +0.5 along varying axes, but a constant
// coordinate stays on a texel boundary (NEAREST can pick the wrong row/column).
static float uv_bias_u, uv_bias_v;
// Tiny horizontal UV inset for tilemap SPRT_16 tiles (fraction of a texel).
// Prevents nearest sampling on the shared page from rounding a tile-edge
// sample into the adjacent tile column under the 1.25x fit scaling.
static float uv_inset_u;
static int area_x0, area_y0 = 0, area_x1 = VRAM_W - 1, area_y1 = VRAM_H - 1;
// Base frame draw area, captured from PutDrawEnv before the OT walk. Temporary
// DR_ENVs (afterimage scratch at 512,448, warg/hide at y=256, ...) are wholly
// outside the visible stage lines and must not become the viewport: that
// mapped their offscreen clear/sprites onto the top-left of the screen.
static int base_area_x0, base_area_x1, base_area_y0, base_area_y1, base_area_valid, base_area_pending = 1;
static u16 cur_tpage;
static unsigned grid_source = 1, grid_target = 1;
static int mask_set, mask_preserve;
static int texture_window[4] = {0, 0, 0, 0};
static u8 twin_and_x = 0xff, twin_and_y = 0xff;
static u8 twin_or_x, twin_or_y;

// Previous presented frame's viewport mapping, needed for PS1 MoveImage
// copies that read from the display framebuffer (Summon Spirit's background
// warp, game-over screen snapshot). The GPU target still holds the previous
// frame when the game runs its next update, so MapImage can sample it before
// C3D clear/draw overwrite it.
typedef struct {
    int valid;
    int area_y0;
    int src_w, src_h;
    unsigned grid_source, grid_target;
    int native_fit;
} PrevFrameMap;
static PrevFrameMap prev_frame_map;

// Framebuffer-source MoveImage requests are queued during UpdateGame (when
// the previous GPU frame may still be in flight) and executed at the next
// present, after C3D_FrameBegin guarantees the GPU finished writing the last
// frame and before our clear overwrites it.
#define MAX_FB_CAPTURES 16
typedef struct {
    int sx, sy, w, h, dx, dy;
    int shade, r, g, b; // shade=1: apply PS1 vertex colour modulation
} FbCapture;
static FbCapture fb_captures[MAX_FB_CAPTURES];
static int fb_capture_count;

static u32 win_signature(void) {
    return (u32)twin_and_x | ((u32)twin_and_y << 8) | ((u32)twin_or_x << 16) |
           ((u32)twin_or_y << 24);
}

// Set by the GPU dispatch walk (tools/psyz libgpu.c): the ordering table slot
// the primitive being pushed belongs to. SOTN builds a flat 0x200-entry OT and
// walks it in order, so the slot is the primitive's depth - this is what gives
// the stereo renderer per-layer parallax for free (tile layers, entities, the
// pseudo-3D keep/cloud/mist/sword prims each sit in their own slot).
extern int g_psyz_ot_slot;
extern const DrawBackend* g_draw_backend;
extern bool g_sotn3ds_gpu;
extern unsigned char g_GameState;
extern int g_GameStep;
extern unsigned char g_StageId;
extern int g_3ds_disp_x;

static int Sign11(int value) { value &= 0x7ff; return (value ^ 0x400) - 0x400; }
static int Clamp5(int v) { return CLAMP(v, 0, 31); }
static u16 PackColor(int r, int g, int b) {
    return (u16)(Clamp5(r) | (Clamp5(g) << 5) | (Clamp5(b) << 10));
}

static u16 sample_ps1(int u, int v, u16 tpage, u16 clut) {
    u = ((u & twin_and_x) | twin_or_x) & 0xff;
    v = ((v & twin_and_y) | twin_or_y) & 0xff;
    int tx = (tpage & 0xf) * 64;
    int ty = ((tpage >> 4) & 1) * 256 + v;
    int depth = (tpage >> 7) & 3;
    if (depth == 0) {
        u16 packed = vram[ty * VRAM_W + ((tx + u / 4) & 1023)];
        int index = (packed >> ((u & 3) * 4)) & 15;
        return vram[(((clut >> 6) & 511) * VRAM_W) +
                    (((clut & 0x3f) * 16 + index) & 1023)];
    }
    if (depth == 1) {
        u16 packed = vram[ty * VRAM_W + ((tx + u / 2) & 1023)];
        int index = (packed >> ((u & 1) * 8)) & 255;
        return vram[(((clut >> 6) & 511) * VRAM_W) +
                    (((clut & 0x3f) * 16 + index) & 1023)];
    }
    return vram[ty * VRAM_W + ((tx + u) & 1023)];
}

// (ps1_to_rgba8(), the previous RGBA8 packer, is gone: every page texture in
// the cache is RGBA5551 now. See the comment on ps1_to_rgba5551() below.)

// Cached page textures are GPU_RGBA5551, not RGBA8: 128 KB per 256x256 page
// instead of 256 KB, so the fixed 200-entry cache (MAX_TEX, deliberately
// unchanged - the freed memory is the point) covers twice the page/CLUT
// working set that thrashed it in the water room (see
// docs/PERFORMANCE_ROOMS.md, "Re-entry lag: it is an LRU cliff").
//
// A PS1 CLUT entry / 15bpp texel is already 5-5-5 + one mask bit (STP at
// 0x8000), so 5551 is lossless here and more colour-accurate than the old
// `<< 3` expansion, which mapped 5-bit 31 to 248 instead of 255.
//
// Bit order (both halves verified, not guessed): the PICA200/RGBA5551 texel is
// a little-endian u16 with A in bit 0, B in 1-5, G in 6-10 and R in 11-15 -
// i.e. tex3ds's encode.cpp rgba5551() `r<<11|g<<6|b<<1|a`, and exactly what
// Azahar/Citra decode for PixelFormat::RGB5A1 (src/common/color.h
// DecodeRGB5A1: R=(p>>11)&31, G=(p>>6)&31, B=(p>>1)&31, A=p&1). Note this is
// NOT (c & 0x7FFF) | (alpha << 15): R is in the HIGH bits and alpha in the low
// bit, so the colour fields have to be re-shifted.
//
// Alpha stays binary exactly as ps1_to_rgba8() produced it (0x00/0xFF only), so
// the one alpha bit is lossless: every blend mode here is driven by the
// primitive alpha times the texel alpha, and the two mask variants supply the
// per-texel 0/1 selection.
static u16 ps1_to_rgba5551(u16 c, int variant) {
    u16 a;
    switch (variant) {
    case 1: // opaque mask: every non-cutout texel without STP
        a = (c != 0 && !(c & 0x8000)) ? 1 : 0;
        break;
    case 2: // STP mask: only the semi-transparent texels
        a = (c & 0x8000) ? 1 : 0;
        break;
    default: // plain: cutout only (alpha carries no STP information)
        a = (c == 0) ? 0 : 1;
        break;
    }
    return (u16)(((c & 31) << 11) | (((c >> 5) & 31) << 6) |
                 (((c >> 10) & 31) << 1) | a);
}

// One 8x8 tile of the 5551 page: 64 texels (2 B each = 128 B) in Morton order.
static void decode_tile_fast(TexCache* t, int tex_x, int tex_y, u16 p[64]);

// Byte version of ps1_swizzle_tile8_16 (same Morton permutation).
static inline void ps1_swizzle_tile8_u8(u8* p) {
    for (unsigned i = 0;
         i < sizeof(ps1_swizzle_foursome) / sizeof(ps1_swizzle_foursome[0]);
         i++) {
        const unsigned char* e = ps1_swizzle_foursome[i];
        u8 tmp = p[e[0]];
        p[e[0]] = p[e[1]];
        p[e[1]] = p[e[2]];
        p[e[2]] = p[e[3]];
        p[e[3]] = tmp;
    }
    u8 tmp;
    tmp = p[12]; p[12] = p[18]; p[18] = tmp;
    tmp = p[13]; p[13] = p[19]; p[19] = tmp;
    tmp = p[44]; p[44] = p[50]; p[50] = tmp;
    tmp = p[45]; p[45] = p[51]; p[51] = tmp;
}

#define MAX_IDX_TEX 8
static int idx_tex_count;

static u8* ensure_idx(TexCache* t) {
    if (t->idx) {
        return t->idx;
    }
    if (idx_tex_count >= MAX_IDX_TEX) {
        TexCache* victim = NULL;
        for (int i = 0; i < texture_count; i++) {
            TexCache* c = &textures[i];
            if (!c->used || c == t || c->idx == NULL) continue;
            if (c->last_used_frame == gpu_frame) continue;
            if (victim == NULL ||
                c->last_used_frame < victim->last_used_frame) {
                victim = c;
            }
        }
        if (victim == NULL) {
            return NULL;
        }
        free(victim->idx);
        victim->idx = NULL;
        memset(victim->idx_valid, 0, sizeof(victim->idx_valid));
        idx_tex_count--;
    }
    t->idx = (u8*)malloc(1024 * 64);
    if (t->idx == NULL) {
        return NULL;
    }
    idx_tex_count++;
    return t->idx;
}

// Decode the CLUT index of every pixel of an 8x8 tile into idx[64] (row-major
// then Morton-swizzled to match the texture tile layout). Returns 0 when the
// page format/window does not allow the index cache (fallback: decode_tile_fast).
static int decode_tile_index(TexCache* t, int tex_x, int tex_y, u8 idx[64]) {
    if (twin_and_x != 0xff || twin_and_y != 0xff ||
        twin_or_x != 0 || twin_or_y != 0) {
        return 0;
    }
    int depth = (t->tpage >> 7) & 3;
    if (depth >= 2) {
        return 0;
    }
    int page_y = ((t->tpage >> 4) & 1) * 256;
    int page_x = (t->tpage & 0xf) * 64;
    u8 groups = 0;
    for (int py = 0; py < 8; py++) {
        int v = tex_y + py;
        const u16* row = &vram[(page_y + v) * VRAM_W + page_x];
        for (int px = 0; px < 8; px++) {
            int u = tex_x + px;
            int index;
            if (depth == 0) {
                u16 packed = row[(u >> 2) & 63];
                index = (packed >> ((u & 3) * 4)) & 15;
            } else {
                u16 packed = row[(u >> 1) & 127];
                index = (packed >> ((u & 1) * 8)) & 255;
            }
            idx[py * 8 + px] = (u8)index;
            t->used_mask[index >> 6] |= 1ULL << (index & 63);
            groups |= 1 << (index >> 5);
        }
    }
    t->tile_groups[(tex_y >> 3) * 32 + (tex_x >> 3)] = groups;
    ps1_swizzle_tile8_u8(idx);
    return 1;
}

static void build_clut_lut(TexCache* t, u16 lut[256]) {
    int depth = (t->tpage >> 7) & 3;
    int n = depth == 0 ? 16 : 256;
    int clut_x = (t->clut & 0x3f) * 16;
    int clut_y = (t->clut >> 6) & 511;
    const u16* row = &vram[clut_y * VRAM_W];
    for (int i = 0; i < n; i++) {
        lut[i] = ps1_to_rgba5551(row[(clut_x + i) & 1023], t->variant);
    }
}

static void decode_tile_to(TexCache* t, int tile, u16 p[64], const u16* lut) {
    int tx = (tile & 31) * 8;
    int ty = (tile >> 5) * 8;
    if (lut != NULL && t->idx != NULL) {
        u64 bit = 1ULL << (tile & 63);
        u64* valid = &t->idx_valid[tile >> 6];
        if (!(*valid & bit)) {
            dbg_idx_miss++;
            u8 tmp[64];
            if (decode_tile_index(t, tx, ty, tmp)) {
                memcpy(&t->idx[tile * 64], tmp, sizeof(tmp));
                *valid |= bit;
            } else {
                decode_tile_fast(t, tx, ty, p);
                return;
            }
        } else {
            dbg_idx_hit++;
        }
        const u8* src = &t->idx[tile * 64];
        for (int i = 0; i < 64; i++) {
            p[i] = lut[src[i]];
        }
        return;
    }
    decode_tile_fast(t, tx, ty, p);
}

static void note_flush_tile(TexCache* t, int tile) {
    if (!t->needs_flush || t->flush_full) {
        t->flush_first = t->flush_last = (u16)tile;
        t->flush_full = 0;
    } else {
        if (tile < t->flush_first) t->flush_first = (u16)tile;
        if (tile > t->flush_last) t->flush_last = (u16)tile;
    }
    t->needs_flush = 1;
}

static void decode_texture_full(TexCache* t) {
    bud_fulls++;
    // Decode straight into the texture: the old version built a 256 KB static
    // buffer and then copied it again with C3D_TexUpload (two 256 KB passes).
    u16* base = (u16*)t->tex.data;
    for (int ty = 0; ty < 32; ty++) {
        for (int tx = 0; tx < 32; tx++) {
            u16 p[64];
            decode_tile_fast(t, tx * 8, ty * 8, p);
            memcpy(base + (ty * 32 + tx) * 64, p, sizeof(p));
        }
    }
    DSP_FlushDataCache(base, 256 * 256 * sizeof(u16));
    t->initialized = 1;
    t->dirty = 0;
    t->needs_flush = 1;
    t->flush_full = 1;
}

// Decode the pending tiles of a page that are covered by a primitive's uv
// rectangle (in page texel coords). Called from get_texture() at primitive
// time: decode-on-use is what keeps texture content frame-consistent with
// the primitive (docs/C3D_TEMPORAL_SKEW_RESEARCH.md - decoding at present
// time made the player sprite shake). Limiting to the primitive's tiles avoids
// decoding the whole page for palette animations / CLUT row overlap.
static void decode_texture_needed(TexCache* t, int umin, int vmin, int umax,
                                  int vmax) {
    int tx0 = umin / 8 - 1, tx1 = umax / 8 + 1;
    int ty0 = vmin / 8 - 1, ty1 = vmax / 8 + 1;
    if (tx0 < 0) tx0 = 0;
    if (ty0 < 0) ty0 = 0;
    if (tx1 > 31) tx1 = 31;
    if (ty1 > 31) ty1 = 31;
    int have_pending = 0;
    for (int ty = ty0; ty <= ty1 && !have_pending; ty++) {
        for (int tx = tx0; tx <= tx1; tx++) {
            int tile = ty * 32 + tx;
            if (t->pending_tiles[tile >> 6] & (1ULL << (tile & 63))) {
                have_pending = 1;
                break;
            }
        }
    }
    if (!have_pending) {
        return;
    }
    dbg_decode_calls++;
    int depth = (t->tpage >> 7) & 3;
    int can_idx = depth < 2 &&
                  twin_and_x == 0xff && twin_and_y == 0xff &&
                  twin_or_x == 0 && twin_or_y == 0;
    u16 lut[256];

    if (can_idx && t->initialized && t->idx == NULL) {
        ensure_idx(t);
    }
    const u16* lutp = NULL;
    if (can_idx && t->idx != NULL) {
        build_clut_lut(t, lut);
        lutp = lut;
    }
    u16* base = (u16*)t->tex.data;
    int any = 0;
    for (int ty = ty0; ty <= ty1; ty++) {
        for (int tx = tx0; tx <= tx1; tx++) {
            int tile = ty * 32 + tx;
            u64 bit = 1ULL << (tile & 63);
            if (!(t->pending_tiles[tile >> 6] & bit)) continue;
            t->pending_tiles[tile >> 6] &= ~bit;
            u16 p[64];
            decode_tile_to(t, tile, p, lutp);
            bud_tiles++;
            memcpy(base + tile * 64, p, sizeof(p));
            note_flush_tile(t, tile);
            any = 1;
        }
    }
    if (any) {
        t->initialized = 1;
    }
    t->tile_pending = 0;
    for (int w = 0; w < 16; w++) {
        if (t->pending_tiles[w]) {
            t->tile_pending = 1;
            break;
        }
    }
    t->dirty = t->tile_pending ? 1 : 0;
}

static void decode_tile_fast(TexCache* t, int tex_x, int tex_y, u16 p[64]) {
    if (twin_and_x != 0xff || twin_and_y != 0xff || twin_or_x != 0 ||
        twin_or_y != 0) {
        for (int py = 0; py < 8; py++)
            for (int px = 0; px < 8; px++)
                p[py * 8 + px] = ps1_to_rgba5551(sample_ps1(
                    tex_x + px, tex_y + py, t->tpage, t->clut), t->variant);
        ps1_swizzle_tile8_16(p);
        // Windowed sampling may pull any index; assume all groups.
        t->tile_groups[(tex_y >> 3) * 32 + (tex_x >> 3)] = 0xFF;
        return;
    }
    int depth = (t->tpage >> 7) & 3;
    int page_y = ((t->tpage >> 4) & 1) * 256;
    int page_x = (t->tpage & 0xf) * 64;
    int clut_x = (t->clut & 0x3f) * 16;
    int clut_y = (t->clut >> 6) & 511;
    const u16* clut = &vram[clut_y * VRAM_W];
    u8 groups = 0;
    for (int py = 0; py < 8; py++) {
        int v = tex_y + py;
        const u16* row = &vram[(page_y + v) * VRAM_W + page_x];
        for (int px = 0; px < 8; px++) {
            int u = tex_x + px;
            u16 c;
            if (depth == 0) {
                u16 packed = row[(u >> 2) & 63];
                int index = (packed >> ((u & 3) * 4)) & 15;
                t->used_mask[index >> 6] |= 1ULL << (index & 63);
                groups |= 1 << (index >> 5);
                c = clut[(clut_x + index) & 1023];
            } else if (depth == 1) {
                u16 packed = row[(u >> 1) & 127];
                int index = (packed >> ((u & 1) * 8)) & 255;
                t->used_mask[index >> 6] |= 1ULL << (index & 63);
                groups |= 1 << (index >> 5);
                c = clut[(clut_x + index) & 1023];
            } else {
                c = row[u & 255];
            }
            p[py * 8 + px] = ps1_to_rgba5551(c, t->variant);
        }
    }
    t->tile_groups[(tex_y >> 3) * 32 + (tex_x >> 3)] = groups;
    ps1_swizzle_tile8_16(p);
}

// Classify the CLUT a textured primitive samples: 1 = no STP bits (the prim
// behaves exactly like an opaque one), 2 = every non-cutout entry has STP
// (whole-primitive blending is correct), 3 = mixed (needs the two-pass split).
// Practical bisect switch for the slow-room investigation, read once at boot
// from sdmc:/3ds/SOTN3DS/primskip.txt:
//   0 = normal
//   1 = skip texture lookups (no cache scan, no decode)
//   2 = skip geometry building (no vertex writes)
//   3 = both: the primitive is still parsed, then discarded
// Lets the expensive part be isolated without a rebuild per test.
static int g_prim_skip;

// Per-second performance lines (PERF..PERF6) are emitted only when
// sdmc:/3ds/SOTN3DS/perf.txt exists. Stable builds therefore write nothing during
// play, while the same build becomes a measurement build by dropping a file on
// the card - no separate artifact, no SD writes unless asked for.
// The on-screen FPS counter is independent: it is controlled by the bottom
// screen Settings tab (settings.show_fps) and does not enable any tracing.
static int g_perf_trace;
static int show_fps;

// Textures evicted during a frame cannot be freed immediately: with
// C3D_FRAME_NONBLOCK the GPU may still be drawing with them, and freeing them
// required a full C3D_FrameSync() - tens of milliseconds, several times per
// frame in rooms whose working set exceeds the cache. Park the handle instead
// and release it a couple of frames later.
typedef struct {
    C3D_Tex tex;
    int frames_left;
} PendingTexDelete;
#define MAX_PENDING_DELETE 32
static PendingTexDelete pending_delete[MAX_PENDING_DELETE];
static int pending_delete_count;

static int queue_texture_delete(const C3D_Tex* tex) {
    if (pending_delete_count >= MAX_PENDING_DELETE) {
        return 0;
    }
    pending_delete[pending_delete_count].tex = *tex;
    // Three frames: the texture was last used this frame, C3D_FrameEnd only
    // submits, and the present waits one vblank per frame - so by the time the
    // countdown expires the GPU has provably moved past it.
    pending_delete[pending_delete_count].frames_left = 3;
    pending_delete_count++;
    return 1;
}

static void process_pending_deletes(void) {
    int i = 0;

    while (i < pending_delete_count) {
        if (--pending_delete[i].frames_left > 0) {
            i++;
            continue;
        }
        C3D_TexDelete(&pending_delete[i].tex);
        pending_delete[i] = pending_delete[pending_delete_count - 1];
        pending_delete_count--;
    }
}

// Emergency drain when a 128 KB texture allocation fails or the parked
// delete ring is full. A room/stage transition can evict dozens of pages in
// one frame while linear memory is nearly exhausted; waiting three frames for
// the normal countdown makes C3D_TexInit fail and used to leave the cache full
// of dead slots that were never reused (the persistent white-square state).
// Waiting for the GPU once is rare (transition only) and frees the parked
// handles immediately so the slot can be reused.
static void flush_pending_deletes_now(void) {
    if (pending_delete_count == 0) return;
    C3D_FrameSync();
    while (pending_delete_count > 0) {
        pending_delete_count--;
        C3D_TexDelete(&pending_delete[pending_delete_count].tex);
    }
}

// Last-resort reclamation when C3D_TexInit still fails after draining parked
// deletes: free one old cache entry right now (GPU synced) so the allocation
// can retry. Only used on allocation failure, never in the hot path.
static int evict_cache_entry_now(void) {
    int victim = -1;
    static int fallback_hand;
    C3D_FrameSync();
    for (int pass = 0; pass < 3 && victim < 0; pass++) {
        for (int n = 0; n < texture_count; n++) {
            int i = (fallback_hand + n) % texture_count;
            if (!textures[i].used) continue;
            if (textures[i].last_used_frame == gpu_frame) continue;
            if (textures[i].referenced && pass == 0) {
                textures[i].referenced = 0;
                continue;
            }
            victim = i;
            break;
        }
    }
    if (victim < 0) return 0;
    TexCache* t = &textures[victim];
    C3D_TexDelete(&t->tex);
    if (t->idx) {
        free(t->idx);
        t->idx = NULL;
        if (idx_tex_count > 0) idx_tex_count--;
    }
    t->used = 0;
    t->initialized = 0;
    t->dirty = 0;
    t->idx_valid[0] = 0;
    fallback_hand = (victim + 1) % (texture_count ? texture_count : 1);
    dbg_evict++;
    return 1;
}

static void maybe_decode_for_prim(int id, int umin, int vmin, int umax,
                                  int vmax) {
    if (id < 0) return;
    TexCache* t = &textures[id];
    if (t->tile_pending || t->dirty || !t->initialized) {
        if (g_perf_trace) {
            unsigned long long t0 = osGetTime();
            decode_texture_needed(t, umin, vmin, umax, vmax);
            bud_dec += osGetTime() - t0;
        } else {
            decode_texture_needed(t, umin, vmin, umax, vmax);
        }
    }
}

static int clut_mask_class(u16 tpage, u16 clut) {
    dbg_class_calls++;
    int depth = (tpage >> 7) & 3;
    if (depth >= 2) {
        return 2; // direct 15bpp: keep the existing whole-prim behaviour
    }
    int clut_x = (clut & 0x3f) * 16;
    int clut_y = (clut >> 6) & 511;
    const u16* row = &vram[clut_y * VRAM_W];
    int n = depth == 0 ? 16 : 256;
    int stp = 0, plain = 0;
    dbg_class_entries += (unsigned)n;
    for (int i = 0; i < n; i++) {
        u16 c = row[(clut_x + i) & 1023];
        if (c == 0) {
            continue;
        }
        if (c & 0x8000) {
            stp++;
        } else {
            plain++;
        }
    }
    if (!stp) {
        return 1;
    }
    if (!plain) {
        return 2;
    }
    return 3;
}

static int get_texture(u16 tpage, u16 clut, int raw, int variant, int umin,
                       int vmin, int umax, int vmax) {
    (void)raw;
    if (g_prim_skip & 1) {
        return -1; // bisect: no cache lookups, no decode
    }
    // Textured primitives overwhelmingly reuse the previous page/CLUT.
    // Avoid the full cache scan on that hit (24k+ get_texture calls/s).
    census_touch((u32)tpage | ((u32)clut << 9) | ((u32)variant << 18));
    static u16 last_tpage = 0xFFFF, last_clut;
    static int last_id = -1, last_variant = -1;
    static u32 last_win = 0xFFFFFFFF;
    u32 win = win_signature();
    if (last_id >= 0 && tpage == last_tpage && clut == last_clut &&
        variant == last_variant && win == last_win && textures[last_id].used &&
        textures[last_id].tpage == tpage &&
        textures[last_id].clut == clut &&
        textures[last_id].variant == variant &&
        textures[last_id].win_sig == win) {
        textures[last_id].last_used_frame = gpu_frame;
        textures[last_id].referenced = 1;
        maybe_decode_for_prim(last_id, umin, vmin, umax, vmax);
        return last_id;
    }
#if defined(SOTN3DS_GPU_PERF)
    if (!perf_tex_ready) {
        static u32 page[256 * 256];
        static u32 tiled[256 * 256];
        for (int v = 0; v < 256; v++) {
            for (int u = 0; u < 256; u++) {
                u8 r = ((u ^ v) & 16) ? 255 : 0;
                u8 g = (u & 32) ? 255 : 0;
                u8 b = (v & 32) ? 255 : 0;
                page[v * 256 + u] = ((u32)r << 24) | ((u32)g << 16) |
                                    ((u32)b << 8) | 0xFF;
            }
        }
        ps1_tile_rgba8(tiled, page, 256, 256);
        C3D_TexInit(&perf_tex, 256, 256, GPU_RGBA8);
        C3D_TexUpload(&perf_tex, tiled);
        C3D_TexSetFilter(&perf_tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&perf_tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        textures[0].tpage = 0;
        textures[0].clut = 0;
        textures[0].tex = perf_tex;
        textures[0].used = 1;
        textures[0].dirty = 0;
        texture_count = 1;
        perf_tex_ready = 1;
    }
    return 0;
#else
    int id = -1;
    for (int i = 0; i < texture_count; i++) {
        if (textures[i].used && textures[i].tpage == tpage &&
            textures[i].clut == clut && textures[i].variant == variant &&
            textures[i].win_sig == win) {
            id = i;
            textures[i].last_used_frame = gpu_frame;
            textures[i].referenced = 1;
            last_tpage = tpage;
            last_clut = clut;
            last_variant = variant;
            last_id = id;
            dbg_hits++;
            break;
        }
    }
    int new_entry = 0;
    if (id < 0) {
        dbg_misses++;
        new_entry = 1;
        // A failed C3D_TexInit (or invalidation) leaves used=0 slots behind.
        // Reuse them before evicting anything; otherwise texture_count stays
        // at MAX_TEX and the cache can stay poisoned with dead slots forever.
        for (int i = 0; i < texture_count; i++) {
            if (!textures[i].used) {
                id = i;
                break;
            }
        }
        if (id < 0) {
            if (texture_count >= MAX_TEX) {
                int victim = -1;
                // CLOCK / second-chance instead of LRU. LRU is worst-case for a
                // *cyclic* working set - it evicts precisely the entry that is
                // needed next - and this room cycles palettes (keys keep growing
                // over a session while each frame only needs ~100). Second chance
                // gives every recently-used entry one more round before eviction.
                static int clock_hand;
                for (int pass = 0; pass < 3 && victim < 0; pass++) {
                    for (int n = 0; n < texture_count; n++) {
                        int i = (clock_hand + n) % texture_count;
                        if (!textures[i].used) continue;
                        if (textures[i].last_used_frame == gpu_frame) continue;
                        if (textures[i].referenced && pass == 0) {
                            textures[i].referenced = 0; // second chance
                            continue;
                        }
                        victim = i;
                        break;
                    }
                }
                if (victim >= 0) {
                    clock_hand =
                        (victim + 1) % (texture_count ? texture_count : 1);
                }
                if (victim < 0) {
                    // Cache full and every entry used this frame: return -1 (white
                    // texture). Returning 0 hands back a real cache entry, i.e.
                    // silently draws an unrelated page.
                    dbg_novictim++;
                    return -1;
                }
                // NONBLOCK frames may still reference this texture, so it cannot
                // be freed immediately - but stalling the GPU here (the old
                // C3D_FrameSync) costs tens of ms and happens several times per
                // frame when the cache is too small for a room.
                dbg_evict++;
                if (!queue_texture_delete(&textures[victim].tex)) {
                    // Parked-delete ring full (large transition turnover): drain
                    // it synchronously instead of leaking the old handle, then
                    // queue this victim.
                    dbg_texsync++;
                    flush_pending_deletes_now();
                    (void)queue_texture_delete(&textures[victim].tex);
                }
                id = victim;
                dbg_ovf++;
            } else {
                id = texture_count++;
            }
        }
    }
    if (new_entry) {
        TexCache* t = &textures[id];
        t->tpage = tpage;
        t->clut = clut;
        t->variant = (u8)variant;
        t->win_sig = win;
        t->used = 1;
        t->initialized = 0;
        t->dirty = 1;
        t->updates = 0;
        t->last_used_frame = gpu_frame;
        t->referenced = 1;
        t->tile_pending = 1;
        t->needs_flush = 0;
        t->flush_full = 0;
        t->flush_first = 0xFFFF;
        t->flush_last = 0;
        for (int i = 0; i < 16; i++) t->pending_tiles[i] = ~0ULL;
        for (int i = 0; i < 16; i++) t->idx_valid[i] = 0;
        for (int i = 0; i < 4; i++) t->used_mask[i] = 0;
        memset(t->tile_groups, 0, sizeof(t->tile_groups));
        t->dx0 = t->dy0 = 0;
        t->dx1 = t->dy1 = 256;
        t->page_x = (tpage & 0xf) * 64;
        t->page_y = ((tpage >> 4) & 1) * 256;
        t->clut_x = (clut & 0x3f) * 16;
        t->clut_y = (clut >> 6) & 511;
        // PS1 RECTs are halfword-based. 4bpp pages have 64 halfwords,
        // 8bpp 128, 16bpp 256. Convert dirty rects into texel space.
        int depth = (tpage >> 7) & 3;
        t->texel_scale = depth == 0 ? 4 : (depth == 1 ? 2 : 1);
        int tex_ok = C3D_TexInit(&t->tex, 256, 256, GPU_RGBA5551);
        if (!tex_ok) {
            // Out of linear memory: parked deletions may not have counted
            // down yet (large room transition). Drain them now and retry;
            // if there were no parked deletes, reclaim one old cache entry.
            flush_pending_deletes_now();
            tex_ok = C3D_TexInit(&t->tex, 256, 256, GPU_RGBA5551);
        }
        if (!tex_ok) {
            if (evict_cache_entry_now()) {
                tex_ok = C3D_TexInit(&t->tex, 256, 256, GPU_RGBA5551);
            }
        }
        if (!tex_ok) {
            dbg_texfail++;
            printf("gpu: tex init failed tp=%03x cl=%03x\n", tpage, clut);
            t->used = 0;
            return -1;
        }
        C3D_TexSetFilter(&t->tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&t->tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        last_tpage = tpage;
        last_clut = clut;
        last_variant = variant;
        last_id = id;
    }
    maybe_decode_for_prim(id, umin, vmin, umax, vmax);
    return id;
#endif
}

// ---------------------------------------------------------------------------
// Bottom-screen minimap (3DS-only quality-of-life feature).
//
// The castle map is a 256x256 4bpp page the game keeps up to date in VRAM
// (tpage 0x1D / PAL_UNK_1A1: func_800F1B08 paints each revealed room,
// func_800F2120 repaints everything). The top-screen map draws it as
// primitives; here we sample the same decoded page 1:1 on the bottom
// screen, so no stretching is involved, and add the player marker.
// ---------------------------------------------------------------------------
// The map image is pre-rendered at 5 px per map tile (64 tiles = 320 px,
// exactly the screen width; the whole castle fits horizontally). The
// bottom screen shows a 320x240 window of the 320x320 image.
#define MAP_IMG_W 320
#define MAP_IMG_H 320
#define MAP_TILE_PX 5
// PICA200 textures must be power-of-two: the 320x320 image lives in the
// top-left of a 512x512 texture (the rest stays black) and the quads
// sample only [0, 320/512].
#define MAP_TEX_DIM 512
#define MAP_TPAGE 0x1D
// The map image prim (src/dra/624DC.c: fade.mapPrim) samples the 256x256
// page with clut 0x1C0; 0x1A1 belongs to the map frame/window primitives and
// yields an all-zero palette (a black map).
#define MAP_CLUT 0x1C0
#define MAP_BOTTOM_W 320
#define BOTTOM_TAB_H 24
#define MAP_BOTTOM_H 216 // 240 - BOTTOM_TAB_H
#define MAP_TEX_SIZE 256
#define BOTTOM_MAX_VERTS 8192

static C3D_RenderTarget* bottom;
// linearAlloc'd: citro3d hands vertex buffers to the GPU by physical address,
// which only works for linear (FCRAM) memory.
static GpuVertex* bverts;

// Dedicated minimap texture, OUTSIDE the shared texture cache: the map page
// is painted at unpredictable moments (room reveals, stage loads, the SELECT
// screen), and resolving it through the cache mid-frame meant decode-after-
// flush and LRU-eviction hazards. This entry is decoded once at frame start
// when mark_textures_dirty() sees the map page touched, and the bottom pass
// only binds it.
static TexCache map_cache;
static C3D_BufInfo bbuf;
static int bcount;


// Game-side hook: player position in map-tile units (room left/top plus the
// sub-tile offset), or -1 if the map should not be shown. Weak so the
// rasterizer still links in the standalone test targets.
extern int Sotn3dsMapCursor(int* tile_x, int* tile_y) __attribute__((weak));

static void bvert(float x, float y, float u, float v, u32 rgba) {
    if (!bverts || bcount >= BOTTOM_MAX_VERTS) {
        return;
    }
    GpuVertex* o = &bverts[bcount++];
    int tw = bottom ? bottom->frameBuf.width : MAP_BOTTOM_W;
    int th = bottom ? bottom->frameBuf.height : MAP_BOTTOM_H;
    if (tw < th) {
        // Portrait framebuffer (240x320): the buffer is stored rotated, so
        // canvas +x runs down the screen and +y runs left (matches the
        // top-screen portrait branch in add_vertex()).
        o->x = 1.0f - y / (tw * 0.5f);
        o->y = 1.0f - x / (th * 0.5f);
    } else {
        o->x = x / (tw * 0.5f) - 1.0f;
        o->y = 1.0f - y / (th * 0.5f);
    }
    o->z = 0.0f;
    o->w = 1.0f;
    o->u = u;
    o->v = v;
    o->r = ((rgba >> 24) & 0xFF) / 255.0f;
    o->g = ((rgba >> 16) & 0xFF) / 255.0f;
    o->b = ((rgba >> 8) & 0xFF) / 255.0f;
    o->a = (rgba & 0xFF) / 255.0f;
}

// Axis-aligned quad in bottom-screen pixels. (u,v) are in *texels* of a
// 256-wide page for the map, or ignored (white_tex) for solid quads.
static void bquad(float x, float y, float w, float h, float u0, float v0,
                  float u1, float v1, u32 rgba, int flip_v) {
    float a0 = u0 / MAP_TEX_SIZE, b0 = v0 / MAP_TEX_SIZE;
    float a1 = u1 / MAP_TEX_SIZE, b1 = v1 / MAP_TEX_SIZE;
    // (white_tex quads rely on CLAMP_TO_EDGE and pass 0..8; the map passes
    // image pixels, so scale them into the 256-space bquad uses.)
    if (flip_v) { // PS1 row 0 is the top; C3D's V=0 is the bottom
        b0 = 1.0f - b0;
        b1 = 1.0f - b1;
    }
    bvert(x, y, a0, b0, rgba);
    bvert(x + w, y, a1, b0, rgba);
    bvert(x + w, y + h, a1, b1, rgba);
    bvert(x, y, a0, b0, rgba);
    bvert(x + w, y + h, a1, b1, rgba);
    bvert(x, y + h, a0, b1, rgba);
}

// 3x5 pixel digits, one bit per column (left = bit 0)
static const u8 digit3x5[10][5] = {
    {7, 5, 5, 5, 7}, {2, 6, 2, 2, 7}, {7, 1, 7, 4, 7}, {7, 1, 3, 1, 7},
    {5, 5, 7, 1, 1}, {7, 4, 7, 1, 7}, {7, 4, 7, 5, 7}, {7, 1, 2, 2, 2},
    {7, 5, 7, 5, 7}, {7, 5, 7, 1, 7},
};

static void bdigit(int d, float x, float y, float px, u32 rgba) {
    if (d < 0 || d > 9) {
        return;
    }
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            if (digit3x5[d][row] & (1 << (2 - col))) {
                bquad(x + col * px, y + row * px, px, px, 0, 0, 8, 8, rgba,
                      0);
            }
        }
    }
}

static const u8 letter3x5[26][5] = {
    {2, 5, 7, 5, 5}, // A
    {6, 5, 6, 5, 6}, // B
    {7, 4, 4, 4, 7}, // C
    {6, 5, 5, 5, 6}, // D
    {7, 4, 6, 4, 7}, // E
    {7, 4, 6, 4, 4}, // F
    {7, 4, 5, 5, 7}, // G
    {5, 5, 7, 5, 5}, // H
    {7, 2, 2, 2, 7}, // I
    {1, 1, 1, 5, 2}, // J
    {5, 5, 6, 5, 5}, // K
    {4, 4, 4, 4, 7}, // L
    {5, 7, 7, 5, 5}, // M
    {5, 7, 5, 5, 5}, // N
    {7, 5, 5, 5, 7}, // O
    {7, 5, 7, 4, 4}, // P
    {7, 5, 5, 7, 1}, // Q
    {7, 5, 7, 6, 5}, // R
    {7, 4, 7, 1, 7}, // S
    {7, 2, 2, 2, 2}, // T
    {5, 5, 5, 5, 7}, // U
    {5, 5, 5, 5, 2}, // V
    {5, 5, 7, 7, 5}, // W
    {5, 5, 2, 5, 5}, // X
    {5, 5, 2, 2, 2}, // Y
    {7, 1, 2, 4, 7}, // Z
};
static const u8 glyph_colon[5] = {0, 2, 0, 2, 0};
static const u8 glyph_slash[5] = {1, 1, 2, 4, 4};
static const u8 glyph_dash[5] = {0, 0, 7, 0, 0};
static const u8 glyph_dot[5] = {0, 0, 0, 0, 2};

static void bchar(char c, float x, float y, float px, u32 rgba) {
    const u8* g = NULL;
    if (c >= 'a' && c <= 'z') {
        c = (char)(c - 'a' + 'A');
    }
    if (c >= '0' && c <= '9') {
        g = digit3x5[c - '0'];
    } else if (c >= 'A' && c <= 'Z') {
        g = letter3x5[c - 'A'];
    } else if (c == ':') {
        g = glyph_colon;
    } else if (c == '/') {
        g = glyph_slash;
    } else if (c == '-') {
        g = glyph_dash;
    } else if (c == '.') {
        g = glyph_dot;
    }
    if (!g) return;
    for (int row = 0; row < 5; row++) {
        for (int col = 0; col < 3; col++) {
            if (g[row] & (1 << (2 - col))) {
                bquad(x + col * px, y + row * px, px, px, 0, 0, 8, 8, rgba,
                      0);
            }
        }
    }
}

static float btext_width(const char* s, float px) {
    size_t n = strlen(s);
    return n ? (float)(n * 4 - 1) * px : 0.0f;
}

static void btext(const char* s, float x, float y, float px, u32 rgba) {
    for (; *s; s++, x += 4.0f * px) {
        if (*s != ' ') {
            bchar(*s, x, y, px, rgba);
        }
    }
}

static void btext_center(const char* s, float cx, float y, float px,
                         u32 rgba) {
    btext(s, cx - btext_width(s, px) * 0.5f, y, px, rgba);
}

// ---------------------------------------------------------------------------
// Bottom-screen tabs and 3DS Settings.
//
// Keep tabs data-driven so more can be appended later (Map | Settings | ...).
// Each tab's draw/touch logic is selected by bottom_tab; touch regions match
// the drawn layout below.
// ---------------------------------------------------------------------------
enum BottomTab {
    BOTTOM_TAB_MAP = 0,
    BOTTOM_TAB_SETTINGS,
    BOTTOM_TAB_COUNT,
};

static const char* const bottom_tab_labels[BOTTOM_TAB_COUNT] = {
    "MAP",
    "SETTINGS",
};
static int bottom_tab = BOTTOM_TAB_MAP;

static int bottom_tab_width(int i) {
    return 14 + (int)strlen(bottom_tab_labels[i]) * 8;
}

static int bottom_tab_at(int x) {
    int cx = 4;
    int i;

    for (i = 0; i < BOTTOM_TAB_COUNT; i++) {
        int w = bottom_tab_width(i);
        if (x >= cx && x < cx + w) {
            return i;
        }
        cx += w + 4;
    }
    return -1;
}

static void draw_bottom_tabs(void) {
    int x = 4;
    int i;

    bquad(0.0f, 0.0f, 320.0f, (float)BOTTOM_TAB_H, 0, 0, 8, 8,
          0x0B1018FFu, 0);
    bquad(0.0f, (float)BOTTOM_TAB_H - 1.0f, 320.0f, 1.0f, 0, 0, 8, 8,
          0x34404EFFu, 0);
    for (i = 0; i < BOTTOM_TAB_COUNT; i++) {
        int w = bottom_tab_width(i);
        int active = i == bottom_tab;
        bquad((float)x, 2.0f, (float)w, (float)(BOTTOM_TAB_H - 4), 0, 0, 8, 8,
              active ? 0x2E5F92FFu : 0x1B222CFFu, 0);
        if (active) {
            bquad((float)x, (float)(BOTTOM_TAB_H - 4), (float)w, 2.0f, 0, 0,
                  8, 8, 0x7AB8F0FFu, 0);
        }
        btext(bottom_tab_labels[i], (float)(x + 7), 7.0f, 2.0f,
              active ? 0xFFFFFFFFu : 0x9FB0C4FFu);
        x += w + 4;
    }
}

static void settings_button_rect(int i, float* x, float* y, float* w,
                                 float* h) {
    *x = 8.0f + (float)i * 104.0f;
    *y = 98.0f;
    *w = 96.0f;
    *h = 36.0f;
}

static void settings_fps_rect(float* x, float* y, float* w, float* h) {
    *x = 208.0f;
    *y = 202.0f;
    *w = 104.0f;
    *h = 28.0f;
}

static void draw_bottom_settings(void) {
    static const char* const labels[3] = {"4:3", "NO STRETCH", "WIDE"};
    u32 title = 0xFFFFFFFFu;
    u32 label = 0x9FB4C8FFu;
    u32 hint = 0x7F8FA3FFu;
    int selected = Sotn3dsSettingsDisplayMode();
    if (selected < 0 || selected > 2) {
        selected = 0;
    }
    int i;

    bquad(0.0f, (float)BOTTOM_TAB_H, 320.0f,
          (float)(240 - BOTTOM_TAB_H), 0, 0, 8, 8, 0x141B24FFu, 0);
    btext("3DS SETTINGS", 12.0f, 34.0f, 2.0f, title);
    bquad(12.0f, 50.0f, 296.0f, 1.0f, 0, 0, 8, 8, 0x34404EFFu, 0);
    btext("DISPLAY", 12.0f, 60.0f, 2.0f, 0x7AB8F0FFu);
    btext("ASPECT", 12.0f, 78.0f, 2.0f, label);
    for (i = 0; i < 3; i++) {
        float bx, by, bw, bh;
        int active = i == selected;
        settings_button_rect(i, &bx, &by, &bw, &bh);
        bquad(bx, by, bw, bh, 0, 0, 8, 8,
              active ? 0x7AB8F0FFu : 0x3A4656FFu, 0);
        bquad(bx + 2.0f, by + 2.0f, bw - 4.0f, bh - 4.0f, 0, 0, 8, 8,
              active ? 0x2E5F92FFu : 0x202731FFu, 0);
        btext_center(labels[i], bx + bw * 0.5f, by + 13.0f, 2.0f,
                     active ? 0xFFFFFFFFu : 0xC0CCD8FFu);
    }
    btext("4:3: 320X240 CENTERED", 12.0f, 146.0f, 2.0f,
          selected == 0 ? title : hint);
    btext("NO STRETCH: 256X240 1:1", 12.0f, 162.0f, 2.0f,
          selected == 1 ? title : hint);
    btext("WIDE: 400X240 GAMEPLAY (72PX SIDES)", 12.0f, 178.0f, 2.0f,
          selected == 2 ? title : hint);

    bquad(12.0f, 194.0f, 296.0f, 1.0f, 0, 0, 8, 8, 0x34404EFFu, 0);
    btext("FPS COUNTER", 12.0f, 211.0f, 2.0f, label);
    {
        float bx, by, bw, bh;
        int active = show_fps;
        settings_fps_rect(&bx, &by, &bw, &bh);
        bquad(bx, by, bw, bh, 0, 0, 8, 8,
              active ? 0x7AB8F0FFu : 0x3A4656FFu, 0);
        bquad(bx + 2.0f, by + 2.0f, bw - 4.0f, bh - 4.0f, 0, 0, 8, 8,
              active ? 0x2E5F92FFu : 0x202731FFu, 0);
        btext_center(active ? "ON" : "OFF", bx + bw * 0.5f, by + 9.0f, 2.0f,
                     active ? 0xFFFFFFFFu : 0xC0CCD8FFu);
    }
}

static void bottom_ui_touch(int x, int y) {
    Sotn3dsDisplayMode mode;

    if (y < BOTTOM_TAB_H) {
        int tab = bottom_tab_at(x);
        if (tab >= 0) {
            bottom_tab = tab;
        }
        return;
    }
    if (bottom_tab != BOTTOM_TAB_SETTINGS) {
        return;
    }
    if (y >= 98 && y < 134) {
        if (x >= 8 && x < 104) {
            mode = SOTN3DS_DISPLAY_4_3;
        } else if (x >= 112 && x < 208) {
            mode = SOTN3DS_DISPLAY_NO_STRETCH;
        } else if (x >= 216 && x < 312) {
            mode = SOTN3DS_DISPLAY_WIDE;
        } else {
            return;
        }
        if (mode != Sotn3dsSettingsDisplayMode()) {
            Sotn3dsSettingsSetDisplayMode(mode);
            display_no_stretch = mode == SOTN3DS_DISPLAY_NO_STRETCH;
            display_wide = mode == SOTN3DS_DISPLAY_WIDE;
            Sotn3dsWideSetEnabled(display_wide);
        }
        return;
    }
    {
        float bx, by, bw, bh;
        settings_fps_rect(&bx, &by, &bw, &bh);
        if ((float)x >= bx && (float)x < bx + bw && (float)y >= by &&
            (float)y < by + bh) {
            show_fps = !Sotn3dsSettingsShowFps();
            Sotn3dsSettingsSetShowFps(show_fps);
        }
    }
}

// Push a decoded texture's pixels to memory the GPU can see. The bottom
// minimap decodes *after* the main flush pass, so it calls this directly.
static void flush_texture(TexCache* t) {
    if (t->flush_full || t->flush_first > t->flush_last) {
        C3D_TexFlush(&t->tex);
    } else {
        // 8x8 RGBA5551 tile = 128 bytes; tiled layout is tile-linear.
        size_t off = (size_t)t->flush_first * 128;
        size_t len = (size_t)(t->flush_last - t->flush_first + 1) * 128;
        GSPGPU_FlushDataCache((u8*)t->tex.data + off, len);
    }
    t->needs_flush = 0;
    t->flush_full = 0;
}

static int content_w(void) {
    int w = area_x1 - area_x0 + 1;
    return (w >= 64 && w <= 640) ? w : 256;
}
static int content_h(void) {
    int h = area_y1 - area_y0 + 1;
    return (h >= 64 && h <= 480) ? h : 240;
}

static void add_vertex(const SwVertex* v, int tex, float u, float vv, int r,
                       int g, int b, int a, int blend) {
    if (vcount >= MAX_VTX) {
        return;
    }
    int sx = v->x;
    int sy = v->y;
    // Draw buffers can be 256/320/512/640 wide and offset by their draw
    // area (stage: 0/256; title/menu: 0..639, second buffer y=0x100).
    // Normalise to the active draw buffer, then fit its width into the
    // centered 320-wide 3DS area.
    int src_w = content_w();
    int src_h = content_h();
    sx -= area_x0;
    sy -= area_y0;
    if (grid_source != grid_target) {
        sx = (sx * (int)grid_target) / (int)grid_source;
    }
    float px = display_map_x((float)sx, src_w, src_h);
    float py = display_map_y((float)sy, src_w, src_h);
    int tw = top ? top->frameBuf.width : 240;
    int th = top ? top->frameBuf.height : 400;
    GpuVertex* out = &vertices[gpu_frame & 1][vcount++];
    if (tw < th) {
        // Portrait framebuffer: target x = screen y, target y = screen x.
        out->x = 1.0f - py / (tw * 0.5f);
        out->y = 1.0f - px / (th * 0.5f);
    } else {
        out->x = px / (tw * 0.5f) - 1.0f;
        out->y = 1.0f - py / (th * 0.5f);
    }
    out->z = 0.0f; // depth is carried on the CPU, never in the vertex z
    out->w = 1.0f;
    out->u = (u + uv_bias_u) / 256.0f;
    // C3D texture V=0 is the bottom of the texture; PS1 pages decode with
    // row 0 at the top. Flip V when sampling page textures.
    out->v = 1.0f - (vv + uv_bias_v) / 256.0f;
    out->r = (float)r / 255.0f;
    out->g = (float)g / 255.0f;
    out->b = (float)b / 255.0f;
    out->a = (float)a / 255.0f;
    {
        // Right eye: the SAME vertex, shifted by its depth. This has to come
        // after every field is written - copying earlier shipped stale
        // texture coordinates and colours (the garbled, colour-flashing right
        // eye). cmds[] are shared: both buffers have identical layouts.
        GpuVertex* rb = vertices_r[gpu_frame & 1];
        if (stereo_active && rb && vcount <= MAX_VTX) {
            float d = cur_depth;
            GpuVertex* r = &rb[vcount - 1];
            *r = *out;
            r->x -= stereo_sx * d;
            r->y -= stereo_sy * d;
        }
    }
    if (ccount == 0 || cmds[ccount - 1].tex != tex ||
        cmds[ccount - 1].blend != blend) {
        if (ccount >= MAX_CMD) {
            return;
        }
        cmds[ccount].tex = tex;
        cmds[ccount].blend = blend;
        cmds[ccount].first = vcount - 1;
        cmds[ccount].count = 1;
        ccount++;
    } else {
        cmds[ccount - 1].count++;
    }
}

// PS1 textured modulation has a 2x gain: out = min(255, texel * color / 128).
// The vertex color 0x80 is neutral/full brightness (SOTN's title/menu prims
// use SetPrimGrey(0x80)); the C3D shader multiplies by color/255, so pre-scale
// textured non-raw vertex colors by 2 (saturating) to match PS1/software.
// Untextured primitives use the 8-bit color directly.
static inline int ps1_tex_color(int c) { return c > 127 ? 255 : c * 2; }

// `alpha` is the PS1 flat semi-transparency factor (0x80 = 0.5 for mode 0,
// 0x40 = 0.25 for mode 3, 0xff for modes 1/2 and for opaque passes). The
// fragment alpha is MODULATE(texAlpha, alpha), so the mask variants decide
// *which* texels blend and this decides *how much*.
static void add_triangle(SwVertex a, SwVertex b, SwVertex c, int tex, int raw,
                         int textured, float ua, float va, float ub, float vb,
                         float uc, float vc, int alpha, int blend) {
    if (g_prim_skip & 2) {
        return; // bisect: no vertex building
    }
    int cr = textured ? (raw ? 255 : ps1_tex_color(a.r)) : a.r;
    int cg = textured ? (raw ? 255 : ps1_tex_color(a.g)) : a.g;
    int cb = textured ? (raw ? 255 : ps1_tex_color(a.b)) : a.b;
    add_vertex(&a, tex, textured ? ua : 0, textured ? va : 0, cr, cg, cb,
               alpha, blend);
    cr = textured ? (raw ? 255 : ps1_tex_color(b.r)) : b.r;
    cg = textured ? (raw ? 255 : ps1_tex_color(b.g)) : b.g;
    cb = textured ? (raw ? 255 : ps1_tex_color(b.b)) : b.b;
    add_vertex(&b, tex, textured ? ub : 0, textured ? vb : 0, cr, cg, cb,
               alpha, blend);
    cr = textured ? (raw ? 255 : ps1_tex_color(c.r)) : c.r;
    cg = textured ? (raw ? 255 : ps1_tex_color(c.g)) : c.g;
    cb = textured ? (raw ? 255 : ps1_tex_color(c.b)) : c.b;
    add_vertex(&c, tex, textured ? uc : 0, textured ? vc : 0, cr, cg, cb,
               alpha, blend);
}

static SwVertex vertex_xy(u32 word, u32 color) {
    SwVertex v = {0};
    v.x = Sign11(word) + draw_offset_x;
    v.y = Sign11(word >> 16) + draw_offset_y;
    v.r = color & 0xff;
    v.g = (color >> 8) & 0xff;
    v.b = (color >> 16) & 0xff;
    return v;
}

static void add_sprite(SwVertex o, int w, int h, int u, int v, int tex, int raw,
                       int textured, int alpha, int blend) {
    if (g_prim_skip & 2) {
        return; // bisect: no vertex building
    }
    SwVertex a = o;
    SwVertex b = {o.x + w, o.y, 0, 0, o.r, o.g, o.b};
    SwVertex c = {o.x + w, o.y + h, 0, 0, o.r, o.g, o.b};
    SwVertex d = {o.x, o.y + h, 0, 0, o.r, o.g, o.b};
    int t = textured ? tex : -1;
    int cr = textured ? (raw ? 255 : ps1_tex_color(a.r)) : a.r;
    int cg = textured ? (raw ? 255 : ps1_tex_color(a.g)) : a.g;
    int cb = textured ? (raw ? 255 : ps1_tex_color(a.b)) : a.b;
    float u0 = (float)u + uv_inset_u;
    float u1 = (float)u + (float)w - uv_inset_u;
    add_vertex(&a, t, u0, v, cr, cg, cb, alpha, blend);
    add_vertex(&b, t, u1, v, cr, cg, cb, alpha, blend);
    add_vertex(&c, t, u1, v + h, cr, cg, cb, alpha, blend);
    add_vertex(&a, t, u0, v, cr, cg, cb, alpha, blend);
    add_vertex(&c, t, u1, v + h, cr, cg, cb, alpha, blend);
    add_vertex(&d, t, u0, v + h, cr, cg, cb, alpha, blend);
}

static void C3D_TracePoly(const char* kind, int code, u16 tpage, u16 clut,
                         const SwVertex* v, int n, int w, int h) {
    int xy[8], uv[8];
    for (int i = 0; i < n; i++) {
        xy[i * 2] = v[i].x;
        xy[i * 2 + 1] = v[i].y;
        uv[i * 2] = v[i].u;
        uv[i * 2 + 1] = v[i].v;
    }
    PrimTracePrim("c3d", code, kind[0], tpage, clut, n, xy, uv, w, h,
                  area_x0, area_y0, area_x1, area_y1, draw_offset_x,
                  draw_offset_y, (int)grid_source, (int)grid_target,
                  texture_window);
    PrimTraceVram("c3d", vram, VRAM_W, VRAM_H);
}

static void off_flush_dirty(void);
static int offscreen_area_active(void);
static void off_clut_invalidate(void);

static void C3D_Reset(void) {
    cur_tpage = 0;
    draw_offset_x = draw_offset_y = 0;
    area_x0 = area_y0 = 0;
    area_x1 = VRAM_W - 1;
    area_y1 = VRAM_H - 1;
    grid_source = grid_target = 1;
    mask_set = mask_preserve = 0;
}

// Timing wrapper: measured in this TU so it cannot be elided by LTO, and the
// duration is a true per-call value (a timer inside the callee would measure
// the gaps between calls instead).
static int C3D_PushPrimImpl(u_long* words, int max_len);

static unsigned long long pust_ticks;

static int C3D_PushPrim(u_long* words, int max_len) {
    if (!g_perf_trace) {
        return C3D_PushPrimImpl(words, max_len);
    }
    // ARM11 system tick: a cheap register read, unlike osGetTime(). The
    // instrumentation must not dominate what it measures (430 calls/frame).
    s64 t0 = svcGetSystemTick();
    int ret = C3D_PushPrimImpl(words, max_len);
    pust_ticks += (unsigned long long)(svcGetSystemTick() - t0);
    g_Sotn3dsTPushCalls++;
    return ret;
}

static void C3D_SetTexpageMode(ParamDrawTexpageMode* p) {
    cur_tpage = (*(u16*)p) & 0x1ff;
}

static void C3D_SetTextureWindow(unsigned int mx, unsigned int my,
                                 unsigned int ox, unsigned int oy) {
    if (texture_window[0] == (int)mx && texture_window[1] == (int)my &&
        texture_window[2] == (int)ox && texture_window[3] == (int)oy) {
        return;
    }
    texture_window[0] = mx;
    texture_window[1] = my;
    texture_window[2] = ox;
    texture_window[3] = oy;
    mx &= 31;
    my &= 31;
    twin_and_x = (u8) ~(mx * 8);
    twin_and_y = (u8) ~(my * 8);
    twin_or_x = (u8)((ox & mx) * 8);
    twin_or_y = (u8)((oy & my) * 8);
    // No invalidation: the window is part of the cache key now. Marking every
    // entry dirty here made the next use of each texture re-decode a whole
    // 256x256 page - four of those per frame is the Underground Caverns water
    // room's 73 ms.
}

static void C3D_SetAreaStart(int x, int y) {
    int was_off = offscreen_area_active();
    area_x0 = x;
    area_y0 = y;
    if (was_off && !offscreen_area_active()) off_flush_dirty();
}
static void C3D_SetAreaEnd(int x, int y) {
    area_x1 = x;
    area_y1 = y;
    if (base_area_pending) {
        base_area_x0 = area_x0;
        base_area_x1 = area_x1;
        base_area_y0 = area_y0;
        base_area_y1 = area_y1;
        base_area_valid = 1;
        base_area_pending = 0;
    }
    if (!offscreen_area_active()) off_flush_dirty();
}
static void C3D_SetOffset(int x, int y) {
    draw_offset_x = Sign11(x);
    draw_offset_y = Sign11(y);
}
static int C3D_SetHorizontalGrid(unsigned int source, unsigned int target) {
    if (!source || !target) return -1;
    grid_source = source;
    grid_target = target;
    return 0;
}
static void C3D_SetMask(int bit0, int bit1) {
    mask_set = bit0 != 0;
    mask_preserve = bit1 != 0;
}

static void invalidate_textures(void) {
#if defined(SOTN3DS_GPU_PERF)
    // The performance spike uses a single permanent placeholder texture.
    return;
#endif
    for (int i = 0; i < texture_count; i++) {
        if (textures[i].used) {
            C3D_TexDelete(&textures[i].tex);
            textures[i].used = 0;
        }
    }
    texture_count = 0;
}

static int rect_intersects(int ax, int ay, int aw, int ah, int bx, int by,
                           int bw, int bh) {
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

static void mark_textures_dirty(PS1_RECT* rect, const u64* changed_cols) {
#if defined(SOTN3DS_GPU_NO_DIRTY)
    return;
#endif
    for (int i = 0; i < texture_count; i++) {
        TexCache* t = &textures[i];
        if (!t->used || t->dirty == 2) continue;
        int scale = t->texel_scale;
        int page_w = 256 / scale;
        // Only a palette-sized write can be a real CLUT change; page data can
        // overlap the CLUT row in VRAM, so do not invalidate every page for it.
        int hit_clut = rect->h <= 2 &&
                       rect_intersects(rect->x, rect->y, rect->w, rect->h,
                                       t->clut_x, t->clut_y, 256, 2);
        int hit_page = rect_intersects(rect->x, rect->y, rect->w, rect->h,
                                       t->page_x, t->page_y, page_w, 256);
        if (!hit_clut && !hit_page) continue;
        t->updates++;
        dbg_dirty++;
        if (hit_clut) {
            int palette_used = 0;
            if (t->initialized && changed_cols) {
                for (int index = 1; index < 256; index++) {
                    if (!(t->used_mask[index >> 6] & (1ULL << (index & 63))))
                        continue;
                    int vx = t->clut_x + index;
                    if (vx < 0 || vx >= VRAM_W) continue;
                    if (changed_cols[vx >> 6] & (1ULL << (vx & 63))) {
                        palette_used = 1;
                        break;
                    }
                }
            } else {
                palette_used = 1;
            }
            if (palette_used) {
                if (t->initialized && changed_cols) {
                    // Partial palette update: only tiles that use one of the
                    // changed indices need re-expansion. A full redecode here
                    // was the main decode cost at 30 fps.
                    u8 changed_groups = 0;
                    for (int gi = 0; gi < 8; gi++) {
                        for (int k = 0; k < 32; k++) {
                            int vx = t->clut_x + gi * 32 + k;
                            if (vx < 0 || vx >= VRAM_W) continue;
                            if (changed_cols[vx >> 6] &
                                (1ULL << (vx & 63))) {
                                changed_groups |= 1 << gi;
                                break;
                            }
                        }
                    }
                    if (changed_groups) {
                        int any = 0;
                        for (int tile = 0; tile < 1024; tile++) {
                            if (!(t->tile_groups[tile] & changed_groups))
                                continue;
                            t->pending_tiles[tile >> 6] |=
                                1ULL << (tile & 63);
                            any = 1;
                        }
                        if (any) {
                            t->tile_pending = 1;
                            t->dirty = 1;
                        }
                        continue;
                    }
                    continue; // no visible palette change on this page
                }
                for (int w = 0; w < 16; w++) t->pending_tiles[w] = ~0ULL;
                t->tile_pending = 1;
                t->dirty = 1;
                continue;
            }
        }
        if (!hit_page) continue;
        int x0 = CLAMP((rect->x - t->page_x) * scale, 0, 256);
        int y0 = CLAMP(rect->y - t->page_y, 0, 256);
        int x1 = CLAMP((rect->x + rect->w - t->page_x) * scale, 0, 256);
        int y1 = CLAMP(rect->y + rect->h - t->page_y, 0, 256);
        if (x0 >= x1 || y0 >= y1) continue;
        int tx0 = x0 / 8, ty0 = y0 / 8;
        int tx1 = (x1 + 7) / 8, ty1 = (y1 + 7) / 8;
        // PS1 quads can sample one texel outside their LoadImage rect.
        if (tx0 > 0) tx0--;
        if (ty0 > 0) ty0--;
        if (tx1 < 32) tx1++;
        if (ty1 < 32) ty1++;
        for (int ty = ty0; ty < ty1; ty++)
            for (int tx = tx0; tx < tx1; tx++) {
                int tile = ty * 32 + tx;
                t->pending_tiles[tile >> 6] |= 1ULL << (tile & 63);
                t->idx_valid[tile >> 6] &= ~(1ULL << (tile & 63));
            }
        t->tile_pending = 1;
        t->dirty = 1;
    }
}

// PS1 DRAWENV background fill: SetDrawEnv emits a 0x02 fill rectangle for
// the whole draw area when isbg is set. On the PS1 that clears the visible
// framebuffer to r0/g0/b0; the C3D renderer builds the screen from recorded
// primitives, so record an opaque content-area quad as the first command of
// the frame (expanded into the wide margins when wide view is active).
static void record_drawenv_background(int r, int g, int b) {
    if (!top || !base_area_valid || base_area_pending ||
        offscreen_area_active()) {
        return;
    }
    if (vcount != 0 || ccount != 0) {
        return; // only the frame's leading background fill
    }
    int src_w = content_w();
    int src_h = content_h();
    if (src_w != base_area_x1 - base_area_x0 + 1 ||
        src_h != base_area_y1 - base_area_y0 + 1) {
        return;
    }
    int wide = wide_stage_active(src_w, src_h) ? g_WideX : 0;
    int x0 = area_x0 - wide;
    int x1 = area_x0 + src_w + wide;
    int y0 = area_y0;
    int y1 = area_y0 + src_h;
    SwVertex v0 = {.x = x0, .y = y0, .r = r, .g = g, .b = b};
    SwVertex v1 = {.x = x1, .y = y0, .r = r, .g = g, .b = b};
    SwVertex v2 = {.x = x1, .y = y1, .r = r, .g = g, .b = b};
    SwVertex v3 = {.x = x0, .y = y1, .r = r, .g = g, .b = b};
    int saved_depth = cur_depth;
    cur_depth = 0;
    add_triangle(v0, v1, v2, -1, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0);
    add_triangle(v0, v2, v3, -1, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0);
    cur_depth = saved_depth;
}

static void C3D_ClearImage(PS1_RECT* rect, u_char r, u_char g, u_char b) {
    unsigned long long ld_t0 = g_perf_trace ? osGetTime() : 0;
    if (base_area_valid && rect->x == base_area_x0 &&
        rect->y == base_area_y0 &&
        rect->w == base_area_x1 - base_area_x0 + 1 &&
        rect->h == base_area_y1 - base_area_y0 + 1) {
        record_drawenv_background(r, g, b);
    }
    off_clut_invalidate();
    bud_ldcalls++;
    u16 color = PackColor(r >> 3, g >> 3, b >> 3);
    int x0 = CLAMP(rect->x, 0, VRAM_W);
    int y0 = CLAMP(rect->y, 0, VRAM_H);
    int x1 = CLAMP(rect->x + rect->w, 0, VRAM_W);
    int y1 = CLAMP(rect->y + rect->h, 0, VRAM_H);
    int changed = 0;
    u64 changed_cols[16] = {0};
    for (int y = y0; y < y1; y++)
        for (int x = x0; x < x1; x++) {
            u16* p = &vram[y * VRAM_W + x];
            if (*p != color) {
                *p = color;
                changed = 1;
                if (x >= 0 && x < VRAM_W)
                    changed_cols[x >> 6] |= 1ULL << (x & 63);
            }
        }
    if (g_perf_trace) bud_ld += osGetTime() - ld_t0;
    if (changed) mark_textures_dirty(rect, changed_cols);
}

static void C3D_LoadImage(PS1_RECT* rect, u_long* data) {
    unsigned long long ld_t0 = g_perf_trace ? osGetTime() : 0;
    off_clut_invalidate();
    bud_ldcalls++;
    const u16* src = (const u16*)data;
    // Fast path for page/sprite writes: row memcmp + memcpy instead of a
    // per-pixel diff. This is the hot path for player/afterimage reloads.
    if (rect->h > 2 && rect->w > 0 && rect->x >= 0 && rect->y >= 0 &&
        rect->x + rect->w <= VRAM_W && rect->y + rect->h <= VRAM_H) {
        int changed = 0;
        u64 changed_cols[16] = {0};
        for (int y = 0; y < rect->h; y++) {
            u16* dst = &vram[(rect->y + y) * VRAM_W + rect->x];
            const u16* srcrow = &src[y * rect->w];
            if (memcmp(dst, srcrow, (size_t)rect->w * sizeof(u16)) != 0) {
                int x;
                for (x = 0; x < rect->w; x++) {
                    if (dst[x] != srcrow[x]) {
                        int vx = rect->x + x;
                        if ((unsigned)vx < VRAM_W) {
                            changed_cols[vx >> 6] |= 1ULL << (vx & 63);
                        }
                    }
                }
                memcpy(dst, srcrow, (size_t)rect->w * sizeof(u16));
                changed = 1;
            }
        }
        if (changed) {
            if (g_perf_trace) bud_ld += osGetTime() - ld_t0;
            // Passing the column mask keeps CLUT-only writes on the partial
            // (tile-precise) path instead of a full page re-decode.
            mark_textures_dirty(rect, changed_cols);
            return;
        }
        if (g_perf_trace) bud_ld += osGetTime() - ld_t0;
        return;
    }
    int changed = 0;
    u64 changed_cols[16] = {0};
    for (int y = 0; y < rect->h; y++)
        for (int x = 0; x < rect->w; x++) {
            int vx = rect->x + x, vy = rect->y + y;
            if ((unsigned)vx < VRAM_W && (unsigned)vy < VRAM_H) {
                u16 v = src[y * rect->w + x];
                u16* dst = &vram[vy * VRAM_W + vx];
                if (*dst != v) {
                    *dst = v;
                    changed = 1;
                    changed_cols[vx >> 6] |= 1ULL << (vx & 63);
                }
            }
        }
    if (g_perf_trace) bud_ld += osGetTime() - ld_t0;
    if (changed) mark_textures_dirty(rect, changed_cols);
}
static void C3D_StoreImage(PS1_RECT* rect, u_long* data) {
    u16* dst = (u16*)data;
    for (int y = 0; y < rect->h; y++)
        for (int x = 0; x < rect->w; x++) {
            int vx = rect->x + x, vy = rect->y + y;
            dst[y * rect->w + x] =
                ((unsigned)vx < VRAM_W && (unsigned)vy < VRAM_H)
                    ? vram[vy * VRAM_W + vx]
                    : 0;
        }
}
static void C3D_MoveImage(PS1_RECT* rect, unsigned int x, unsigned int y) {
    off_clut_invalidate();
    // Must be bounds-safe: the character-select mod scrolls portrait/panel
    // rects, and an unchecked out-of-range VRAM write corrupts globals
    // (observed as absurd ccount/vcount followed by a GPUCMD svcBreak).
    int sx = rect->x, sy = rect->y;
    int dx = (int)x, dy = (int)y;
    int w = rect->w, h = rect->h;
    if (w <= 0 || h <= 0) return;
    if (sx < 0) { w += sx; dx -= sx; sx = 0; }
    if (sy < 0) { h += sy; dy -= sy; sy = 0; }
    if (dx < 0) { w += dx; sx -= dx; dx = 0; }
    if (dy < 0) { h += dy; sy -= dy; dy = 0; }
    if (sx >= VRAM_W || sy >= VRAM_H || dx >= VRAM_W || dy >= VRAM_H) return;
    if (w > VRAM_W - sx) w = VRAM_W - sx;
    if (w > VRAM_W - dx) w = VRAM_W - dx;
    if (h > VRAM_H - sy) h = VRAM_H - sy;
    if (h > VRAM_H - dy) h = VRAM_H - dy;
    if (w <= 0 || h <= 0) return;

    // PS1 framebuffer-source MoveImage (Summon Spirit: copies the displayed
    // 64x64 background into VRAM page 0x118 for its warped quads). The direct
    // C3D path normally has no software framebuffer, so the old VRAM-to-VRAM
    // copy read stale texture bytes and the spell drew a black square.
    // Stage framebuffers are 256-wide at VRAM x=0/256, y=0..239; all other
    // MoveImage callers are texture/CLUT copies at y>=240 (dialogue glyphs,
    // font/shop strips) and keep the VRAM path.
    int framebuffer_src = prev_frame_map.valid && top &&
                          top->frameBuf.colorBuf &&
                          prev_frame_map.src_w == 256 &&
                          rect->y >= 0 && rect->y + rect->h <= 0x100 &&
                          rect->x >= 0 && rect->x + rect->w <= 0x200;
    if (framebuffer_src && fb_capture_count < MAX_FB_CAPTURES) {
        FbCapture* c = &fb_captures[fb_capture_count++];
        c->sx = sx; c->sy = sy; c->w = w; c->h = h;
        c->dx = dx; c->dy = dy;
        c->shade = 0; c->r = c->g = c->b = 0;
        return;
    }
    for (int row = 0; row < h; row++)
        memmove(&vram[(dy + row) * VRAM_W + dx],
                &vram[(sy + row) * VRAM_W + sx],
                (size_t)w * sizeof(u16));
    {
        PS1_RECT dst = { (short)dx, (short)dy, (short)w, (short)h };
        mark_textures_dirty(&dst, NULL);
    }
}

// Execute queued framebuffer-source MoveImage copies from the last presented
// top target into PS1 VRAM. Must run after C3D_FrameBegin (previous GPU frame
// complete) and before draw_top_scene clears the target. Uses the previous
// frame's viewport snapshot (prev_frame_map), not the current globals.
// PICA200 8x8 framebuffer tile: pixels are stored in Morton (Z) order within
// the tile (x bits at even positions, y bits at odd positions).
static inline int fb_morton3(int x, int y) {
    return ((x & 1) << 0) | ((y & 1) << 1) | ((x & 2) << 1) |
           ((y & 2) << 2) | ((x & 4) << 2) | ((y & 4) << 3);
}

static void C3D_ProcessFbCaptures(void) {
    off_clut_invalidate();
    if (fb_capture_count <= 0) return;
    int n = fb_capture_count;
    fb_capture_count = 0;
    if (!top || !top->frameBuf.colorBuf || !prev_frame_map.valid) return;
    int tw = top->frameBuf.width;
    int th = top->frameBuf.height;
    u32* fb = (u32*)top->frameBuf.colorBuf;
    svcInvalidateProcessDataCache(CUR_PROCESS_HANDLE, (u32)fb,
                                  (u32)(tw * th * 4));
    int src_w = prev_frame_map.src_w;
    int src_h = prev_frame_map.src_h;
    for (int k = 0; k < n; k++) {
        FbCapture* c = &fb_captures[k];
        int screen_x = c->sx;
        if (screen_x >= src_w) screen_x -= src_w;
        for (int row = 0; row < c->h; row++) {
            int ps1_y = c->sy + row;
            float sy_n = (float)(ps1_y - prev_frame_map.area_y0) + 0.5f;
            int tpy;
            if (prev_frame_map.native_fit) {
                tpy = (TOP_CANVAS_H - src_h) / 2 + (int)sy_n;
            } else {
                tpy = (int)(sy_n * 240.0f / (float)src_h);
            }
            for (int col = 0; col < c->w; col++) {
                int px_ps1 = screen_x + col;
                float sx_n = (float)px_ps1 + 0.5f;
                if (prev_frame_map.grid_source != prev_frame_map.grid_target) {
                    sx_n = sx_n * (float)prev_frame_map.grid_target /
                           (float)prev_frame_map.grid_source;
                }
                int tpx;
                if (prev_frame_map.native_fit) {
                    tpx = (TOP_CANVAS_W - src_w) / 2 + (int)sx_n;
                } else {
                    tpx = 40 + (int)(sx_n * 320.0f / (float)src_w);
                }
                u16 color = 0x8000; // opaque black for out-of-frame samples
                // Portrait target: screen_y maps to memory x (mirrored),
                // screen_x maps to memory y. RGBA8 is stored as 8x8 tiles in
                // row-major tile order, with Morton/Z-order pixels inside each
                // tile. u32 is 0xRRGGBBAA.
                int mx = tw - 1 - tpy;
                int my = tpx;
                if ((unsigned)mx < (unsigned)tw &&
                    (unsigned)my < (unsigned)th) {
                    int tiles_per_row = tw >> 3;
                    int tx = mx >> 3, ty = my >> 3;
                    int px = mx & 7, py = my & 7;
                    int off = fb_morton3(px, py);
                    u32 p = fb[(ty * tiles_per_row + tx) * 64 + off];
                    int r = (p >> 24) & 0xff;
                    int g = (p >> 16) & 0xff;
                    int b = (p >> 8) & 0xff;
                    int r5 = r >> 3, g5 = g >> 3, b5 = b >> 3;
                    if (c->shade) {
                        r5 = CLAMP((r5 * c->r) >> 7, 0, 31);
                        g5 = CLAMP((g5 * c->g) >> 7, 0, 31);
                        b5 = CLAMP((b5 * c->b) >> 7, 0, 31);
                    }
                    color = (u16)(r5 | (g5 << 5) | (b5 << 10) | 0x8000);
                }
                vram[(c->dy + row) * VRAM_W + c->dx + col] = color;
            }
        }
        PS1_RECT dst = { (short)c->dx, (short)c->dy, (short)c->w, (short)c->h };
        mark_textures_dirty(&dst, NULL);
    }
}

// Called by RenderTilemap (game side, weak) at the start of each frame: clear
// last frame's registrations. (C3D_FrameReset runs at VSync *before* DrawOTag,
// so it must NOT clear this table: RenderTilemap registers before VSync and
// DrawOTag records after it.)
void Sotn3dsClearTilemapDepths(void) {
    for (int i = 0; i < 512; i++) {
        tile_slot_depth[i] = -1;
    }
}

// Called by RenderTilemap (game side, weak) before OT dispatch: make every
// page slot of a tilemap/background layer use the layer's base order as its
// stereo depth, so neighbouring tiles do not shift by different fractions.
void Sotn3dsRegisterTilemapDepth(int first, int last, int depth_slot) {
    if (first < 0) first = 0;
    if (last > 511) last = 511;
    if (depth_slot < 0) depth_slot = 0;
    if (depth_slot > 511) depth_slot = 511;
    for (int i = first; i <= last; i++) {
        tile_slot_depth[i] = depth_slot;
    }
}

// ---- Offscreen PS1 draw targets (render-to-VRAM) --------------------------
// Some effects draw into a temporary PS1 draw area that lives in VRAM outside
// the visible stage (e.g. wolf-form scratch page 0x118 at (0x200,0x1C0),
// 63x63). C3D draws the visible screen directly to the 3DS target, so those
// primitives must be software-rasterized into our PS1 vram[] to make them
// available as textures. They must NOT be added to the visible GPU scene.
static int offscreen_area_active(void) {
    return base_area_valid &&
           (area_x1 < base_area_x0 || area_x0 > base_area_x1 ||
            area_y1 < base_area_y0 || area_y0 > base_area_y1);
}

static int off_dirty_valid;
static int off_dirty_x0, off_dirty_y0, off_dirty_x1, off_dirty_y1;
static void off_mark_dirty(void) {
    if (area_x1 < area_x0 || area_y1 < area_y0) return;
    if (!off_dirty_valid) {
        off_dirty_x0 = area_x0;
        off_dirty_y0 = area_y0;
        off_dirty_x1 = area_x1;
        off_dirty_y1 = area_y1;
        off_dirty_valid = 1;
    } else {
        if (area_x0 < off_dirty_x0) off_dirty_x0 = area_x0;
        if (area_y0 < off_dirty_y0) off_dirty_y0 = area_y0;
        if (area_x1 > off_dirty_x1) off_dirty_x1 = area_x1;
        if (area_y1 > off_dirty_y1) off_dirty_y1 = area_y1;
    }
}
static void off_flush_dirty(void) {
    if (!off_dirty_valid) return;
    off_dirty_valid = 0;
    off_clut_invalidate();
    if (off_dirty_x1 < off_dirty_x0 || off_dirty_y1 < off_dirty_y0) return;
    PS1_RECT dst = {(short)off_dirty_x0, (short)off_dirty_y0,
                    (short)(off_dirty_x1 - off_dirty_x0 + 1),
                    (short)(off_dirty_y1 - off_dirty_y0 + 1)};
    mark_textures_dirty(&dst, NULL);
}

static int off_clut_valid;
static u16 off_clut_depth, off_clut_id;
static int off_clut_r, off_clut_g, off_clut_b, off_clut_raw, off_clut_count;
static u16 off_clut_x, off_clut_y;
static u32 off_clut_lut[256];

static void off_clut_invalidate(void) { off_clut_valid = 0; }

static inline void off_clut_touch(int x0, int y0, int x1, int y1) {
    if (!off_clut_valid) return;
    if (y0 <= (int)off_clut_y && y1 >= (int)off_clut_y) {
        int cx0 = off_clut_x, cx1 = off_clut_x + off_clut_count - 1;
        if (x0 <= cx1 && x1 >= cx0) off_clut_valid = 0;
    }
}

static inline u16 off_sample(int u, int v, u16 tpage, u16 clut) {
    return sample_ps1(u, v, tpage, clut);
}

static inline u16 off_shade(u16 texel, int r, int g, int b, int raw) {
    if (raw) return texel;
    int tr = texel & 31;
    int tg = (texel >> 5) & 31;
    int tb = (texel >> 10) & 31;
    tr = CLAMP((tr * r) >> 7, 0, 31);
    tg = CLAMP((tg * g) >> 7, 0, 31);
    tb = CLAMP((tb * b) >> 7, 0, 31);
    return (u16)(tr | (tg << 5) | (tb << 10) | (texel & 0x8000));
}

static inline void off_store_pixel(u16* out, u16 src, int semi, int abr) {
    if (mask_preserve && (*out & 0x8000)) return;
    if (semi) {
        u16 dst = *out;
        int sr = src & 31, sg = (src >> 5) & 31, sb = (src >> 10) & 31;
        int dr = dst & 31, dg = (dst >> 5) & 31, db = (dst >> 10) & 31;
        switch (abr & 3) {
        case 0:
            sr = (sr + dr) >> 1; sg = (sg + dg) >> 1; sb = (sb + db) >> 1;
            break;
        case 1:
            sr += dr; sg += dg; sb += db;
            break;
        case 2:
            sr = dr - sr; sg = dg - sg; sb = db - sb;
            break;
        case 3:
            sr = dr + sr / 4; sg = dg + sg / 4; sb = db + sb / 4;
            break;
        }
        src = PackColor(sr, sg, sb) | (src & 0x8000);
    }
    *out = (u16)((src & 0x7fff) | ((src | (mask_set ? 0x8000 : 0)) & 0x8000));
}

static inline void off_write_pixel(int x, int y, u16 src, int semi, int abr) {
    if (x < area_x0 || x > area_x1 || y < area_y0 || y > area_y1 ||
        x < 0 || x >= VRAM_W || y < 0 || y >= VRAM_H) {
        return;
    }
    off_store_pixel(&vram[y * VRAM_W + x], src, semi, abr);
}

static int off_edge(const SwVertex* a, const SwVertex* b, int px2, int py2) {
    return (px2 - a->x * 2) * (b->y - a->y) -
           (py2 - a->y * 2) * (b->x - a->x);
}

static int off_top_left(const SwVertex* a, const SwVertex* b) {
    int dy = b->y - a->y;
    int dx = b->x - a->x;
    return dy < 0 || (dy == 0 && dx > 0);
}

static void off_raster_tri(SwVertex a, SwVertex b, SwVertex c, int textured,
                           int raw, int semi, int gouraud, u16 tpage,
                           u16 clut) {
    int area = (b.x - a.x) * (c.y - a.y) - (b.y - a.y) * (c.x - a.x);
    if (!area) return;
    if (area < 0) {
        SwVertex t = b; b = c; c = t; area = -area;
    }
    int min_x = a.x < b.x ? a.x : b.x;
    if (c.x < min_x) min_x = c.x;
    int max_x = a.x > b.x ? a.x : b.x;
    if (c.x > max_x) max_x = c.x;
    int min_y = a.y < b.y ? a.y : b.y;
    if (c.y < min_y) min_y = c.y;
    int max_y = a.y > b.y ? a.y : b.y;
    if (c.y > max_y) max_y = c.y;
    if (min_x < area_x0) min_x = area_x0;
    if (max_x > area_x1) max_x = area_x1;
    if (min_y < area_y0) min_y = area_y0;
    if (max_y > area_y1) max_y = area_y1;
    if (min_x < 0) min_x = 0;
    if (max_x >= VRAM_W) max_x = VRAM_W - 1;
    if (min_y < 0) min_y = 0;
    if (max_y >= VRAM_H) max_y = VRAM_H - 1;
    int abr = (tpage >> 5) & 3;
    int denom = area * 2;
    for (int y = min_y; y <= max_y; y++) {
        for (int x = min_x; x <= max_x; x++) {
            int wa = off_edge(&b, &c, x * 2, y * 2);
            int wb = off_edge(&c, &a, x * 2, y * 2);
            int wc = off_edge(&a, &b, x * 2, y * 2);
            if (wa > 0 || (wa == 0 && !off_top_left(&b, &c)) ||
                wb > 0 || (wb == 0 && !off_top_left(&c, &a)) ||
                wc > 0 || (wc == 0 && !off_top_left(&a, &b))) {
                continue;
            }
            int ta = -wa, tb = -wb, tc = -wc;
            int r = gouraud ? (ta * a.r + tb * b.r + tc * c.r) / denom : a.r;
            int g = gouraud ? (ta * a.g + tb * b.g + tc * c.g) / denom : a.g;
            int bl = gouraud ? (ta * a.b + tb * b.b + tc * c.b) / denom : a.b;
            u16 color;
            int blend = semi;
            if (textured) {
                int u = (ta * a.u + tb * b.u + tc * c.u) / denom;
                int v = (ta * a.v + tb * b.v + tc * c.v) / denom;
                u16 texel = off_sample(u, v, tpage, clut);
                if (texel == 0) continue;
                blend = semi && (texel & 0x8000);
                color = off_shade(texel, r, g, bl, raw);
            } else {
                color = PackColor(r >> 3, g >> 3, bl >> 3);
            }
            if (!blend && !mask_preserve) {
                if (x >= area_x0 && x <= area_x1 && y >= area_y0 &&
                    y <= area_y1 && x >= 0 && x < VRAM_W && y >= 0 &&
                    y < VRAM_H) {
                    vram[y * VRAM_W + x] = color;
                }
            } else {
                off_write_pixel(x, y, color, blend, abr);
            }
        }
    }
}

// Fast path for screen-aligned PS1 quads (most offscreen flame/wolf sprites).
static int off_raster_axis_quad(const SwVertex* v, int textured, int raw,
                                int semi, int gouraud, u16 tpage, u16 clut) {
    if (v[0].y != v[1].y || v[2].y != v[3].y) return 0;
    int zorder = (v[0].x == v[2].x && v[1].x == v[3].x);
    int border = (v[0].x == v[3].x && v[1].x == v[2].x);
    if (!zorder && !border) return 0;
    if (gouraud && (v[0].r != v[1].r || v[0].r != v[2].r ||
                    v[0].r != v[3].r || v[0].g != v[1].g ||
                    v[0].g != v[2].g || v[0].g != v[3].g ||
                    v[0].b != v[1].b || v[0].b != v[2].b ||
                    v[0].b != v[3].b)) {
        return 0;
    }
    int x0 = v[0].x, x1 = v[1].x;
    int ul = v[0].u, ur = v[1].u;
    int y0 = v[0].y;
    int y1 = zorder ? v[2].y : v[3].y;
    int vt = v[0].v;
    int vb = zorder ? v[2].v : v[3].v;
    if (x0 > x1) {
        int t = x0; x0 = x1; x1 = t;
        t = ul; ul = ur; ur = t;
    }
    if (y0 > y1) {
        int t = y0; y0 = y1; y1 = t;
        t = vt; vt = vb; vb = t;
    }
    if (x0 == x1 || y0 == y1) return 1;
    if (x1 - x0 > 256 || y1 - y0 > 256) return 0;
    int min_x = x0, max_x = x1 - 1, min_y = y0, max_y = y1 - 1;
    if (min_x < area_x0) min_x = area_x0;
    if (max_x > area_x1) max_x = area_x1;
    if (min_y < area_y0) min_y = area_y0;
    if (max_y > area_y1) max_y = area_y1;
    if (min_x < 0) min_x = 0;
    if (max_x >= VRAM_W) max_x = VRAM_W - 1;
    if (min_y < 0) min_y = 0;
    if (max_y >= VRAM_H) max_y = VRAM_H - 1;
    if (min_x > max_x || min_y > max_y) return 1;
    u16 u_for_x[256];
    int dx = x1 - x0;
    int du = ur - ul;
    int udir = du == dx ? 1 : (du == -dx ? -1 : 0);
    if (udir) {
        for (int x = min_x; x <= max_x; x++) {
            u_for_x[x - min_x] = (u16)(ul + (x - x0) * udir);
        }
    } else {
        for (int x = min_x; x <= max_x; x++) {
            u_for_x[x - min_x] = (u16)(ul + ((x - x0) * du) / dx);
        }
    }
    int row_dy = y1 - y0;
    int row_dv = vb - vt;
    int vdir = row_dv == row_dy ? 1 : (row_dv == -row_dy ? -1 : 0);
    int abr = (tpage >> 5) & 3;
    int r = v[0].r, g = v[0].g, b = v[0].b;
    int simple_win = twin_and_x == 0xff && twin_and_y == 0xff &&
                     twin_or_x == 0 && twin_or_y == 0;
    int depth = (tpage >> 7) & 3;
    if (textured && simple_win && depth < 2) {
        // Palette texture: precompute the flat-colour shaded CLUT once per
        // quad. This removes the per-pixel texture fetch + modulation math
        // from the Cthulhu death flame swarm.
        int count = depth == 0 ? 16 : 256;
        int clut_x = (clut & 0x3f) * 16;
        int clut_y = (clut >> 6) & 511;
        u32* cl = off_clut_lut;
        if (!off_clut_valid || off_clut_depth != depth ||
            off_clut_id != clut || off_clut_r != r || off_clut_g != g ||
            off_clut_b != b || off_clut_raw != raw ||
            off_clut_count != count) {
            for (int i = 0; i < count; i++) {
                u16 c = vram[clut_y * VRAM_W + ((clut_x + i) & 1023)];
                if (c == 0) {
                    cl[i] = 0;
                } else {
                    cl[i] = 0x10000u | off_shade(c, r, g, b, raw);
                }
            }
            off_clut_valid = 1;
            off_clut_depth = (u16)depth;
            off_clut_id = clut;
            off_clut_r = r;
            off_clut_g = g;
            off_clut_b = b;
            off_clut_raw = raw;
            off_clut_count = count;
            off_clut_x = (u16)clut_x;
            off_clut_y = (u16)clut_y;
        }
        int page_x = (tpage & 0xf) * 64;
        int page_y = ((tpage >> 4) & 1) * 256;
        for (int y = min_y; y <= max_y; y++) {
            int vv = (vdir ? vt + (y - y0) * vdir
                           : vt + ((y - y0) * row_dv) / row_dy) & 255;
            const u16* srcrow = &vram[(page_y + vv) * VRAM_W + page_x];
            u16* outrow = &vram[y * VRAM_W];
            if (depth == 0) {
                for (int x = min_x; x <= max_x; x++) {
                    int u = u_for_x[x - min_x];
                    u16 packed = srcrow[(u >> 2) & 63];
                    int idx = (packed >> ((u & 3) * 4)) & 15;
                    u32 e = cl[idx];
                    if (!e) continue;
                    u16 color = (u16)(e & 0xffff);
                    int blend = semi && (color & 0x8000);
                    if (!blend && !mask_preserve && !mask_set)
                        outrow[x] = color;
                    else
                        off_store_pixel(&outrow[x], color, blend, abr);
                }
            } else {
                for (int x = min_x; x <= max_x; x++) {
                    int u = u_for_x[x - min_x];
                    u16 packed = srcrow[(u >> 1) & 127];
                    int idx = (packed >> ((u & 1) * 8)) & 255;
                    u32 e = cl[idx];
                    if (!e) continue;
                    u16 color = (u16)(e & 0xffff);
                    int blend = semi && (color & 0x8000);
                    if (!blend && !mask_preserve && !mask_set)
                        outrow[x] = color;
                    else
                        off_store_pixel(&outrow[x], color, blend, abr);
                }
            }
        }
        off_clut_touch(min_x, min_y, max_x, max_y);
        return 1;
    }
    if (textured && simple_win && depth == 2 && !raw) {
        // 15bpp direct: precompute per-channel modulation for the flat colour.
        int mr[32], mg[32], mb[32];
        for (int i = 0; i < 32; i++) {
            mr[i] = CLAMP((i * r) >> 7, 0, 31);
            mg[i] = CLAMP((i * g) >> 7, 0, 31);
            mb[i] = CLAMP((i * b) >> 7, 0, 31);
        }
        int page_x = (tpage & 0xf) * 64;
        int page_y = ((tpage >> 4) & 1) * 256;
        for (int y = min_y; y <= max_y; y++) {
            int vv = (vdir ? vt + (y - y0) * vdir
                           : vt + ((y - y0) * row_dv) / row_dy) & 255;
            const u16* srcrow = &vram[(page_y + vv) * VRAM_W + page_x];
            u16* outrow = &vram[y * VRAM_W];
            for (int x = min_x; x <= max_x; x++) {
                int u = u_for_x[x - min_x] & 255;
                u16 texel = srcrow[u];
                if (texel == 0) continue;
                u16 color = (u16)(mr[texel & 31] | (mg[(texel >> 5) & 31] << 5) |
                                  (mb[(texel >> 10) & 31] << 10) |
                                  (texel & 0x8000));
                int blend = semi && (color & 0x8000);
                if (!blend && !mask_preserve && !mask_set)
                    outrow[x] = color;
                else
                    off_store_pixel(&outrow[x], color, blend, abr);
            }
        }
        off_clut_touch(min_x, min_y, max_x, max_y);
        return 1;
    }
    for (int y = min_y; y <= max_y; y++) {
        int vv = (u16)(vdir ? vt + (y - y0) * vdir
                            : vt + ((y - y0) * row_dv) / row_dy);
        u16* outrow = &vram[y * VRAM_W];
        if (textured) {
            for (int x = min_x; x <= max_x; x++) {
                u16 texel = off_sample(u_for_x[x - min_x], vv, tpage, clut);
                if (texel == 0) continue;
                int blend = semi && (texel & 0x8000);
                u16 color = off_shade(texel, r, g, b, raw);
                if (!blend && !mask_preserve && !mask_set) {
                    outrow[x] = color;
                } else {
                    off_write_pixel(x, y, color, blend, abr);
                }
            }
        } else {
            u16 color = PackColor(r >> 3, g >> 3, b >> 3);
            if (!semi && !mask_preserve && !mask_set) {
                for (int x = min_x; x <= max_x; x++) outrow[x] = color;
            } else {
                for (int x = min_x; x <= max_x; x++) {
                    off_write_pixel(x, y, color, semi, abr);
                }
            }
        }
    }
    off_clut_touch(min_x, min_y, max_x, max_y);
    return 1;
}

// Some game effects copy the PS1 display framebuffer into an offscreen VRAM
// scratch page by drawing a raw 1:1 quad sampling tpage 0x100/0x104 with a
// temporary DRAWENV (e.g. prologue Dracula's stage-dematerialize tiles draw
// the screen into (0x300,0), then 15x15 quads sample page 0x10C). On C3D the
// framebuffer is not in vram[], so route such captures through the same
// previous-presented-frame capture queue used by MoveImage.
static int off_queue_fb_capture(const SwVertex* v, u16 tpage, int raw,
                                int semi, int gouraud) {
    if (!prev_frame_map.valid || !top || !top->frameBuf.colorBuf) return 0;
    if (semi || grid_source != grid_target) return 0;
    int depth = (tpage >> 7) & 3;
    int page_x = (tpage & 0xf) * 64;
    int page_y = ((tpage >> 4) & 1) * 256;
    if (depth != 2 || page_y != 0 || (page_x != 0 && page_x != 256))
        return 0;
    if (!raw) {
        // Only flat-coloured shading is supported here (gouraud fallback).
        if (gouraud && (v[0].r != v[1].r || v[0].r != v[2].r ||
                        v[0].r != v[3].r || v[0].g != v[1].g ||
                        v[0].g != v[2].g || v[0].g != v[3].g ||
                        v[0].b != v[1].b || v[0].b != v[2].b ||
                        v[0].b != v[3].b))
            return 0;
    }
    int min_x = v[0].x, max_x = v[0].x;
    int min_y = v[0].y, max_y = v[0].y;
    int min_u = v[0].u, max_u = v[0].u;
    int min_v = v[0].v, max_v = v[0].v;
    for (int i = 1; i < 4; i++) {
        if (v[i].x < min_x) min_x = v[i].x;
        if (v[i].x > max_x) max_x = v[i].x;
        if (v[i].y < min_y) min_y = v[i].y;
        if (v[i].y > max_y) max_y = v[i].y;
        if (v[i].u < min_u) min_u = v[i].u;
        if (v[i].u > max_u) max_u = v[i].u;
        if (v[i].v < min_v) min_v = v[i].v;
        if (v[i].v > max_v) max_v = v[i].v;
    }
    int w = max_x - min_x + 1;
    int h = max_y - min_y + 1;
    if (w <= 0 || h <= 0 || w > 256 || h > 256) return 0;
    if (max_u - min_u + 1 != w || max_v - min_v + 1 != h) return 0;
    // Require the quad to map corners without rotation/flip.
    for (int i = 0; i < 4; i++) {
        if ((v[i].x != min_x && v[i].x != max_x) ||
            (v[i].y != min_y && v[i].y != max_y))
            return 0;
        int eu = v[i].x == min_x ? min_u : max_u;
        int ev = v[i].y == min_y ? min_v : max_v;
        if (v[i].u != eu || v[i].v != ev) return 0;
    }
    int x0 = min_x < area_x0 ? area_x0 : min_x;
    int x1 = max_x > area_x1 ? area_x1 : max_x;
    int y0 = min_y < area_y0 ? area_y0 : min_y;
    int y1 = max_y > area_y1 ? area_y1 : max_y;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= VRAM_W) x1 = VRAM_W - 1;
    if (y1 >= VRAM_H) y1 = VRAM_H - 1;
    if (x0 > x1 || y0 > y1) return 0;
    if (fb_capture_count >= MAX_FB_CAPTURES) return 0;
    FbCapture* c = &fb_captures[fb_capture_count++];
    c->sx = page_x + min_u + (x0 - min_x);
    c->sy = min_v + (y0 - min_y);
    c->w = x1 - x0 + 1;
    c->h = y1 - y0 + 1;
    c->dx = x0;
    c->dy = y0;
    c->shade = raw ? 0 : 1;
    c->r = v[0].r;
    c->g = v[0].g;
    c->b = v[0].b;
    return 1;
}

static void off_raster_poly(const SwVertex* v, int count, int textured,
                            int raw, int semi, int gouraud, u16 tpage,
                            u16 clut) {
    SwVertex tmp[4];
    for (int i = 0; i < count; i++) {
        tmp[i] = v[i];
        if (grid_source != grid_target) {
            tmp[i].x = draw_offset_x +
                       (tmp[i].x - draw_offset_x) * (int)grid_target /
                           (int)grid_source;
        }
    }
    if (count == 4 &&
        off_raster_axis_quad(tmp, textured, raw, semi, gouraud, tpage, clut)) {
        return;
    }
    off_raster_tri(tmp[0], tmp[1], tmp[2], textured, raw, semi, gouraud,
                   tpage, clut);
    if (count == 4) {
        off_raster_tri(tmp[1], tmp[3], tmp[2], textured, raw, semi, gouraud,
                       tpage, clut);
    }
}

static void off_raster_sprite(SwVertex origin, int w, int src_w, int h, int u,
                              int v, int textured, int raw, int semi,
                              u16 tpage, u16 clut) {
    if (grid_source != grid_target) {
        origin.x = draw_offset_x +
                   (origin.x - draw_offset_x) * (int)grid_target /
                       (int)grid_source;
    }
    int abr = (tpage >> 5) & 3;
    if (!textured) {
        u16 color = PackColor(origin.r >> 3, origin.g >> 3, origin.b >> 3);
        int x0 = origin.x < area_x0 ? area_x0 : origin.x;
        int x1 = origin.x + w - 1;
        if (x1 > area_x1) x1 = area_x1;
        int y0 = origin.y < area_y0 ? area_y0 : origin.y;
        int y1 = origin.y + h - 1;
        if (y1 > area_y1) y1 = area_y1;
        if (x0 < 0) x0 = 0;
        if (x1 >= VRAM_W) x1 = VRAM_W - 1;
        if (y0 < 0) y0 = 0;
        if (y1 >= VRAM_H) y1 = VRAM_H - 1;
        if (x0 <= x1 && y0 <= y1) {
            off_clut_touch(x0, y0, x1, y1);
            if (!semi && !mask_preserve && !mask_set) {
                if (color == 0) {
                    size_t bytes = (size_t)(x1 - x0 + 1) * sizeof(u16);
                    for (int y = y0; y <= y1; y++)
                        memset(&vram[y * VRAM_W + x0], 0, bytes);
                } else {
                    for (int y = y0; y <= y1; y++) {
                        u16* out = &vram[y * VRAM_W];
                        for (int x = x0; x <= x1; x++) out[x] = color;
                    }
                }
            } else if (semi && !mask_preserve &&
                       (color & 0x7fff) == 0 && (abr == 1 || abr == 2)) {
                // Constant black add/subtract fill: dst color is unchanged;
                // only the mask bit is cleared/set. Cthulhu death uses this as
                // its 128x128 per-frame PRIM_TILE.
                u16 maskbit = mask_set ? 0x8000 : 0;
                int x = x0;
                if (x & 1) {
                    for (int y = y0; y <= y1; y++) {
                        u16* out = &vram[y * VRAM_W];
                        out[x] = (u16)((out[x] & 0x7fff) | maskbit);
                    }
                    x++;
                }
                u32 pairmask = maskbit ? 0x80008000u : 0x7fff7fffu;
                for (int y = y0; y <= y1; y++) {
                    u16* out = &vram[y * VRAM_W];
                    u32* p32 = (u32*)&out[x];
                    int pairs = (x1 - x + 1) >> 1;
                    if (maskbit) {
                        for (int i = 0; i < pairs; i++) p32[i] |= 0x80008000u;
                    } else {
                        for (int i = 0; i < pairs; i++) p32[i] &= pairmask;
                    }
                    if ((x1 - x + 1) & 1) {
                        out[x1] = (u16)((out[x1] & 0x7fff) | maskbit);
                    }
                }
            } else {
                for (int y = y0; y <= y1; y++) {
                    u16* out = &vram[y * VRAM_W];
                    for (int x = x0; x <= x1; x++)
                        off_store_pixel(&out[x], color, semi, abr);
                }
            }
        }
        return;
    }
    for (int py = 0; py < h; py++) {
        int y = origin.y + py;
        if (y < area_y0 || y > area_y1 || y < 0 || y >= VRAM_H) continue;
        for (int px = 0; px < w; px++) {
            int x = origin.x + px;
            if (x < area_x0 || x > area_x1 || x < 0 || x >= VRAM_W) continue;
            int sx = w ? px * src_w / w : 0;
            u16 texel = off_sample(u + sx, v + py, tpage, clut);
            if (texel == 0) continue;
            int blend = semi && (texel & 0x8000);
            u16 color = off_shade(texel, origin.r, origin.g, origin.b, raw);
            off_write_pixel(x, y, color, blend, abr);
        }
    }
}

// Wide view: full-screen fade/transition primitives are authored for the
// 256x240 stage frame. Expand them into the 72px side margins, mirroring the
// PC port's Wide_StageFade / Wide_Tile rules:
//  - full-width axis-aligned quads covering the stage rows grow both sides;
//  - additive edge gradients anchored at x=0 or x=256 grow that edge;
//  - large TILE fades (>=128x120) touching a frame side grow that side.
static void wide_expand_stage_polygon(SwVertex* v, int count, int textured,
                                      int semi) {
    if (count != 4 || !g_WideX ||
        !wide_stage_active(content_w(), content_h())) {
        return;
    }
    // Vertex coordinates already include the draw-env offset (0 for buffer 0,
    // 256 for the stage's second page, 128 for the menu's second page). Do
    // the wide math in normalized screen coordinates, or the two alternating
    // pages take different branches (the map/fade/teleport flicker).
    {
        int offx = draw_offset_x;
        int offy = draw_offset_y;
        if (v[0].x != v[2].x || v[1].x != v[3].x ||
            v[0].y != v[1].y || v[2].y != v[3].y) {
            return;
        }
        if (!((v[0].y - offy <= 20 && v[2].y - offy >= 224) ||
              (v[2].y - offy <= 20 && v[0].y - offy >= 224))) {
            return;
        }
        {
            int wide = g_WideX;
            int x0 = v[0].x - offx;
            int x1 = v[1].x - offx;
            int left = x0 < x1 ? x0 : x1;
            int right = x0 < x1 ? x1 : x0;
            if (left <= 0 && right >= 255) {
                if (x0 < x1) {
                    v[0].x = v[2].x = offx - wide;
                    v[1].x = v[3].x = offx + 256 + wide;
                } else {
                    v[1].x = v[3].x = offx - wide;
                    v[0].x = v[2].x = offx + 256 + wide;
                }
                return;
            }
            // Additive bright-at-the-edge gradients (RBO6's white flash after
            // Dracula): keep the bright edge at the real screen edge.
            if (textured && semi && x0 > 0 && x0 < 256 &&
                v[1].r >= v[0].r && v[3].r >= v[2].r) {
                if (x1 == 0) {
                    v[1].x = v[3].x = offx - wide;
                } else if (x1 == 256) {
                    v[1].x = v[3].x = offx + 256 + wide;
                }
            }
        }
    }
}

static void wide_expand_stage_tile(int* x, int* w, int h) {
    int offx = draw_offset_x;
    int nx;
    if (!g_WideX || !wide_stage_active(content_w(), content_h()) ||
        *w < 128 || h < 120) {
        return;
    }
    nx = *x - offx;
    {
        int right = nx + *w;
        if (nx <= 0 && right >= 255) {
            // Full-screen fade/dim tile (some use width 255, not 256):
            // cover the complete -wide..255+wide span exactly.
            *w = 256 + 2 * g_WideX;
            nx = -g_WideX;
        } else {
            if (nx <= 0) {
                *w += nx + g_WideX;
                nx = -g_WideX;
            }
            if (nx + *w >= 255) {
                *w += g_WideX;
            }
        }
    }
    *x = nx + offx;
}

static int bounds_intersects_area(int min_x, int min_y, int max_x,
                                  int max_y) {
    int margin = wide_stage_active(content_w(), content_h()) ? g_WideX : 0;
    if (base_area_valid && (area_x1 < base_area_x0 ||
                            area_x0 > base_area_x1 ||
                            area_y1 < base_area_y0 ||
                            area_y0 > base_area_y1)) {
        return 0; // temporary offscreen draw area (scratch/hidden)
    }
    return max_x >= area_x0 - margin && min_x <= area_x1 + margin &&
           max_y >= area_y0 && min_y <= area_y1;
}

static int C3D_PushPrimImpl(u_long* words, int max_len) {
    if (max_len <= 0) return 0;
    // Depth from the OT slot: lower slot = drawn earlier = farther back.
    // Kept within +/-0.5 so it can never leave the clip volume (z outside
    // [-w, w] is culled, which silently dropped whole prims); the parallax
    // vector is scaled by 2 in Sotn3dsGpuPresent to compensate.
    int slot = g_psyz_ot_slot;
    if (slot < 0) slot = 0;
    if (slot > 511) slot = 511;
    int depth_slot = tile_slot_depth[slot] >= 0 ? tile_slot_depth[slot] : slot;
    // TEST: non-negative depth only. PICA's clip volume may be one-sided
    // (z in [0, w] like Direct3D); a negative-only or positive-only range
    // tells us which half survives, and the parallax sign is carried by the
    // uniform, so the mapping choice does not affect the stereo direction.
    // HUD and UI get a single fixed FRONT-most depth: DrawHud() creates its
    // primitives with priority 0x1EE-0x1F0 (src/dra/5F60C.c) while gameplay
    // layers and entities use 0x10-0xC0, so the band is unambiguous. Fixed
    // (not slot-derived) so the whole HUD is one clean plane, and in front of
    // the scene rather than on its middle plane - at depth 0 the HUD visually
    // squashed everything that popped forward (hardware report). The map
    // screen, menus and dim overlays share the band and come along.
    if (slot >= SOTN3DS_HUD_SLOT_MIN) {
        cur_depth = SOTN3DS_HUD_DEPTH;
    } else {
        cur_depth = (float)depth_slot * (0.5f / 511.0f);
    }
    int code = (int)(words[0] >> 24);
    dbg_code_hist[(code >> 5) & 7]++;
    int textured = (code & 0x04) != 0;
    int gouraud = (code & 0x10) != 0;
    int semi = (code & 0x02) != 0;
    int raw = textured && (code & 1);
    int polygon = !(code & 0x40);
    int line = (code & 0x40) && !(code & 0x20);
    int at = 1;
    if (polygon && (code & 0x20)) {
        int count = (code & 0x08) ? 4 : 3;
        int required = 1 + count * (1 + textured) + (count - 1) * gouraud;
        if (max_len < required) return max_len;
        SwVertex v[4] = {0};
        u16 clut = 0, tpage = cur_tpage;
        u32 color = words[0];
        for (int i = 0; i < count && at < max_len; i++) {
            v[i] = vertex_xy(words[at++], color);
            if (textured && at < max_len) {
                u32 uv = words[at++];
                v[i].u = uv & 0xff;
                v[i].v = (uv >> 8) & 0xff;
                if (i == 0) clut = uv >> 16;
                else if (i == 1) tpage = uv >> 16;
            }
            if (gouraud && i + 1 < count && at < max_len) color = words[at++];
        }
        // The SELECT map quad is kept at its 256x240 size during every
        // opacity phase. Its tpage is 0x1D when opaque and 0x3D while the
        // MapOpacity fade sets DRAW_TPAGE2 (ABR bits are part of tpage).
        if (!(Sotn3dsWideMapActive() && slot == 0x1FE &&
              textured && (tpage & 0x1F) == 0x1D)) {
            wide_expand_stage_polygon(v, count, textured, semi);
        }
        int min_x = v[0].x, max_x = v[0].x;
        int min_y = v[0].y, max_y = v[0].y;
        for (int i = 1; i < count; i++) {
            if (v[i].x < min_x) min_x = v[i].x;
            if (v[i].x > max_x) max_x = v[i].x;
            if (v[i].y < min_y) min_y = v[i].y;
            if (v[i].y > max_y) max_y = v[i].y;
        }
        if (offscreen_area_active()) {
            if (count == 4 && textured &&
                off_queue_fb_capture(v, tpage, raw, semi, gouraud)) {
                return at;
            }
            off_raster_poly(v, count, textured, raw, semi, gouraud, tpage,
                            clut);
            off_mark_dirty();
            return at;
        }
        if (!bounds_intersects_area(min_x, min_y, max_x, max_y)) return at;
        C3D_TracePoly(count == 4 ? "Q" : "T", code, tpage, clut, v, count,
                      0, 0);
        // PS1 semi-transparency: the mode comes from tpage bits 5-6 and only
        // applies to semi primitives; for TEXTURED ones it is per texel (the
        // CLUT entry's STP bit), which the ramps below express with the
        // texture alpha masks.
        int blend = semi ? ((tpage >> 5) & 3) : 0;
        int factor = blend == 0 ? 0x80 : (blend == 3 ? 0x40 : 0xff);
        int cls = (semi && textured) ? clut_mask_class(tpage, clut) : 0;
        if (cls == 3) {
            dbg_two_pass++;
        }
        int umin = v[0].u, umax = v[0].u, vmin = v[0].v, vmax = v[0].v;
        for (int i = 1; i < count; i++) {
            if (v[i].u < umin) umin = v[i].u;
            if (v[i].u > umax) umax = v[i].u;
            if (v[i].v < vmin) vmin = v[i].v;
            if (v[i].v > vmax) vmax = v[i].v;
        }
        int tex = textured
                      ? get_texture(tpage, clut, raw, 0, umin, vmin, umax, vmax)
                      : -1;
        uv_bias_u = (umin == umax) ? 0.5f : 0.0f;
        uv_bias_v = (vmin == vmax) ? 0.5f : 0.0f;
        // Tiny UV inset for textured entity quads (same reason as SPRT_16):
        // under 1.25x FIT scaling, nearest sampling at a shared-page edge can
        // pick the neighbouring sprite frame's edge column and flicker as an
        // animated sprite changes frame (glass candles in Marble Gallery).
        // 0.01 texel is enough to leave the boundary without dropping texels.
        float uu[4], vv[4];
        for (int ui = 0; ui < count; ui++) {
            uu[ui] = (float)v[ui].u;
            vv[ui] = (float)v[ui].v;
            if (textured) {
                if (umax > umin) {
                    if (v[ui].u == umin) uu[ui] += 0.01f;
                    else if (v[ui].u == umax) uu[ui] -= 0.01f;
                }
                if (vmax > vmin) {
                    if (v[ui].v == vmin) vv[ui] += 0.01f;
                    else if (v[ui].v == vmax) vv[ui] -= 0.01f;
                }
            }
        }
        if (cls != 3) {
            // opaque (cls 1: no STP bits), whole-prim blend (cls 2), or an
            // untextured/opaque primitive
            int alpha = cls == 1 ? 0xff : (semi ? factor : 0xff);
            int bl = cls == 1 ? 0 : blend;
            add_triangle(v[0], v[1], v[2], tex, raw, textured, uu[0], vv[0],
                         uu[1], vv[1], uu[2], vv[2], alpha, bl);
            if (count == 4)
                add_triangle(v[1], v[3], v[2], tex, raw, textured, uu[1],
                             vv[1], uu[3], vv[3], uu[2], vv[2], alpha, bl);
        } else {
            // mixed CLUT: opaque texels first, then the STP texels blended
            int tex_o =
                get_texture(tpage, clut, raw, 1, umin, vmin, umax, vmax);
            int tex_s =
                get_texture(tpage, clut, raw, 2, umin, vmin, umax, vmax);
            add_triangle(v[0], v[1], v[2], tex_o, raw, textured, uu[0], vv[0],
                         uu[1], vv[1], uu[2], vv[2], 0xff, 0);
            if (count == 4)
                add_triangle(v[1], v[3], v[2], tex_o, raw, textured, uu[1],
                             vv[1], uu[3], vv[3], uu[2], vv[2], 0xff, 0);
            add_triangle(v[0], v[1], v[2], tex_s, raw, textured, uu[0], vv[0],
                         uu[1], vv[1], uu[2], vv[2], factor, blend);
            if (count == 4)
                add_triangle(v[1], v[3], v[2], tex_s, raw, textured, uu[1],
                             vv[1], uu[3], vv[3], uu[2], vv[2], factor,
                             blend);
        }
        uv_bias_u = uv_bias_v = 0.0f;
        return at;
    }
    if (line) {
        int points = ((code >> 2) & 3) + 1;
        int padding = points != 1;
        if (points == 1) points = 2;
        int required = 1 + points + (points - 1) * gouraud + padding;
        if (max_len < required) return max_len;
        SwVertex prev = {0};
        u32 color = words[0];
        // LINE_G2/F2 etc. PS1 lines are one framebuffer pixel wide. Build the
        // same 1px-thick screen-space parallelogram as the software
        // DrawLine(), using untextured triangles so they follow the same
        // draw-area/viewport transform and semi-transparency mode as other
        // prims (rebound-stone trail, Agunea lightning, cutscene lines...).
        int blend = semi ? ((cur_tpage >> 5) & 3) : 0;
        int factor = blend == 0 ? 0x80 : (blend == 3 ? 0x40 : 0xff);
        for (int i = 0; i < points && at < max_len; i++) {
            SwVertex cur = vertex_xy(words[at++], color);
            if (i) {
                int dx = abs(cur.x - prev.x);
                int dy = abs(cur.y - prev.y);
                int min_x = prev.x < cur.x ? prev.x : cur.x;
                int max_x = prev.x > cur.x ? prev.x : cur.x;
                int min_y = prev.y < cur.y ? prev.y : cur.y;
                int max_y = prev.y > cur.y ? prev.y : cur.y;
                if ((dx || dy) &&
                    (offscreen_area_active() ||
                     bounds_intersects_area(min_x, min_y, max_x, max_y))) {
                    int ox, oy, ex, ey;
                    if (dx >= dy) {
                        ox = 0; oy = 1;
                        ex = cur.x >= prev.x ? 1 : -1; ey = 0;
                    } else {
                        ox = 1; oy = 0;
                        ex = 0; ey = cur.y >= prev.y ? 1 : -1;
                    }
                    SwVertex q0 = prev;
                    SwVertex q3 = prev;
                    SwVertex q1 = cur;
                    SwVertex q2 = cur;
                    q1.x += ex; q1.y += ey;
                    q2.x += ex + ox; q2.y += ey + oy;
                    q3.x += ox; q3.y += oy;
                    if (offscreen_area_active()) {
                        off_raster_tri(q0, q1, q2, 0, 0, semi, 1,
                                       cur_tpage, 0);
                        off_raster_tri(q0, q2, q3, 0, 0, semi, 1,
                                       cur_tpage, 0);
                    } else {
                        add_triangle(q0, q1, q2, -1, 0, 0, 0, 0, 0, 0, 0, 0,
                                     factor, blend);
                        add_triangle(q0, q2, q3, -1, 0, 0, 0, 0, 0, 0, 0, 0,
                                     factor, blend);
                    }
                }
            }
            prev = cur;
            if (gouraud && i + 1 < points && at < max_len) {
                color = words[at++];
            }
        }
        if (offscreen_area_active()) off_mark_dirty();
        if (padding && at < max_len) at++;
        return at;
    }
    if ((code & 0x60) == 0x60) {
        int required = 2 + textured + ((code & 0x18) == 0);
        if (max_len < required) return max_len;
        SwVertex origin = vertex_xy(words[at++], words[0]);
        u16 clut = 0;
        int u = 0, v = 0;
        if (textured && at < max_len) {
            u32 uv = words[at++];
            u = uv & 0xff;
            v = (uv >> 8) & 0xff;
            clut = uv >> 16;
        }
        int w, h;
        switch (code & ~3) {
        case 0x60:
        case 0x64:
            w = (short)(words[at] & 0xffff);
            h = (short)(words[at++] >> 16);
            break;
        case 0x68:
        case 0x6c:
            w = h = 1;
            break;
        case 0x70:
        case 0x74:
            w = h = 8;
            break;
        default:
            w = h = 16;
            break;
        }
        if ((code & ~3) == 0x60) {
            wide_expand_stage_tile(&origin.x, &w, h);
        }
        if (offscreen_area_active()) {
            int src_w = w;
            if (grid_source != grid_target) {
                w = w * (int)grid_target / (int)grid_source;
            }
            off_raster_sprite(origin, w, src_w, h, u, v, textured, raw, semi,
                              cur_tpage, clut);
            off_mark_dirty();
            return at;
        }
        if (!bounds_intersects_area(origin.x, origin.y, origin.x + w,
                                    origin.y + h))
            return at;
        C3D_TracePoly("S", code, cur_tpage, clut, &origin, 1, w, h);
        int blend = semi ? ((cur_tpage >> 5) & 3) : 0;
        int factor = blend == 0 ? 0x80 : (blend == 3 ? 0x40 : 0xff);
        int cls = (semi && textured) ? clut_mask_class(cur_tpage, clut) : 0;
        uv_bias_u = uv_bias_v = 0.0f;
        // Tilemap tiles are SPRT_16 (code 0x7C): tiny U inset (0.01 texel)
        // keeps nearest sampling inside the tile without dropping any texel
        // column (the earlier 0.5-texel inset removed real tile detail).
        uv_inset_u = ((code & ~3) == 0x7C) ? 0.01f : 0.0f;
        if (cls != 3) {
            int tex = textured ? get_texture(cur_tpage, clut, raw, 0, u, v,
                                             u + w, v + h)
                               : -1;
            int alpha = cls == 1 ? 0xff : (semi ? factor : 0xff);
            add_sprite(origin, w, h, u, v, tex, raw, textured, alpha,
                       cls == 1 ? 0 : blend);
        } else {
            int tex_o =
                get_texture(cur_tpage, clut, raw, 1, u, v, u + w, v + h);
            int tex_s =
                get_texture(cur_tpage, clut, raw, 2, u, v, u + w, v + h);
            add_sprite(origin, w, h, u, v, tex_o, raw, textured, 0xff, 0);
            add_sprite(origin, w, h, u, v, tex_s, raw, textured, factor,
                       blend);
        }
        uv_inset_u = 0.0f;
        return at;
    }
    return 1;
}

static void C3D_ResetBuffer(void) {}
static void C3D_FlushBuffer(void) {}
static int C3D_ExequeSync(void) { return 0; }
static void off_flush_dirty(void);
static int offscreen_area_active(void);

static void C3D_FrameReset(void) {
    off_flush_dirty();
    base_area_pending = 1;
    if (census_frame_count > census_peak) {
        census_peak = census_frame_count;
    }
    census_frame_count = 0;
    vcount = 0;
    ccount = 0;
    // Runs right after the previous frame was presented, i.e. before this
    // frame's primitives are recorded - both eyes are built while recording,
    // so the slider has to be sampled here.
    stereo_active = 0;
    stereo_sx = stereo_sy = 0.0f;
    if (top_right && have_right) {
        float slider = osGet3DSliderState();
        if (slider > 0.02f) {
            float px = slider * STEREO_MAX_PX;
            int tw = top->frameBuf.width;
            int th = top->frameBuf.height;
            stereo_active = 1;
            // 4x = 2 (clip space is 2.0 across) / 0.5 (depth spans +/-0.5),
            // so a depth of +/-0.5 moves +/-px screen pixels
            if (tw < th) {
                stereo_sy = -4.0f * px / (float)th; // portrait: x maps to -y
            } else {
                stereo_sx = 4.0f * px / (float)tw;
            }
        }
    }
}

static void LoadPerfTrace(void) {
    FILE* f = fopen("sdmc:/3ds/SOTN3DS/perf.txt", "r");

    if (!f) {
        return;
    }
    fclose(f);
    g_perf_trace = 1;
    {
        extern void Sotn3dsTrace(const char* fmt, ...) __attribute__((weak));
        if (Sotn3dsTrace) {
            Sotn3dsTrace("perf tracing on (perf.txt present)");
        }
    }
}

static void LoadPrimSkip(void) {
    FILE* f = fopen("sdmc:/3ds/SOTN3DS/primskip.txt", "r");
    int v = 0;

    if (!f) {
        return;
    }
    if (fscanf(f, "%d", &v) == 1 && v >= 0 && v <= 3) {
        g_prim_skip = v;
        {
            extern void Sotn3dsTrace(const char* fmt, ...)
                __attribute__((weak));
            if (Sotn3dsTrace) {
                Sotn3dsTrace("primskip=%d", g_prim_skip);
            }
        }
    }
    fclose(f);
}

void Sotn3dsGpuInit(void) {
    for (int i = 0; i < 512; i++) {
        tile_slot_depth[i] = -1;
    }
    printf("renderer: C3D GPU\n");
    LoadPrimSkip();
    LoadPerfTrace();
    Sotn3dsSettingsLoad();
    display_no_stretch =
        Sotn3dsSettingsDisplayMode() == SOTN3DS_DISPLAY_NO_STRETCH;
    display_wide = Sotn3dsSettingsDisplayMode() == SOTN3DS_DISPLAY_WIDE;
    show_fps = Sotn3dsSettingsShowFps();
    Sotn3dsWideSetEnabled(display_wide);
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE);
    C2D_Init(C2D_DEFAULT_MAX_OBJECTS);
    top = C2D_CreateScreenTarget(GFX_TOP, GFX_LEFT);
    // 3D is enabled at boot (game_main calls gfxSet3D(true)) so both eye
    // targets exist; the slider decides whether the second pass runs.
    top_right = C2D_CreateScreenTarget(GFX_TOP, GFX_RIGHT);
    bottom = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    dvlb = DVLB_ParseFile((u32*)vshader_shbin, vshader_shbin_size);
    shaderProgramInit(&program);
    shaderProgramSetVsh(&program, &dvlb->DVLE[0]);
    (void)u_stereo; // CPU parallax: the shader has no uniform
    AttrInfo_Init(&attr);
    AttrInfo_AddLoader(&attr, 0, GPU_FLOAT, 4);
    AttrInfo_AddLoader(&attr, 1, GPU_FLOAT, 2);
    AttrInfo_AddLoader(&attr, 2, GPU_FLOAT, 4);
    for (int i = 0; i < 2; i++) {
        vertices[i] = linearAlloc(MAX_VTX * sizeof(GpuVertex));
        BufInfo_Init(&vbuf[i]);
        BufInfo_Add(&vbuf[i], vertices[i], sizeof(GpuVertex), 3, 0x210);
    }
    have_right = 1;
    for (int i = 0; i < 2; i++) {
        vertices_r[i] = linearAlloc(MAX_VTX * sizeof(GpuVertex));
        if (!vertices_r[i]) {
            have_right = 0;
            break;
        }
        BufInfo_Init(&vbuf_r[i]);
        BufInfo_Add(&vbuf_r[i], vertices_r[i], sizeof(GpuVertex), 3, 0x210);
    }
    if (!have_right) {
        printf("renderer: stereo disabled (no memory for the eye buffers)\n");
    }
    bverts = linearAlloc(BOTTOM_MAX_VERTS * sizeof(GpuVertex));
    BufInfo_Init(&bbuf);
    BufInfo_Add(&bbuf, bverts, sizeof(GpuVertex), 3, 0x210);
    memset(&map_cache, 0, sizeof(map_cache));
    map_cache.tpage = MAP_TPAGE;
    map_cache.clut = MAP_CLUT;
    map_cache.page_x = (MAP_TPAGE & 0xF) * 64; // 0x340
    map_cache.page_y = ((MAP_TPAGE >> 4) & 1) * 256; // 0x100
    (void)MAP_TPAGE;
    (void)MAP_CLUT;
    map_cache.used = 1;
    map_cache.dirty = 2;
    map_cache.variant = 0;
    map_cache.dx0 = map_cache.dy0 = 0;
    map_cache.dx1 = map_cache.dy1 = 256;
    if (!C3D_TexInit(&map_cache.tex, MAP_TEX_DIM, MAP_TEX_DIM,
                     GPU_RGBA8)) {
        printf("gpu: minimap tex init failed\n");
    } else {
        C3D_TexSetFilter(&map_cache.tex, GPU_NEAREST, GPU_NEAREST);
        C3D_TexSetWrap(&map_cache.tex, GPU_CLAMP_TO_EDGE, GPU_CLAMP_TO_EDGE);
        map_cache.initialized = 0; // decode on first present
    }
    C3D_TexInit(&white_tex, 8, 8, GPU_RGBA8);
    static u32 white8[64];
    for (int i = 0; i < 64; i++) white8[i] = 0xFFFFFFFF;
    C3D_TexUpload(&white_tex, white8);
    C3D_TexSetFilter(&white_tex, GPU_NEAREST, GPU_NEAREST);
    static const DrawBackend backend = {
        .reset = C3D_Reset,
        .texpage_mode = C3D_SetTexpageMode,
        .texture_window = C3D_SetTextureWindow,
        .area_start = C3D_SetAreaStart,
        .area_end = C3D_SetAreaEnd,
        .offset = C3D_SetOffset,
        .horizontal_grid = C3D_SetHorizontalGrid,
        .mask = C3D_SetMask,
        .clear_image = C3D_ClearImage,
        .load_image = C3D_LoadImage,
        .store_image = C3D_StoreImage,
        .move_image = C3D_MoveImage,
        .reset_buffer = C3D_ResetBuffer,
        .flush_buffer = C3D_FlushBuffer,
        .push_prim = C3D_PushPrim,
        .exeque_sync = C3D_ExequeSync,
    };
    g_draw_backend = &backend;
    g_sotn3ds_gpu = true;
}

static void draw_top_scene(C3D_RenderTarget* tgt, C3D_BufInfo* info,
                          GpuVertex* base) {
    C3D_FrameDrawOn(tgt);
    C3D_RenderTargetClear(tgt, C3D_CLEAR_ALL, 0x000000FF, 0);
    C3D_BindProgram(&program);
    C3D_SetAttrInfo(&attr);
    C3D_SetBufInfo(info);
    C3D_TexEnv* env = C3D_GetTexEnv(0);
    C3D_TexEnvInit(env);
    C3D_TexEnvSrc(env, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
    C3D_TexEnvFunc(env, C3D_Both, GPU_MODULATE);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                   GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                   GPU_ONE_MINUS_SRC_ALPHA);
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
    C3D_CullFace(GPU_CULL_NONE);
    DSP_FlushDataCache(base, vcount * sizeof(GpuVertex));
    // Match Software's draw-area clipping. The draw area and vertices use PS1
    // buffer coordinates; normalize the current draw buffer, then map the area
    // through the same portrait transform as the vertices.
    if (tgt->frameBuf.width < tgt->frameBuf.height) {
        int src_w = content_w();
        int src_h = content_h();
        int origin = area_x0;
        int oy = area_y0;
        int wide_stage = wide_stage_active(src_w, src_h);
        int margin = wide_stage ? g_WideX : 0;
        int ax0 = wide_stage ? -margin
                             : CLAMP(area_x0 - origin, 0, src_w - 1);
        int ax1 = wide_stage ? src_w - 1 + margin
                             : CLAMP(area_x1 - origin, 0, src_w - 1);
        int ay0 = CLAMP(area_y0 - oy, 0, src_h - 1);
        int ay1 = CLAMP(area_y1 - oy, 0, src_h - 1);
        if (ax0 <= ax1 && ay0 <= ay1) {
            int tw = tgt->frameBuf.width;
            int th = tgt->frameBuf.height;
            int px0 = display_map_x_int(ax0, src_w, src_h);
            int px1 = display_map_x_int(ax1, src_w, src_h);
            int py0 = display_map_y_int(ay0, src_w, src_h);
            int py1 = display_map_y_int(ay1, src_w, src_h);
            // Portrait target: screen x maps to framebuffer -y, screen y to -x.
            int left = CLAMP(tw - py1, 0, tw);
            int right = CLAMP(tw - py0, 0, tw);
            int top_ = CLAMP(th - px1, 0, th);
            int bottom = CLAMP(th - px0, 0, th);
            C3D_SetScissor(GPU_SCISSOR_NORMAL, left, top_, right, bottom);
        }
    }
    for (int i = 0; i < texture_count; i++) {
        TexCache* t = &textures[i];
        if (t->used && t->needs_flush && t->last_used_frame == gpu_frame) {
            if (g_perf_trace) {
                unsigned long long ft0 = osGetTime();
                flush_texture(t);
                bud_flush += osGetTime() - ft0;
            } else {
                flush_texture(t);
            }
        }
    }
    for (int i = 0; i < ccount; i++) {
        // Split the command list if the ring fills mid-frame (menus with
        // many texture switches). FrameSplit submits synchronously and
        // restarts the ring, preventing GPUCMD overflow svcBreaks.
        if ((i & 255) == 0 && i > 0) {
            u32 *dontcare; u32 sz, off;
            GPUCMD_GetBuffer(&dontcare, &sz, &off);
            if (off + 0x1000 > sz) {
                C3D_FrameSplit(0);
            }
        }
        int texid = cmds[i].tex;
        // Harden against stale/evicted ids: character select can fill the
        // texture cache and reuse entries between command recording and
        // present. Never bind an out-of-range or unused texture.
        if (texid < 0 || texid >= texture_count || !textures[texid].used) {
            C3D_TexBind(0, &white_tex);
        } else {
            C3D_TexBind(0, &textures[texid].tex);
        }
        // PS1 semi-transparency modes. Mode 0 (0.5B+0.5F) is the default
        // src-alpha over (the vertex alpha is 0.5); 1 is additive B+F, 2 is
        // subtractive B-F (the dim overlays), 3 is B+0.25F (alpha 0.25).
        switch (cmds[i].blend) {
        case 1:
            // B + F, with F weighted by the vertex alpha (1.0 here)
            C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                           GPU_ONE, GPU_SRC_ALPHA, GPU_ONE);
            break;
        case 2:
            // B - F (the map dim quad); alpha 1.0, so the texel mask decides
            C3D_AlphaBlend(GPU_BLEND_REVERSE_SUBTRACT,
                           GPU_BLEND_REVERSE_SUBTRACT, GPU_SRC_ALPHA, GPU_ONE,
                           GPU_SRC_ALPHA, GPU_ONE);
            break;
        case 3:
            C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                           GPU_ONE, GPU_SRC_ALPHA, GPU_ONE);
            break;
        default:
            C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA,
                           GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA,
                           GPU_ONE_MINUS_SRC_ALPHA);
            break;
        }
        C3D_DrawArrays(GPU_TRIANGLES, cmds[i].first, cmds[i].count);
    }
}

void Sotn3dsGpuPresent(void) {
    unsigned long long fr_t0 = g_perf_trace ? osGetTime() : 0;
    if (hidKeysDown() & KEY_TOUCH) {
        touchPosition tp;
        hidTouchRead(&tp);
        bottom_ui_touch(tp.px, tp.py);
    }
    if (g_perf_trace) {
        extern void Sotn3dsGpuTraceState(void) __attribute__((weak));
        if (Sotn3dsGpuTraceState) Sotn3dsGpuTraceState();
        extern void Sotn3dsMenuStuckProbe(void) __attribute__((weak));
        if (Sotn3dsMenuStuckProbe) Sotn3dsMenuStuckProbe();
    }
    if (g_perf_trace) {
        if (bud_last_present) bud_loop += fr_t0 - bud_last_present;
        bud_last_present = fr_t0;
        bud_frames++;
    }
    static unsigned fps_frames;
    static unsigned long long fps_last;
    static unsigned fps_last_fps;
    // FPS counting serves the optional bottom-screen counter (show_fps) and
    // perf.txt logging; it does not enable logging/tracing by itself.
    if (g_perf_trace || show_fps) {
    fps_frames++;
    unsigned long long now_ms = g_perf_trace ? fr_t0 : osGetTime();
    if (fps_last == 0) {
        fps_last = now_ms;
    } else if (now_ms - fps_last >= 1000) {
        // Shown on the bottom screen instead of printed to the console (the
        // console's screen is the minimap now).
        fps_last_fps = fps_frames;
        {
            extern void Sotn3dsGpuPoolCensus(void) __attribute__((weak));
            if (g_perf_trace && Sotn3dsGpuPoolCensus) {
                Sotn3dsGpuPoolCensus();
            }
        }
        if (g_perf_trace) {
            // Clock calibration: cost of one svcGetSystemTick() call, in us.
            // If this is not ~0.1 us, any timing that brackets work with it is
            // dominated by the clock itself.
            s64 c0 = svcGetSystemTick();
            for (int i = 0; i < 1000; i++) {
                (void)svcGetSystemTick();
            }
            s64 c1 = svcGetSystemTick();
            static double tick_us;
            tick_us = (double)(c1 - c0) * 1000.0 / 268111856.0 * 1000.0 /
                      1000.0;
            {
                extern void Sotn3dsTrace(const char* fmt, ...)
                    __attribute__((weak));
                if (Sotn3dsTrace) {
                    Sotn3dsTrace("PERF5 tick_us=%.4f", tick_us);
                }
            }
        }
        {
            // One line per second: the numbers that identify a hot scene.
            extern void Sotn3dsTrace(const char* fmt, ...)
                __attribute__((weak));
            if (g_perf_trace && Sotn3dsTrace) {
                unsigned f = bud_frames ? bud_frames : 1;
                // Time decomposition per frame, in ms:
                //   loop  = wall clock between presents (the frame budget)
                //   sync  = waiting for the GPU in C3D_FrameBegin
                //   press = our recording time inside Sotn3dsGpuPresent
                //   dec   = texture decoding,  ld = VRAM image writes
                // sync ~= loop means GPU-bound (fill/overdraw); press ~= loop
                // means CPU-bound in our own draw recording.
                Sotn3dsTrace(
                    "PERF fps=%u cmds=%d verts=%d tex=%d hit=%u miss=%u "
                    "ovf=%u cls=%u clsel=%u two=%u | loop=%.1f sync=%.1f "
                    "press=%.1f dec=%.1f ld=%.1f ldc=%u frames=%u",
                    fps_last_fps, ccount, vcount, texture_count, dbg_hits,
                    dbg_misses, dbg_ovf, dbg_class_calls, dbg_class_entries,
                    dbg_two_pass, (double)bud_loop / f, (double)bud_sync / f,
                    (double)bud_frame / f, (double)bud_dec / f,
                    (double)bud_ld / f, bud_ldcalls, bud_frames);
                {
                    unsigned n = g_Sotn3dsTFrameCount ?
                                     g_Sotn3dsTFrameCount : 1;
                    extern void Sotn3dsTrace(const char* fmt, ...)
                        __attribute__((weak));
                    if (g_perf_trace && Sotn3dsTrace) {
                        extern unsigned long long g_Sotn3dsTDrawOTag,
                            g_Sotn3dsTEa7cc, g_Sotn3dsT1361;
                        Sotn3dsTrace(
                            "PERF2 update=%.1f render=%.1f otag=%.1f ea=%.1f "
                            "spu=%.1f push=%.1f pc=%u n=%u",
                            (double)g_Sotn3dsTUpdate / n,
                            (double)g_Sotn3dsTRender / n,
                            (double)g_Sotn3dsTDrawOTag / n,
                            (double)g_Sotn3dsTEa7cc / n,
                            (double)g_Sotn3dsT1361 / n,
                            (double)g_Sotn3dsTPushTime / n,
                            g_Sotn3dsTPushCalls, n);
                        {
                            extern void Sotn3dsTrace(const char* fmt, ...)
                                __attribute__((weak));
                            if (g_perf_trace && Sotn3dsTrace) {
                                extern unsigned g_Sotn3dsTWords;
                                Sotn3dsTrace(
                                    "PERF4 envs=%u multi=%u calls=%u "
                                    "words=%u pushus=%.2f tiles=%u "
                                    "fulls=%u dirty=%u evict=%u texsync=%u",
                                    g_Sotn3dsTPrimEnvs,
                                    g_Sotn3dsTMultiDispatch,
                                    g_Sotn3dsTPushCalls, g_Sotn3dsTWords,
                                    g_Sotn3dsTPushCalls ?
                                        (double)pust_ticks * 1000.0 /
                                            268111856.0 * 1000.0 /
                                            (double)g_Sotn3dsTPushCalls :
                                        0.0,
                                    bud_tiles, bud_fulls, dbg_dirty,
                                    dbg_evict, dbg_texsync);
                            {
                                extern void Sotn3dsTrace(const char* fmt, ...)
                                    __attribute__((weak));
                                if (g_perf_trace && Sotn3dsTrace) {
                                    Sotn3dsTrace(
                                        "PERF6 novictim=%u texfail=%u "
                                        "parked=%d tex=%d keys=%u peak=%u "
                                        "new_sec=%u age=%.1f free=%uK",
                                        dbg_novictim, dbg_texfail,
                                        pending_delete_count, texture_count,
                                        census_used, census_peak,
                                        census_sec_count,
                                        dbg_evict_age_n ?
                                            (double)dbg_evict_age_sum /
                                                dbg_evict_age_n :
                                            0.0,
                                        (unsigned)((unsigned long)
                                                       linearSpaceFree() >>
                                                   10));
                                    Sotn3dsTrace(
                                        "PERF7 dec_ms=%.2f flush_ms=%.2f vblank_ms=%.2f idxh=%u idxm=%u dcalls=%u",
                                        (double)bud_dec / f,
                                        (double)bud_flush / f,
                                        (double)bud_vblank / f,
                                        dbg_idx_hit, dbg_idx_miss,
                                        dbg_decode_calls);
                                    dbg_idx_hit = dbg_idx_miss = dbg_decode_calls = 0;
                                }
                            }
                            }
                            g_Sotn3dsTPrimEnvs = 0;
                            g_Sotn3dsTMultiDispatch = 0;
                            g_Sotn3dsTWords = 0;
                            pust_ticks = 0;
                        }
                    }
                    g_Sotn3dsTUpdate = g_Sotn3dsTRender = 0;
                    g_Sotn3dsTSubmit = 0;
                    g_Sotn3dsTDrawOTag = g_Sotn3dsTEa7cc = g_Sotn3dsT1361 = 0;
                    g_Sotn3dsTPushTime = 0;
                    g_Sotn3dsTPushCalls = 0;
                    {
                        extern void Sotn3dsTrace(const char* fmt, ...)
                            __attribute__((weak));
                        if (g_perf_trace && Sotn3dsTrace) {
                            Sotn3dsTrace(
                                "PERF3 codes %u %u %u %u %u %u %u %u",
                                dbg_code_hist[0], dbg_code_hist[1],
                                dbg_code_hist[2], dbg_code_hist[3],
                                dbg_code_hist[4], dbg_code_hist[5],
                                dbg_code_hist[6], dbg_code_hist[7]);
                        }
                        for (int k = 0; k < 8; k++) dbg_code_hist[k] = 0;
                    }
                    g_Sotn3dsTFrameCount = 0;
                }
            }
            dbg_hits = dbg_misses = dbg_decodes = dbg_uploads = dbg_dirty = 0;
            dbg_evict = dbg_texsync = 0;
            dbg_novictim = 0;
            dbg_texfail = 0;
            census_sec_count = 0;
            census_sec++;
            dbg_evict_age_sum = dbg_evict_age_n = 0;
            dbg_ovf = 0;
            dbg_class_calls = dbg_class_entries = dbg_two_pass = 0;
        }
#if defined(SOTN3DS_GPU_PERF)
        printf("gpu_fps=%u\n", fps_frames);
        fflush(stdout);
#endif
        fps_frames = 0;
        bud_dec = 0;
        bud_fulls = 0;
        bud_tiles = 0;
        bud_ld = 0;
        bud_ldcalls = 0;
        bud_frame = 0;
        bud_flush = 0;
        bud_vblank = 0;
        bud_sync = 0;
        bud_loop = 0;
        bud_frames = 0;
        bud_stereo = 0;
        fps_last = now_ms;
        dbg_ovf = 0;
    }
    } else if (fps_frames || fps_last || fps_last_fps) {
        fps_frames = 0;
        fps_last = 0;
        fps_last_fps = 0;
    }
    // Minimap: render the map OUR way (see docs/BOTTOM_MAP_BLACK_DIAGNOSIS.md)
    // - from the blueprint bitmap and the reveal flags, with our own palette.
    // The retail pipeline samples a VRAM page whose palette nothing on this
    // port loads. Rebuild only when the reveal flags change (memcmp 0x400).
    {
        extern const u8* Sotn3dsMapFlags(void) __attribute__((weak));
        extern u32 Sotn3dsMapSecretState(void) __attribute__((weak));
        extern void Sotn3dsMapBuild(u32*) __attribute__((weak));
        static u8 saved_flags[0x400];
        static u32 saved_secrets;
        static u8 have_saved;
        // The image also depends on the STAGE (the normal and inverted castles
        // map their tiles differently), so a flags-only cache served a stale
        // picture after a castle change - the minimap looked empty.
        static int saved_stage = -1;
        if (Sotn3dsMapFlags && Sotn3dsMapBuild) {
            const u8* flags = Sotn3dsMapFlags();
            u32 secrets = Sotn3dsMapSecretState ? Sotn3dsMapSecretState() : 0;
            int in_play = 0;
            {
                int tx = -1, ty = -1;
                extern int Sotn3dsMapCursor(int*, int*) __attribute__((weak));
                if (Sotn3dsMapCursor && Sotn3dsMapCursor(&tx, &ty) == 0) {
                    in_play = 1;
                }
            }
            if (in_play &&
                (!have_saved || saved_stage != g_StageId ||
                 saved_secrets != secrets ||
                 memcmp(saved_flags, flags, 0x400) != 0)) {
                static u32 linear[MAP_IMG_W * MAP_IMG_H];
                // full pow2 texture buffer: the image's 40x40 blocks sit
                // at the top-left of the 64x64-block layout, the rest black
                static u32 tiled[MAP_TEX_DIM * MAP_TEX_DIM];
                static u8 tiled_zeroed;
                Sotn3dsMapBuild(linear);
                if (!tiled_zeroed) {
                    memset(tiled, 0, sizeof(tiled));
                    tiled_zeroed = 1;
                }
                for (int ty = 0; ty < MAP_IMG_H / 8; ty++) {
                    for (int tx = 0; tx < MAP_IMG_W / 8; tx++) {
                        u32 p[64];
                        for (int py = 0; py < 8; py++) {
                            for (int px = 0; px < 8; px++) {
                                p[py * 8 + px] =
                                    linear[(ty * 8 + py) * MAP_IMG_W +
                                           tx * 8 + px];
                            }
                        }
                        ps1_swizzle_tile8(p);
                        memcpy(&tiled[(ty * (MAP_TEX_DIM / 8) + tx) * 64], p,
                               sizeof(p));
                    }
                }
                C3D_TexUpload(&map_cache.tex, tiled);
                C3D_TexFlush(&map_cache.tex);
                map_cache.initialized = 1;
                memcpy(saved_flags, flags, 0x400);
                saved_secrets = secrets;
                saved_stage = g_StageId;
                have_saved = 1;
            }
        }
    }
    // Drain parked texture handles at the start as well as the end: a present
    // that returns early (FrameBegin failure) must not let them accumulate.
    process_pending_deletes();
    unsigned long long sync_t0 = g_perf_trace ? osGetTime() : 0;
    // CPU/GPU overlap: loop becomes max(CPU, GPU) instead of the sum. The
    // fallback keeps correctness if the GPU is still busy.
    if (!C3D_FrameBegin(C3D_FRAME_NONBLOCK)) {
        C3D_FrameSync();
        if (!C3D_FrameBegin(C3D_FRAME_SYNCDRAW)) {
            return;
        }
    }
    if (g_perf_trace) bud_sync += osGetTime() - sync_t0;
    C3D_ProcessFbCaptures();
    if (top) {
        prev_frame_map.valid = 1;
        prev_frame_map.area_y0 = area_y0;
        prev_frame_map.src_w = content_w();
        prev_frame_map.src_h = content_h();
        prev_frame_map.grid_source = grid_source;
        prev_frame_map.grid_target = grid_target;
        prev_frame_map.native_fit = native_fit(prev_frame_map.src_w,
                                               prev_frame_map.src_h);
    }
    {
        static int traced;
        if (!traced) {
            extern void Sotn3dsTrace(const char* fmt, ...)
                __attribute__((weak));
            if (Sotn3dsTrace) {
                Sotn3dsTrace("GPU ot last_slot=%d", g_psyz_ot_slot);
                traced = 1;
            }
        }
    }
    // ---- top screen: the scene, once per eye when the 3D slider is up ----
    // Both eyes were built during primitive recording (see add_vertex); the
    // right-eye pass is the same geometry with the opposite shift. Slider at 0
    // = single pass, exactly as before.
    if (stereo_active) {
        bud_stereo++;
    }
    draw_top_scene(top, &vbuf[gpu_frame & 1], vertices[gpu_frame & 1]);
    if (stereo_active) {
        draw_top_scene(top_right, &vbuf_r[gpu_frame & 1],
                       vertices_r[gpu_frame & 1]);
    }
    // ---- bottom screen: Map | Settings tabs ----
    {
        int tile_x = -1, tile_y = -1;
        int have_marker = Sotn3dsMapCursor &&
                          Sotn3dsMapCursor(&tile_x, &tile_y) == 0;
        C2D_TargetClear(bottom, 0xFF000000);
        C2D_SceneBegin(bottom); // flush citro2d, FrameDrawOn, set the viewport
        C3D_BindProgram(&program);
        C3D_SetAttrInfo(&attr);
        C3D_SetBufInfo(&bbuf);
        if (u_stereo >= 0) {
            C3D_FVUnifSet(GPU_VERTEX_SHADER, u_stereo, 0.0f, 0.0f, 0.0f, 0.0f);
        }
        C3D_TexEnv* env2 = C3D_GetTexEnv(0);
        C3D_TexEnvInit(env2);
        C3D_TexEnvSrc(env2, C3D_Both, GPU_TEXTURE0, GPU_PRIMARY_COLOR, 0);
        C3D_TexEnvFunc(env2, C3D_Both, GPU_MODULATE);
        // opaque: the map is a solid image, the UI/marker/digits are drawn over
        C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO,
                       GPU_ONE, GPU_ZERO);
        C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR);
        C3D_CullFace(GPU_CULL_NONE);
        // The top pass leaves a draw-area scissor set; it must not clip the
        // bottom screen.
        C3D_SetScissor(GPU_SCISSOR_DISABLE, 0, 0, 0, 0);

        // The Map tab is a 320x216 window below the tab strip into the
        // 320x320 blueprint: the full castle width is visible, the vertical
        // window (43 of the 64 tile rows) scrolls to keep the player in view.
        float win_x = 0.0f;
        float win_y = 0.0f;
        if (have_marker) {
            win_y = (float)tile_y * MAP_TILE_PX - MAP_BOTTOM_H * 0.5f;
            if (win_y < 0.0f) win_y = 0.0f;
            if (win_y > MAP_IMG_H - MAP_BOTTOM_H) {
                win_y = (float)(MAP_IMG_H - MAP_BOTTOM_H);
            }
        }
        // One vertex stream, disjoint segments: the GPU reads the buffer
        // asynchronously AFTER the frame is recorded, so re-using the same
        // range (bcount resets) made every earlier draw sample whatever the
        // last write left there. Segment (first, count) per draw, like the
        // main pass's cmds[].
        bcount = 0;
        int s_map = -1, n_map = 0;
        if (bottom_tab == BOTTOM_TAB_MAP && have_marker &&
            map_cache.initialized) {
            u32 white = 0xFFFFFFFF;
            s_map = bcount;
            {
                // image px of the 512-wide texture, into the 256-space
                // bquad divides by (bquad is shared with the 8x8
                // white_tex quads): 256/512 = 0.5
                bquad(0.0f, (float)BOTTOM_TAB_H, MAP_BOTTOM_W, MAP_BOTTOM_H,
                      win_x * 0.5f, win_y * 0.5f,
                      (win_x + MAP_BOTTOM_W) * 0.5f,
                      (win_y + MAP_BOTTOM_H) * 0.5f, white, 1);
            }
            n_map = bcount - s_map;
        }
        int s_white = bcount;
        if (bottom_tab == BOTTOM_TAB_MAP) {
            // player marker: 4x4 tile outline + centre dot, in a colour the
            // map palette does not use (red)
            u32 red = 0xFF3020FFu;
            if (have_marker) {
                // marker: one map tile is 5px, so a 1px ring around it is 7x7
                // and starts one pixel out on every side.
                float mx = (float)tile_x * MAP_TILE_PX;
                float my = (float)BOTTOM_TAB_H +
                           (float)tile_y * MAP_TILE_PX - win_y;
                if (my >= (float)BOTTOM_TAB_H - MAP_TILE_PX &&
                    my < (float)(BOTTOM_TAB_H + MAP_BOTTOM_H)) {
                    bquad(mx - 1.0f, my - 1.0f, 7.0f, 1.0f, 0, 0, 8, 8, red,
                          0);
                    bquad(mx - 1.0f, my + 5.0f, 7.0f, 1.0f, 0, 0, 8, 8, red,
                          0);
                    bquad(mx - 1.0f, my, 1.0f, 5.0f, 0, 0, 8, 8, red, 0);
                    bquad(mx + 5.0f, my, 1.0f, 5.0f, 0, 0, 8, 8, red, 0);
                }
            }
            // FPS, bottom-left, controlled by Settings -> FPS COUNTER
            // (independent of perf.txt logging/tracing).
            if (show_fps) {
                unsigned fps = fps_last_fps;
                int d0 = (int)((fps / 10) % 10);
                int d1 = (int)(fps % 10);
                float px = 2.0f;
                float x = 2.0f, y = 228.0f;
                u32 grey = 0xB0B0B0FFu;
                bdigit(fps >= 100 ? 9 : d0, x, y, px, grey);
                bdigit(d1, x + 8.0f, y, px, grey);
            }
        } else {
            draw_bottom_settings();
        }
        draw_bottom_tabs();
        int n_white = bcount - s_white;
        if (bcount > 0) {
            DSP_FlushDataCache(bverts, bcount * sizeof(GpuVertex));
        }
        if (n_map > 0) {
            C3D_TexBind(0, &map_cache.tex);
            C3D_DrawArrays(GPU_TRIANGLES, s_map, n_map);
        }
        if (n_white > 0) {
            C3D_TexBind(0, &white_tex);
            C3D_DrawArrays(GPU_TRIANGLES, s_white, n_white);
        }
    }
    C3D_FrameEnd(0);
    process_pending_deletes();
    C3D_FrameReset();
    // Removing the per-frame replay fflush also removed its accidental
    // pacing. Wait for the display's next VBlank so the game runs at its
    // intended 60 Hz instead of 120.
    {
        unsigned long long vt0 = g_perf_trace ? osGetTime() : 0;
        gspWaitForVBlank();
        if (g_perf_trace) bud_vblank += osGetTime() - vt0;
    }
    if (g_perf_trace) bud_frame += osGetTime() - fr_t0;
    gpu_frame++;
    // All queued commands have been consumed. The next frame may upload
    // different sprite pages, so do not keep stale page textures.
}
