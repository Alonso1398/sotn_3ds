// SPDX-License-Identifier: AGPL-3.0-or-later
#ifndef SOTN3DS_TEXT12_H
#define SOTN3DS_TEXT12_H

// Decode UTF-8 / Shift-JIS-ish / ASCII into the 12x16 renderers' byte form.
// pair_all: 0 = letters and space stay single bytes (DRA renderers),
//           1 = every glyph is a 2-byte code (SEL func_801B1FD8).
int Sotn3dsText12Normalize(const char* in, char* out, int cap, int pair_all);

#endif
