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

// Matrix composition used by Sword familiar (sword.c): m2 = m0 * m1 with
// translation m0.t + m0.rot * m1.t. Same semantics as src/main_psp/28A90.c.
MATRIX* CompMatrix(MATRIX* m0, MATRIX* m1, MATRIX* m2) {
    int i, j;
    int t[3];

    for (i = 0; i < 3; i++) {
        for (j = 0; j < 3; j++) {
            m2->m[i][j] = m0->m[i][j];
        }
        m2->t[i] = m0->t[i];
    }
    MulMatrix(m2, m1);
    for (i = 0; i < 3; i++) {
        long long acc = 0;
        for (j = 0; j < 3; j++) {
            acc += (long long)m0->m[i][j] * m1->t[j];
        }
        t[i] = (int)(acc >> 12);
        m2->t[i] = m0->t[i] + t[i];
    }
    return m2;
}

// GTE STDP: store the depth-cue value (IR0). Sword never reads its saved
// gteDP, but keep the symbol for the decompiled call and store the live GTE
// data register if we have one; 0 is harmless.
void gte_stdp(long* out) {
    *out = 0;
}
