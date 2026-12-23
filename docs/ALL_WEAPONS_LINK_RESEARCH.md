# Alucard throwable items / food behaving as glitched last weapon (2026-12-23)

Status: **fixed, hardware-confirmed, and promoted to stable
`5bc11e06e5d4`** (80 SOTN / 20 psyz patches). Stable
`dist/SOTN3DSGPU.3dsx` = `dist/sd/3ds/SOTN3DS/SOTN3DS.3dsx`, md5
`5bc11e06e5d464ef1ecf58d4d06adb69`; test artifact removed.

## Symptom

On stable hardware, most Alucard throwable items (shurikens, bombs, foods,
etc.) do not work; only Monster Vial 1/2 work. Using Pot Roast after a
Monster Vial behaves as a glitched Monster Vial rather than food.

## Root cause: only 17 of 59 weapon overlays were linked

A weapon item is implemented by a weapon overlay selected through
`g_EquipDefs[item].weaponId`; `Play_LoadStageChr` loads it with
`LoadFileSim(..., SimFileType_Weapon*Prg)`, which calls
`HandleWeaponPrg()` -> `LoadWeaponOverlay()` -> `Psyz_ModuleOpen("w<hand>_<id>")`.

The 3DS static target only linked **17** weapon IDs for both hands
(`000,002,007,008,010,012,034,035,037,040,041,043,045,046,050,051,052`;
34 modules). That came from the earlier "PC-supported weapon IDs" list.
Most other weapon source files existed in `src/weapon/w_XXX.c` and compiled,
but referenced:
- external weapon data/arrays that upstream still keeps only in PS1
  assembly (`asm/us/weapon/data/w_XXX.data.s`), plus
- a few uninitialized BSS globals/arrays (e.g. `w_015`, `w_017`, `w_029`,
  `w_039`) and shared `g_HandId` / `g_WeaponCluts` symbols.

Relevant item -> weapon IDs:
- Food (all foods including Pot Roast): weaponId **21** (missing; only
  `w_014`/`w_021` needed the shared `g_HandId`/`g_WeaponCluts` plus palette
  data).
- Monster Vial 1/2/3: 40/41/**42** (42 missing).
- Shuriken/Cross/Buffalo/Flame star/TNT: 15; Bwaka knife/Boomerang/Javelin/
  Fire boomerang/Iron ball: 16; Dynamite: 47; Magic Missile: 22.
- Pentagram/Bat Pentagram: 17; Power of Sire: 18; Neutron bomb: 19;
  Karma Coin: 20; Runesword: 14; Heaven sword: 13.
- Many other weapons/shields (1,3-6,9,11,23-33,36,38,39,42,47-49,53-58) were
  also unlinked.

Because `LoadWeaponOverlay()` closes the previous module and then fails
`Psyz_ModuleOpen()`, the static `D_8017A000` / `D_8017D000` function table
still contained the **previous** weapon's function pointers. Equipping food
(21) after a Monster Vial (40/41) therefore ran the Monster Vial functions
with food parameters — the glitched "summon vial" behavior. This is the same
stale-module-table class as the old unlinked JP-familiar bug.

## Fix (test build)

- Generated wrappers for all **59** weapon IDs for both hands (118 static
  modules), renamed all C-defined and data symbols per hand/weapon, and
  registered all IDs in `static_weapon_entries.inc` /
  `static_weapon_externs.inc` / `weapon_sources.cmake`.
- Converted the missing weapon data from `asm/us/weapon/data/w_XXX.data.s`
  into C data sources under `port/3ds/source/weapons/data/`, with pointer
  relocations and hand-specific `g_HandId` (0/1) / `g_WeaponCluts` tables.
  `w_017` (Pentagram) has BSS-only scratch arrays; added per-hand zeroed BSS.
  `w_044` (Heart Refresh) was already self-contained.
- The generated data C sources are linked once per weapon ID (shared between
  both hands); per-hand state (`g_HandId`, BSS) is duplicated per hand.
- No SOTN/psyz patch-series changes; `tools/verify_patches.sh` remains
  PARITY OK (77 patches).

## Test build

Promoted from `dist/SOTN3DSGPU-v15-AllWeapons3.3dsx`
(md5 `5bc11e06e5d464ef1ecf58d4d06adb69`); supersedes `AllWeapons2`
(`d9ad2bb88bf61be0e67e9b218daa517e`) and `AllWeapons`
(`e3be0af0d50c6f50480ae1a8a86514c2`). Test artifact removed.

Hardware checks:
1. Equip Pot Roast after using Monster Vial 1/2: should eat/heal as food, not
   summon a monster.
2. Test other foods and throwables: Monster Vial 3, shurikens/TNT, bombs/
   Pentagram/Karma Coin, Runesword, Heart Refresh.
3. Check existing weapons and Monster Vial 1/2 still work (no palette/sprite
   regressions).

## Follow-up

- If any weapon's converted data layout is wrong (palette/animation), fix the
  specific `w_XXX_data.c` from the corresponding condition in
  `asm/us/weapon/data/w_XXX.data.s`.
- Optional hardening: on `LoadWeaponOverlay()` failure, reset the target
  `Weapon` table to a safe dummy instead of leaving the previous weapon's
  function pointers; all IDs are now linked so this should not trigger.


## Update 2026-12-23: toadstool crash + Saturn weapons

Hardware feedback on `AllWeapons`: Monster Vial 3 and Karma Coin now work;
eating a poisonous **Toadstool** crashed (`crash_dump_00000011`).

### Toadstool crash root cause/fix (patch `0084`)

`crash_dump_00000011` is a data abort at `func_80113F7C` (`src/dra/71830.c`):
`Entity* other = PLAYER.unkB8;` was NULL and `other->hitboxOffX` read address
0x10. Toadstool's weapon code (`w_021.c` step 4) sets
`PLAYER.hitParams = 0x81; PLAYER.hitPoints = 0;` for self-damage with no
attacker, so `PLAYER.unkB8` is NULL. The PSP branch already had
`if (other == NULL) return;`; PC/3DS lacked it (PS1 happened to read low
memory harmlessly). Patch `0084-dra-toadstool-null-other.patch` applies the
null guard for all targets.

### Saturn exclusive items (Astral Dagger, Woodland Shield, Alucard Spear,
Double Blade Axe)

The Ultimate mod has 4 Saturn-only weapons (`weaponId` 60-63) in
`mods/sotn-ultimate/src/items/weapon/w_06[0-3].c`, stored on the modded disc
in `BIN/WEAPON2.BIN` (2 slots per weapon: hand 0 then hand 1). The previous
3DS build linked only retail weapon IDs 0-58, so equipping one would hit the
same stale-function-table bug. The new test build adds wrappers/registry
entries for 60-63 for both hands, and patch
`0085-pc-weapon2-chr.patch` makes `HandleWeaponChr()` load their art from
`disks/us/BIN/WEAPON2.BIN` using slot `(weaponId - 60) * 2 + handId`.

Woodland Shield's `w_061.c` includes the Saturn Shield Rod spell
(`EntityWeaponShieldSpell`: growing shield, homing vine, thorn burst;
special record 226). Astral Dagger's QCF special, Alucard Spear's specials
and Double Blade Axe are the mod's own C code/data. They are now linked and
should work with the modded disc; verify in the new test build.

Patch series is now **80** SOTN patches (+ 20 psyz), all promoted to stable
`5bc11e06e5d4` after hardware confirmation.


## Update 2026-12-23: Saturn third hand (Holder, L2) crash

`crash_dump_00000012` is a data abort at `MOD_HOLDER_CALLS()` reading
`MOD_HOLDER_TBL` at PS1 address `0x8016FFF0` (`FAR 0x8016fff0`,
`r2 = 0x484F4C44` "HOLD"). On PS1 the Saturn third-hand ("Holder") code is
compiled into `ARC_F2.BIN` after Alucard's sprites and called through that
fixed RAM table; on the static 3DS build the address is unmapped, so pressing
L2 with a holder item crashed.

Fix (patch `0086` + port CMake):
- compile `mods/sotn-ultimate/src/items/holder_code.c` directly into the 3DS
  target (it is already self-contained DRA code);
- under `SOTN3DS`, `mod_holder.h` calls `ModHolderUseCode()` /
  `EntityModHolderFoodCode()` directly instead of reading the PS1 table.
No behavior change on PS1/PC; the Saturn Holder use/food path is unchanged.

The Toadstool "delay before hurting" was checked: `w_021.c` step 1 catches
the food, sets `timer = 12`, `step = 4`, and step 4 applies
`hitParams = 0x81` only after those 12 frames (also `padSim = PAD_DOWN`,
`demo_timer = 20` stun). The Saturn `holder_code.c` uses the same 12-frame
timer. This is the retail food-eaten/stun timing, not a port regression.
