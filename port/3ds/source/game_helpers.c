// SPDX-License-Identifier: AGPL-3.0-or-later
// Global copies of the inline helpers from the shared stage headers for the
// DRA/core translation units that call them without including the header.
// The headers make their definitions static for every other SOTN3DS TU.
#include <game.h>
#define SOTN3DS_GLOBAL_HELPERS
#include "../../../src/decelerate.h"
#include "../../../src/set_speed_x.h"

// PS1 kernel helpers used by v1.6 mod/resident code. PsyZ implements the
// critical section; cache flush is a no-op on the 3DS CPU.
void PS1_EnterCriticalSection(void);
void PS1_ExitCriticalSection(void);
void EnterCriticalSection(void) { PS1_EnterCriticalSection(); }
void ExitCriticalSection(void) { PS1_ExitCriticalSection(); }
void FlushCache(void) {}
