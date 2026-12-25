// SPDX-License-Identifier: AGPL-3.0-or-later
// Shared static-overlay entry for the per-hand weapon wrapper TUs. v1.6 moved
// the Weapon table and Psyz_ModuleStart into src/weapon/w_init.c; including
// that file in the same TU as w_XXX.c conflicts on the old-style prototypes
// (w_XXX.c still defines several helpers as void(void)). Build the table here
// instead, from the already-prefixed symbols each wrapper compiled.
#include <weapon.h>
#include <psyz/module.h>
#include <string.h>

static Weapon s_Sotn3dsWeapon = {
    EntityWeaponAttack, func_ptr_80170004, func_ptr_80170008,
    func_ptr_8017000C,  func_ptr_80170010, func_ptr_80170014,
    GetWeaponId,        LoadWeaponPalette, EntityWeaponShieldSpell,
    func_ptr_80170024,  func_ptr_80170028, WeaponUnused2C,
    WeaponUnused30,     WeaponUnused34,    WeaponUnused38,
    WeaponUnused3C,
};

void Psyz_ModuleStart(void* param) {
    memcpy(param, &s_Sotn3dsWeapon, sizeof(Weapon));
}

void Psyz_ModuleStop(void) {}
