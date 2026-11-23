// SPDX-License-Identifier: AGPL-3.0-or-later
// libgte functions the decomp only declares (INCLUDE_ASM stubs on the PS1
// side) but that statically linked stage modules actually call. The PSP port
// carries the same function in src/main_psp/28A90.c; this is that
// implementation, expressed with psyz's C MulMatrix/SetRotMatrix.
#include <psyz.h>
#include <libgte.h>

MATRIX* SetMulMatrix(MATRIX* m0, MATRIX* m1) {
    MATRIX temp;

    temp = *m0;
    MulMatrix(&temp, m1);
    SetRotMatrix(&temp);
    return m0;
}
