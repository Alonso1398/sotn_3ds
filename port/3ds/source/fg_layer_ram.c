// SPDX-License-Identifier: AGPL-3.0-or-later
// The room's foreground layer is writable on the PS1: it lives in the stage
// overlay's data section, which is loaded into RAM, and the game mutates it at
// runtime (a red door paints its own tiles into it, breakables erase theirs).
//
// In this port the layer data is generated C (const -> .rodata), so those
// writes were a permission fault - the crash on approaching the Underground
// Garden shaft door, where the door was at a perfectly valid tile index inside
// a read-only page.
//
// One room's layer is live at a time, so a single static buffer is enough: it
// is filled when the room is loaded.
#include <string.h>

typedef unsigned short u16;
typedef unsigned int u32;

#define FG_LAYER_TILES 0x8000 // 32768 tiles = 64 KB (a 16x16-page room)
static u16 fg_layer[FG_LAYER_TILES];

u16* Sotn3dsFgWritable(const u16* src, u32 tiles) {
    extern void Sotn3dsTrace(const char* fmt, ...) __attribute__((weak));

    if (!src || tiles == 0) {
        return 0;
    }
    if (tiles > FG_LAYER_TILES) {
        // Never silently truncate: the room would draw/collide wrongly.
        if (Sotn3dsTrace) {
            Sotn3dsTrace("FG layer too big: %u tiles", (unsigned)tiles);
        }
        return 0;
    }
    memcpy(fg_layer, src, tiles * sizeof(u16));
    return fg_layer;
}
