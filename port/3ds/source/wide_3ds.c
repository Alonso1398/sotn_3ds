// SPDX-License-Identifier: AGPL-3.0-or-later
// 3DS native wide-view state. On a 400x240 canvas the centered PS1 256-wide
// frame leaves (400 - 256) / 2 = 72 extra game pixels on each side.
#include <game.h>
#include "wide_3ds.h"

int g_WideX;

void Sotn3dsWideSetEnabled(int enabled) {
    g_WideX = enabled ? 72 : 0;
}

// Extra pixels each side only while wide view is active in gameplay.
s32 Sotn3dsWideGameplayOffset(void) {
    return (g_WideX && g_GameState == Game_Play && g_StageId != STAGE_ST0)
               ? g_WideX
               : 0;
}
