// SPDX-License-Identifier: AGPL-3.0-or-later
// 3DS native wide-view state. On a 400x240 canvas the centered PS1 256-wide
// frame leaves (400 - 256) / 2 = 72 extra game pixels on each side.
#include "wide_3ds.h"

int g_WideX;

void Sotn3dsWideSetEnabled(int enabled) {
    g_WideX = enabled ? 72 : 0;
}
