# Research: full-boot load-screen crash (all characters) — 2026-11-19

Crash dump `crash_dump_00000000.dmp` decoded:

- PC `0x00132268` → `UpdateGame` (LTO blob) →
  `mods/sotn-ultimate/src/menu/game_handlers_mod_balance.h` — the mod's
  per-frame patchers `ModApplyBalance` + `ModApplyDubText`.
- **data abort, Permission (page), WRITE to 0x26fd48** — inside the
  unnamed `.rodata` string-literal region (last symbol before:
  `spu_gauss_tbl` @0x26d4c4; next: `depthFmtSizes` @0x275510).
- `r0 = 0x52414E35` = ASCII bytes — text data mid-copy.

## Root cause

`ModApplyDubText` ("the chosen dub's menu text is written over the string
every frame of play", by design on PC where the whole ELF is writable):

```c
d = t->e[i].dst;        // pointer INTO a string literal
s = t->e[i].src[psp];
while (n--) *d++ = *s++; // writes .rodata!
```

`dst` targets are resolved at character-select time (`2C048_mod_player_select.h`:
`t->e[i].dst = *ModTextSlot(...)`) — either name fields in the defs tables
(writable `.data`, fine) or **`g_MenuStr[]` string literals, which on the
3DS are in read-only `.rodata`** → permission fault on the first gameplay
frame.

Why it never crashed in the old direct-boot builds:
`g_ModDub.text.magic` is only initialized by the mod's character-select
screen. Direct boot never ran it, so `ModApplyDubText` returned early
(`magic != MOD_DUB_TEXT_MAGIC`). The full boot goes through character
select → magic set → the patcher activates → crash on the first frame of
Game_Play (right after the NowLoading screen). Character-independent:
Alucard, Richter and Maria all crash for the same reason.

Also cleared by the dump:
- `ModApplyBalance` targets (`g_EquipDefs` 0x2870e4, `g_EnemyDefs`
  0x289f34, `D_800B0188` 0x2aad54) are all writable `.data` — fine.
- NO3 module, rooms (byte offset 0x90 = room 18 of 34), forest spawn
  teleport `{16,132,0x90,NO3,NO3}` — all valid; the NO3 linking work is
  correct and stays.

## Fix options (work mode)

A. **Quick and safe**: `#if defined(SOTN3DS)` early-return in
   `ModApplyDubText`. Gameplay unaffected; the menu text simply stays at
   its initialized variant instead of live-swapping per dub choice.

B. **Proper**: writable string-mirror init on 3DS at boot — copy each
   `g_MenuStr` (and any defs-name) string the dub text patches into a
   static writable pool once, repoint the pointers, then let
   `ModApplyDubText` run normally. Keeps full mod behavior.

C. Restructuring `g_MenuStr` from pointer-array to char arrays — heavy
   decomp surgery, not worth it.

Recommended: A now to unlock the entrance for testing, B as the follow-up
for full mod fidelity.
