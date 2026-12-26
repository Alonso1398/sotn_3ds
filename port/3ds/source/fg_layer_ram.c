// SPDX-License-Identifier: AGPL-3.0-or-later
// The room's foreground layer is writable on the PS1: it lives in the stage
// overlay's data section, which is loaded into RAM, and the game mutates it at
// runtime (a red door paints its own tiles into it, breakables erase theirs).
// Those mutations persist for the whole stage (across room loads) and reset
// when the stage is loaded again.
//
// In this port the layer layouts are generated C data, so we keep mutable RAM
// copies. The cache is stage-scoped: a room's modified layer must survive
// leaving and re-entering the room (e.g. a broken floor used to climb back up),
// and it is cleared whenever Engine_Init starts a stage load.
#include <string.h>

typedef unsigned short u16;
typedef unsigned int u32;

// Sum of every tilemap in the largest stage is under 150 KiB; leave headroom.
#define FG_STAGE_ARENA_TILES (128 * 1024) // 256 KiB of u16
#define FG_STAGE_MAX_ENTRIES 96

typedef struct {
    const u16* src;
    u16* dst;
    u32 tiles;
} FgLayerCacheEntry;

static u16 fg_arena[FG_STAGE_ARENA_TILES];
static u32 fg_arena_used;
static FgLayerCacheEntry fg_cache[FG_STAGE_MAX_ENTRIES];
static u32 fg_cache_count;

void Sotn3dsFgReset(void) {
    fg_arena_used = 0;
    fg_cache_count = 0;
}

u16* Sotn3dsFgWritable(const u16* src, u32 tiles) {
    extern void Sotn3dsTrace(const char* fmt, ...) __attribute__((weak));
    u32 i;
    u16* dst;

    if (!src || tiles == 0) {
        return 0;
    }
    for (i = 0; i < fg_cache_count; i++) {
        if (fg_cache[i].src == src && fg_cache[i].tiles == tiles) {
            return fg_cache[i].dst;
        }
    }
    if (fg_cache_count >= FG_STAGE_MAX_ENTRIES ||
        fg_arena_used + tiles > FG_STAGE_ARENA_TILES) {
        if (Sotn3dsTrace) {
            Sotn3dsTrace("FG layer cache full: %u tiles (%u used)",
                         (unsigned)tiles, (unsigned)fg_arena_used);
        }
        return 0;
    }
    dst = &fg_arena[fg_arena_used];
    fg_arena_used += tiles;
    memcpy(dst, src, tiles * sizeof(u16));
    fg_cache[fg_cache_count].src = src;
    fg_cache[fg_cache_count].dst = dst;
    fg_cache[fg_cache_count].tiles = tiles;
    fg_cache_count++;
    return dst;
}
