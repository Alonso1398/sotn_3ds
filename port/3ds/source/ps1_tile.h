// SPDX-License-Identifier: AGPL-3.0-or-later
// PICA200 RGBA8 texture tiling: 8x8 blocks in row-major order, with Morton
// swizzling inside each 8x8 block (matches tex3ds swizzle.cpp).
#pragma once
#include <stdint.h>

static inline void ps1_swizzle_tile8(uint32_t* p) {
    static const unsigned char table[][4] = {
        {2, 8, 16, 4},   {3, 9, 17, 5},   {6, 10, 24, 20},
        {7, 11, 25, 21}, {14, 26, 28, 22}, {15, 27, 29, 23},
        {34, 40, 48, 36}, {35, 41, 49, 37}, {38, 42, 56, 52},
        {39, 43, 57, 53}, {46, 58, 60, 54}, {47, 59, 61, 55},
    };
    for (unsigned i = 0; i < sizeof(table) / sizeof(table[0]); i++) {
        uint32_t tmp = p[table[i][0]];
        p[table[i][0]] = p[table[i][1]];
        p[table[i][1]] = p[table[i][2]];
        p[table[i][2]] = p[table[i][3]];
        p[table[i][3]] = tmp;
    }
    uint32_t tmp;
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
            // PICA/C3D upload accepts row-major pixels inside each 8x8 tile.
            for (int i = 0; i < 64; i++) {
                dst[out++] = p[i];
            }
        }
    }
}
