// SPDX-License-Identifier: AGPL-3.0-or-later
// Persistent 3DS-local settings (sotn3ds.cfg "settings" object).
// These are platform settings, not game/mod save flags.
#ifndef SOTN3DS_SETTINGS_H
#define SOTN3DS_SETTINGS_H

typedef enum {
    SOTN3DS_DISPLAY_4_3 = 0,       // 256x240 -> 320x240 centered (default)
    SOTN3DS_DISPLAY_NO_STRETCH = 1, // 256x240 centered 1:1
    SOTN3DS_DISPLAY_WIDE = 2,      // gameplay 400x240 with 72 px wide margins
} Sotn3dsDisplayMode;

void Sotn3dsSettingsLoad(void);
Sotn3dsDisplayMode Sotn3dsSettingsDisplayMode(void);
void Sotn3dsSettingsSetDisplayMode(Sotn3dsDisplayMode mode);
const char* Sotn3dsSettingsDisplayModeName(Sotn3dsDisplayMode mode);

// Bottom-screen FPS counter (Map tab). Independent of perf.txt logging.
int Sotn3dsSettingsShowFps(void);
void Sotn3dsSettingsSetShowFps(int enabled);

#endif
