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

// The SELECT map and its closing fade keep the original 256x240 presentation
// centered in the wide canvas instead of stretching the map quad.
int Sotn3dsWideMapActive(void) {
    extern bool Sotn3dsMapFadeVisible(void);
    return Sotn3dsMapFadeVisible();
}

// Stage DRE clamps the player's screen X to 8..0xF8 in the 256 frame. In the
// wide view the wall is the room/canvas edge instead (keeping the original
// 8px inset), matching the PC port's Wide_DreWallX; BO6/RBO6 keep the stock
// limit. Cutscenes and pauseEnemies keep the stock limit too.
s32 Sotn3dsWideDreWallX(s32 stock, int right) {
    if (g_StageId != STAGE_DRE || !Sotn3dsWideGameplayOffset() ||
        g_CutsceneHasControl || g_unkGraphicsStruct.pauseEnemies) {
        return stock;
    }
    {
        s32 scroll = g_Tilemap.scrollX.i.hi;
        if (right) {
            s32 limit = stock + g_WideX;
            s32 room_limit = g_Tilemap.width - scroll - 8;
            return limit < room_limit ? limit : room_limit;
        } else {
            s32 limit = stock - g_WideX;
            s32 room_limit = g_Tilemap.x - scroll + 8;
            return limit > room_limit ? limit : room_limit;
        }
    }
}
