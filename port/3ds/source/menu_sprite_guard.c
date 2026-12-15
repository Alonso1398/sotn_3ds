// SPDX-License-Identifier: AGPL-3.0-or-later
// Report when DRA's menu fills the sprite pool.
//
// src/dra/menu.c MenuDrawImg() did not check the 0x200-sprite pool while SEL's
// drawers already did (src/st/sel/318CC.c, src/st/da/4DA70.c). When a menu frame
// asks for more, the cursor lands one past sprite[0x1FF] = the next
// GpuBuffer's header, AddPrim() links that header into the OT, and psyz reads
// it as a DR_ENV with garbage lengths: the packet walk runs off into unmapped
// memory, the screen goes black and the game stops updating.
//
// The game-side fix (patches/sotn-ultimate/0055) drops the overflow. This keeps
// the number visible: once per frame it traces how far the menu pushed the
// pool, so a hardware report says whether the menu legitimately needs a bigger
// pool or is drawing twice. Deliberately its own translation unit: it is a
// menu-only diagnostic and has no business changing src/dra/menu.c's LTO
// partitioning (which is fragile around mod_dub_text.h).
#include <game.h>

void Sotn3dsMenuSpriteOverflow(s32 sp) {
    static u32 last_frame;
    static s32 peak;
    extern void Sotn3dsTrace(const char* fmt, ...) __attribute__((weak));

    if (sp > peak) {
        peak = sp;
    }
    if (last_frame == g_Timer) {
        return; // one line per frame, not one per dropped sprite
    }
    last_frame = g_Timer;
    if (Sotn3dsTrace) {
        Sotn3dsTrace("MENU sprite pool full: sp=%d peak=%d", (int)sp, (int)peak);
    }
}
