// SPDX-License-Identifier: AGPL-3.0-or-later
// 3DS native wide-view state. 72 extra game pixels on each side gives the
// fixed 400x240 top canvas when the PS1 256-wide stage frame is centered.
#ifndef SOTN3DS_WIDE_3DS_H
#define SOTN3DS_WIDE_3DS_H

extern int g_WideX;

void Sotn3dsWideSetEnabled(int enabled);
int Sotn3dsWideMapActive(void);

#endif
