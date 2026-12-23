# Alucard throwable items / food behaving as glitched last weapon (2026-12-23)

Status: **diagnosed and fixed in test build, awaiting hardware confirmation**.
Stable `04b6a0f75e3b` is untouched.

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

`dist/SOTN3DSGPU-v15-AllWeapons.3dsx`
md5 `e3be0af0d50c6f50480ae1a8a86514c2`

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
