// SPDX-License-Identifier: AGPL-3.0-or-later
// PICA200 texture tiling: 8x8 blocks in row-major order, with Morton
// swizzling inside each 8x8 block (matches tex3ds swizzle.cpp).
//
// A tile holds 64 *units*, where a unit is one byte of texture data: one texel
// for every format of 8 bpp or more, and one byte (two texels) for the 4bpp
// formats. The swizzle is a permutation of those 64 unit slots, so the very
// same permutation applies to every texture format - only the element size
// changes with the format's bytes per texel:
//   RGBA8     32 bpp -> 64 x uint32, 256 B per tile -> ps1_swizzle_tile8()
//   RGBA5551  16 bpp -> 64 x uint16, 128 B per tile -> ps1_swizzle_tile8_16()
// The unit index of texel (x,y) is the bit interleave
//   x0 | y0<<1 | x1<<2 | y1<<3 | x2<<4 | y2<<5
// which is what Azahar/Citra's texture codec computes
// (tile offset (MORTON_ROW[y] + MORTON_X[x]) * bytes_per_texel), and tex3ds
// runs the same permutation for every format it emits.
#pragma once
#include <stdint.h>

// Swizzle foursome table: the permutation as 12 rotations of 4 slot indices
// plus 4 pair swaps (the 64 slots split into 16 foursomes; this is the Morton
// order of the 2x2 blocks). Shared by both element widths - a unit is a unit.
static const unsigned char ps1_swizzle_foursome[][4] = {
    {2, 8, 16, 4},   {3, 9, 17, 5},   {6, 10, 24, 20},
    {7, 11, 25, 21}, {14, 26, 28, 22}, {15, 27, 29, 23},
    {34, 40, 48, 36}, {35, 41, 49, 37}, {38, 42, 56, 52},
    {39, 43, 57, 53}, {46, 58, 60, 54}, {47, 59, 61, 55},
};

static inline void ps1_swizzle_tile8(uint32_t* p) {
    for (unsigned i = 0;
         i < sizeof(ps1_swizzle_foursome) / sizeof(ps1_swizzle_foursome[0]);
         i++) {
        const unsigned char* e = ps1_swizzle_foursome[i];
        uint32_t tmp = p[e[0]];
        p[e[0]] = p[e[1]];
        p[e[1]] = p[e[2]];
        p[e[2]] = p[e[3]];
        p[e[3]] = tmp;
    }
    uint32_t tmp;
    tmp = p[12]; p[12] = p[18]; p[18] = tmp;
    tmp = p[13]; p[13] = p[19]; p[19] = tmp;
    tmp = p[44]; p[44] = p[50]; p[50] = tmp;
    tmp = p[45]; p[45] = p[51]; p[51] = tmp;
}

// 16 bpp sibling (RGBA5551 page textures): one 8x8 tile is 128 B = 64 uint16.
// Same permutation, 2-byte elements. Derivation: with 2-byte units the unit
// slot of texel (x,y) is the same Morton index as at 4 bytes/texel (the byte
// offset is (morton * bytes_per_texel) in both cases), so the slot sequence is
// identical and only the swapped element type differs. A host-side test (see
// docs/PERFORMANCE_ROOMS.md, "Smaller cache entries") compared this against the
// bit-interleave formula and against Azahar/Citra's MORTON_ROW + MORTON_X
// tables.
static inline void ps1_swizzle_tile8_16(uint16_t* p) {
    for (unsigned i = 0;
         i < sizeof(ps1_swizzle_foursome) / sizeof(ps1_swizzle_foursome[0]);
         i++) {
        const unsigned char* e = ps1_swizzle_foursome[i];
        uint16_t tmp = p[e[0]];
        p[e[0]] = p[e[1]];
        p[e[1]] = p[e[2]];
        p[e[2]] = p[e[3]];
        p[e[3]] = tmp;
    }
    uint16_t tmp;
    tmp = p[12]; p[12] = p[18]; p[18] = tmp;
    tmp = p[13]; p[13] = p[19]; p[19] = tmp;
    tmp = p[44]; p[44] = p[50]; p[50] = tmp;
    tmp = p[45]; p[45] = p[51]; p[51] = tmp;
}

static inline void ps1_tile_rgba8(
    uint32_t* dst, const uint32_t* src, int w, int h) {
    int out = 0;
    uint32_t p[64];
    for (int ty = 0; ty < h; ty += 8) {
        for (int tx = 0; tx < w; tx += 8) {
            for (int y = 0; y < 8; y++) {
                for (int x = 0; x < 8; x++) {
                    p[y * 8 + x] = src[(ty + y) * w + tx + x];
                }
            }
            ps1_swizzle_tile8(p);
            for (int i = 0; i < 64; i++) {
                dst[out++] = p[i];
            }
        }
    }
}
