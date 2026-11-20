# SPDX-License-Identifier: AGPL-3.0-or-later
# Globals defined by src/ric, renamed in the SECOND compilation of that
# module (-DMOD_MARIA_SAT, the Saturn Maria: build_mar.sh compiles src/ric
# again with that define). The linker enumerates the collisions; each entry
# is "<symbol>=<new name>" applied to the RIC_MARIA sources only.
set(RIC_MARIA_RENAMES
    MarDoAttack=MAR_MarDoAttack
    MarInit=MAR_MarInit
    MarSetDoubleJump=MAR_MarSetDoubleJump
    g_ModFixedTextBytes=MAR_g_ModFixedTextBytes
    g_ModJpSpill=MAR_g_ModJpSpill
    g_ModPspSpill=MAR_g_ModPspSpill
)
