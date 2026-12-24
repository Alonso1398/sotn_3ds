// SPDX-License-Identifier: AGPL-3.0-or-later
// Global copies of the inline helpers from the shared stage headers for the
// DRA/core translation units that call them without including the header.
// The headers make their definitions static for every other SOTN3DS TU.
#include <game.h>
#define SOTN3DS_GLOBAL_HELPERS
#include "../../../src/decelerate.h"
#include "../../../src/set_speed_x.h"
