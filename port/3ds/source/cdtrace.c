// SPDX-License-Identifier: AGPL-3.0-or-later
// Temporary diagnostic trace for the CD room transition investigation.
//
// The game writes a line here at each interesting state change (game step,
// stage id, room-boundary commit, walk-out machine case) and the file is
// truncated once per boot, so one run's log is self-contained. Consecutive
// identical lines are dropped: the earlier screen trace spammed every frame
// and was unreadable in photos.
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static FILE* s_trace_file;
static char s_trace_last[256];

void Sotn3dsTrace(const char* fmt, ...) {
    char buf[256];
    va_list args;

    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    if (!strcmp(buf, s_trace_last)) {
        return;
    }
    strcpy(s_trace_last, buf);

    if (!s_trace_file) {
        s_trace_file = fopen("sdmc:/3ds/SOTN3DS/trace.log", "w");
        if (!s_trace_file) {
            return;
        }
    }
    fputs(buf, s_trace_file);
    fputc('\n', s_trace_file);
    fflush(s_trace_file);
}
