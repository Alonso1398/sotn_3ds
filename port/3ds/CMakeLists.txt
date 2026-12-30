# SPDX-License-Identifier: AGPL-3.0-or-later
cmake_minimum_required(VERSION 3.13)
project(sotn3ds C)

include(${DEVKITPRO}/cmake/3DS.cmake)

option(SOTN3DS_GPU "Build the C3D game renderer" ON)
option(SOTN3DS_GPU_PERF "C3D performance spike: one placeholder texture" OFF)
option(SOTN3DS_GPU_NO_DIRTY "C3D diagnostic: decode each page once" OFF)
option(SOTN3DS_TRACE_PRIMS "Debug trace of the first primitives to SD" OFF)

set(UPSTREAM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "bootstrapped sotn-ultimate tree")
set(SOTN3DS ON CACHE BOOL "" FORCE)

add_subdirectory("${UPSTREAM_DIR}/tools/psyz/psyz" psyz)

add_executable(sotn3ds-test
    source/main.c
    "${UPSTREAM_DIR}/tools/psyz/psyz/src/platform/3ds/3ds_module.c"
)

target_include_directories(sotn3ds-test PRIVATE
    "${UPSTREAM_DIR}/tools/psyz/psyz/include"
    "${UPSTREAM_DIR}/tools/psyz/psyz/src/platform/3ds"
    "${CMAKE_CURRENT_SOURCE_DIR}/source"
)
target_link_libraries(sotn3ds-test PRIVATE psyz)
target_compile_options(sotn3ds-test PRIVATE -O2 -g -std=gnu17)

set(SOTN3DS_TITLE "Castlevania: SotN 3DS")
set(SOTN3DS_DESCRIPTION "Symphony of the Night on New 3DS")
set(SOTN3DS_AUTHOR "Lualcala")
set(SOTN3DS_ICON "${CMAKE_CURRENT_SOURCE_DIR}/assets/icon.png")
if(EXISTS "${SOTN3DS_ICON}")
    ctr_generate_smdh(
        OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/SOTN3DS.smdh"
        NAME "${SOTN3DS_TITLE}"
        DESCRIPTION "${SOTN3DS_DESCRIPTION}"
        AUTHOR "${SOTN3DS_AUTHOR}"
        ICON "${SOTN3DS_ICON}"
    )
    ctr_create_3dsx(sotn3ds-test SMDH "${CMAKE_CURRENT_BINARY_DIR}/SOTN3DS.smdh")
else()
    ctr_create_3dsx(sotn3ds-test)
endif()

# ---------------------------------------------------------------------------
# Native game target: DRA + RIC + SEL + NZ0 statically linked.
# ---------------------------------------------------------------------------
set(REPO "${UPSTREAM_DIR}")
include("${CMAKE_CURRENT_SOURCE_DIR}/game_sources.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/weapon_sources.cmake")
include("${CMAKE_CURRENT_SOURCE_DIR}/stage_dup_syms.cmake")

# v1.6 made the weapon overlay entry points external (each overlay is separate
# upstream); in the one-binary 3DS build each weapon/hand needs its own names.
set(WEAPON_DUP_SYMS
    g_HandId
    EntityWeaponAttack
    EntityWeaponShieldSpell
    GetWeaponId
    LoadWeaponPalette
    func_ptr_80170004 func_ptr_80170008 func_ptr_8017000C
    func_ptr_80170010 func_ptr_80170014 func_ptr_80170024 func_ptr_80170028
    WeaponUnused2C WeaponUnused30 WeaponUnused34 WeaponUnused38 WeaponUnused3C
)
foreach(src ${GAME_SOURCE_FILES_WEAPONS})
    get_filename_component(_wname "${src}" NAME_WE)
    if(_wname MATCHES "^w([01])_([0-9][0-9][0-9])$")
        string(TOUPPER "W${CMAKE_MATCH_1}_${CMAKE_MATCH_2}" _prefix)
        set(_defs)
        foreach(_sym ${WEAPON_DUP_SYMS})
            list(APPEND _defs "${_sym}=${_prefix}_${_sym}")
        endforeach()
        set_property(SOURCE ${src} APPEND PROPERTY COMPILE_DEFINITIONS ${_defs})
    endif()
endforeach()
include("${CMAKE_CURRENT_SOURCE_DIR}/ric_maria_rename.cmake")

set(SOTN3DS_STAGE_SRC_GDN "${UPSTREAM_DIR}/mods/sotn-ultimate/src/garden/gdn")
set(SOTN3DS_STAGE_SRC_RGDN "${UPSTREAM_DIR}/mods/sotn-ultimate/src/garden/rgdn")
set(SOTN3DS_STAGE_SRC_PRS "${UPSTREAM_DIR}/mods/sotn-ultimate/src/prison/prs")
set(SOTN3DS_STAGE_SRC_RPRS "${UPSTREAM_DIR}/mods/sotn-ultimate/src/prison/rprs")
set(SOTN3DS_STAGE_SRC_SLB "${UPSTREAM_DIR}/mods/sotn-ultimate/src/garden/slb")
set(SOTN3DS_STAGE_SRC_BO1 "${UPSTREAM_DIR}/src/boss/bo1")
set(SOTN3DS_STAGE_SRC_RBO0 "${UPSTREAM_DIR}/src/boss/rbo0")
set(SOTN3DS_STAGE_SRC_RBO3 "${UPSTREAM_DIR}/src/boss/rbo3")
set(SOTN3DS_STAGE_SRC_RBO4 "${UPSTREAM_DIR}/src/boss/rbo4")

set(SOTN3DS_LINKED_STAGES
    SEL
    NZ0
    NZ1
    NO1
    NO3
    NP3
    NO0
    LIB
    CAT
    RCAT
    NO2
    CHI
    NO4
    ARE
    WRP
    DRE
    GDN
    PRS
    MAD
    ST0
    TOP
    RNO0
    RNO1
    RNO2
    RCHI
    RCEN
    RTOP
    RNZ0
    RNZ1
    DAI
    RWRP
    CEN
    RNO3
    RGDN
    RPRS
    SLB
    RARE
    RDAI
    RLIB
)

set(SOTN3DS_LINKED_BOSSES
    BO0
    BO1
    BO2
    BO3
    BO4
    BO5
    BO7
    MAR
    RBO0
    RBO3
    RBO4
    RBO6
    RBO7
)

add_executable(sotn3ds-game
    source/game_main.c
    source/3ds_settings.c
    source/wide_3ds.c
    source/game_helpers.c
    source/mod_resident.c
    source/iso_3ds.c
    source/fg_layer_ram.c
    source/cluts_safe.c
    source/lba_demokey.c
    source/menu_sprite_guard.c
    source/pool_guard.c
    source/charmenu_native.c
    # Primitive-pool / ordering-table guard (see the file and
    # docs/PAUSE_MENU_RESEARCH.md): DRA's menu drawing does not bounds-check
    # the per-buffer primitive pools, and an overflow makes the GPU walker
    # follow garbage - black screen and hang when the pause menu opens.
    # The same menu's CD descriptors (g_LbaSdRihVh..g_LbaSdMarVb) and the mod's
    # own ModCharSdLocs(): src/dra/cd.c, which has them on the PlayStation, is
    # not compiled here.
    source/lba_char_sd.c
    # PSP Maria's mar2.c glue (voice-id mapping, two-subweapon HUD/state,
    # PSP item-drop frames, Circle swap) for the static build.
    source/maria_psp_glue.c
    # The Richter/Maria pause menu's drawing (see charmenu_native.c): compiled
    # in because the mod ships it as a PS1 overlay only to save PS1 RAM.
    "${UPSTREAM_DIR}/mods/sotn-ultimate/src/pause_menu/charmenu.c"
    # Alucard's Extra settings / Voices / Minimap / Music rows and popups
    # (sysopt.c): on PS1 this is the code appended to ARC_F2.BIN after
    # Alucard's sprites; 3DS compiles it natively instead of using the
    # retail Passthrough stubs in src/pc/stubs.c.
    "${UPSTREAM_DIR}/mods/sotn-ultimate/src/pause_menu/sysopt.c"
    # Saturn third-hand ("Holder") use/food code: on PS1 it rides in
    # ARC_F2.BIN and is reached through MOD_HOLDER_TBL; 3DS links it directly
    # (patch 0086 avoids dereferencing the PS1 RAM table address).
    "${UPSTREAM_DIR}/mods/sotn-ultimate/src/items/holder_code.c"
    source/cdtrace.c
    source/text12.c
    ${GAME_SOURCE_FILES_WEAPONS}
    "${UPSTREAM_DIR}/tools/psyz/psyz/src/platform/3ds/3ds_module.c"
    ${GAME_SOURCE_FILES_PC}
    ${GAME_SOURCE_FILES_DRA}
    ${GAME_SOURCE_FILES_RIC}
    ${GAME_SOURCE_FILES_MARIA}
)

# ---------------------------------------------------------------------------
# String re-encoding (tools/sotn_str): the 8x8-font literals marked
# `_S("...")` are stored as glyph-table indices (mostly ASCII - 0x20, with
# some punctuation mapping to other slots: '$' = 0x04, '1' = 0x11, ...).
# The upstream CMake targets run this pre-compiler through
# C_COMPILER_LAUNCHER; this target was built outside that CMake and never did,
# so every 8x8 string was raw ASCII (+0x20): "$1" rendered as "DQ" and "$25"
# as "DRU" (TABLE[0x24]='D', [0x31]='Q', [0x32]='R', [0x35]='U'), while plain
# letters mostly looked right because lowercase aliases uppercase shapes.
# ---------------------------------------------------------------------------
find_program(SOTN_STR_CARGO cargo)
if(NOT SOTN_STR_CARGO)
    message(FATAL_ERROR "cargo is required to build tools/sotn_str")
endif()
set(SOTN_STR_TARGET_DIR "${CMAKE_BINARY_DIR}/sotn_str")
# host tool: cargo always writes a bare `sotn_str` (on the cross toolchain
# CMAKE_EXECUTABLE_SUFFIX is ".elf", which does not exist)
if(WIN32)
    set(SOTN_STR_BIN "${SOTN_STR_TARGET_DIR}/release/sotn_str.exe")
else()
    set(SOTN_STR_BIN "${SOTN_STR_TARGET_DIR}/release/sotn_str")
endif()
add_custom_command(
    OUTPUT "${SOTN_STR_BIN}"
    COMMAND ${CMAKE_COMMAND} -E env
        "CARGO_TARGET_DIR=${SOTN_STR_TARGET_DIR}"
        "${SOTN_STR_CARGO}" build --release
        --manifest-path "${UPSTREAM_DIR}/tools/sotn_str/Cargo.toml"
    DEPENDS
        "${UPSTREAM_DIR}/tools/sotn_str/Cargo.toml"
        "${UPSTREAM_DIR}/tools/sotn_str/Cargo.lock"
        "${UPSTREAM_DIR}/tools/sotn_str/src/main.rs"
    VERBATIM
    COMMENT "Building host sotn_str")
add_custom_target(sotn_str_host DEPENDS "${SOTN_STR_BIN}")
add_dependencies(sotn3ds-game sotn_str_host)
set_target_properties(sotn3ds-game PROPERTIES
    C_COMPILER_LAUNCHER "${SOTN_STR_BIN};cc")


# Saturn Maria (src/ric compiled a second time with MOD_MARIA_SAT, see
# build_mar.sh). WIP: blocked on an LTO section-type conflict in the mod's
# generated menu-text arrays (mod_dub_text.h) when that header is pulled
# into the second ric compilation. Off by default; see
# docs/MARIA_RESEARCH.md.
option(SOTN3DS_MARIA_SAT "Build the Saturn Maria (second src/ric compile)" ON)

if(SOTN3DS_MARIA_SAT)
# The Saturn Maria is src/ric compiled a second time with MOD_MARIA_SAT
# (mods/sotn-ultimate/tools/build_mar.sh). Every global that module defines
# is renamed so both copies can live in one binary.
target_compile_definitions(sotn3ds-game PRIVATE SOTN3DS_MARIA_SAT)

# v1.5's gen_mar_assets.py emits some of the Saturn Maria's animations as
# *linker aliases* instead of definitions (build/us/mod/mar/mar_alias.txt,
# which build_mar.sh feeds to the linker as mar_syms.txt). We link one binary,
# so apply the same aliases as preprocessor renames, on top of the MAR_
# prefixing below - both sides of an alias are prefixed, and GCC expands the
# two defines recursively (D_80155704 -> MAR_D_80155704 -> MAR_D_8015569C).
if(EXISTS "${UPSTREAM_DIR}/build/us/mod/mar/mar_alias.txt")
    file(STRINGS "${UPSTREAM_DIR}/build/us/mod/mar/mar_alias.txt" _mar_aliases
        REGEX "^[A-Za-z_][A-Za-z0-9_]*[ ]*=[ ]*[A-Za-z_][A-Za-z0-9_]*[ ]*;")
    foreach(_alias ${_mar_aliases})
        string(REGEX REPLACE "[ ]*=[ ]*" "=" _alias "${_alias}")
        string(REGEX REPLACE ";.*$" "" _alias "${_alias}")
        string(REPLACE "=" ";" _kv "${_alias}")
        list(GET _kv 0 _from)
        list(GET _kv 1 _to)
        list(APPEND RIC_MARIA_RENAMES "MAR_${_from}=MAR_${_to}")
    endforeach()
endif()

foreach(src ${GAME_SOURCE_FILES_RIC_MARIA})
    target_sources(sotn3ds-game PRIVATE ${src})
    set(defs MOD_MARIA_SAT)
    foreach(ren ${RIC_MARIA_RENAMES})
        list(APPEND defs "${ren}")
    endforeach()
    list(APPEND defs "Psyz_ModuleStart=MARIA_SAT_ModuleStart")
    set_property(SOURCE ${src} APPEND PROPERTY COMPILE_DEFINITIONS ${defs})
    set_property(SOURCE ${src} APPEND PROPERTY INCLUDE_DIRECTORIES
        "${REPO}/build/us/mod/mar" "${REPO}/src/ric")
    # LTO merges the mod's generated static arrays (mod_dub_text.h) with the
    # other translation units and hits a section-type conflict; the second
    # Ric copy is a leaf module, so compile it without LTO.
    set_property(SOURCE ${src} APPEND PROPERTY COMPILE_OPTIONS -fno-lto)
endforeach()
endif()

# The pause menu's drawing pulls in game.h -> mod_dub_text.h, whose generated
# static arrays collide with SEL's under LTO ("g_ModFixedTextBytes causes a
# section type conflict with SEL_g_ModJpSpill in section '.rodata'") - the same
# class of conflict that keeps the Saturn Maria out of LTO. The menu is a leaf
# module, so compile it without LTO. lba_char_sd.c includes the mod's CD
# headers through dra.h, so it is in the same boat.
set_property(SOURCE
    "${UPSTREAM_DIR}/mods/sotn-ultimate/src/pause_menu/charmenu.c"
    "${UPSTREAM_DIR}/mods/sotn-ultimate/src/pause_menu/sysopt.c"
    "source/lba_char_sd.c"
    APPEND PROPERTY COMPILE_OPTIONS -fno-lto)

# Same generated arrays, same conflict, and not just the menu's own TU: DRA's
# menu.c includes mod_dub_text.h too, and whether LTO merges its copy with
# SEL's depends on the (random) partition - so the link fails intermittently:
#   'g_ModFixedTextBytes' causes a section type conflict with
#   'SEL_g_ModJpSpill' in section '.rodata'
# Exclude menu.c from LTO to make it deterministic. src/dra/menu.c is the pause
# menu; no measurable effect on gameplay frames.
set_property(SOURCE "${UPSTREAM_DIR}/src/dra/menu.c"
    APPEND PROPERTY COMPILE_OPTIONS -fno-lto)

# The other half of that conflict: src/st/sel/cutscene.c defines
# g_ModJpSpill (a *non-const* u8 array in __attribute__((section(".rodata")))
# from mod_psp_script.h) while src/st/sel/2C048.c's copy of mod_dub_text.h is
# `static const` in .rodata; the two collide when LTO merges their sections,
# and the duplicate-symbol renames (g_ModJpSpill -> SEL_g_ModJpSpill) keep both
# alive. Excluding the SEL module from LTO removes the merge. SEL is the title
# and menus - not a gameplay frame.
set_property(SOURCE ${GAME_SOURCE_FILES_STAGE_SEL}
    APPEND PROPERTY COMPILE_OPTIONS -fno-lto)

# lba_char_sd.c's four CdFile descriptors have to stay adjacent and in order:
# the mod's ModCharSdLocs() walks them as an array (see the file).
set_property(SOURCE "source/lba_char_sd.c"
    APPEND PROPERTY COMPILE_OPTIONS -fno-toplevel-reorder)

# Linked stage modules (see SOTN3DS_LINKED_STAGES above): each is compiled
# with its own symbol-renaming definitions, so only the listed ones are built.
foreach(stage ${SOTN3DS_LINKED_STAGES})
    target_sources(sotn3ds-game PRIVATE ${GAME_SOURCE_FILES_STAGE_${stage}})
endforeach()

foreach(boss ${SOTN3DS_LINKED_BOSSES})
    target_sources(sotn3ds-game PRIVATE ${GAME_SOURCE_FILES_BOSS_${boss}})
endforeach()

# Alucard's familiars (servant overlays tt_000..tt_004: Bat, Ghost, Faerie,
# Demon, Sword). The PC target loads them as separate overlays via
# Psyz_ModuleOpen from HandleServantPrg; on 3DS they are statically linked and
# registered in 3ds_module.c. Each module defines overlapping helper names
# (ServantInit/UpdateServantDefault/shared data), so prefix them per module.
set(SOTN3DS_SERVANT_RENAMES
    ServantInit
    UpdateServantDefault
    DestroyServantEntity
    ExecuteAbilityInitialize
    UpdateServantAdditionalInit
    UpdateServantSfxPassthrough
    g_ServantClut
    g_ServantSpriteParts
    D_801700C8 D_801700E4 D_80170100 D_8017011C D_80170138 D_80170154
    D_80170170 D_8017018C D_801701A8 D_801701C4 D_801701E0 D_801701FC
    D_80170218 D_80170234 D_80170250 D_8017026C D_80170288 D_801702A4
    D_801702C0 D_801702DC D_801702F8 D_80170314 D_80170330 D_8017034C
    D_80170368 D_80170384 D_801703A0 D_801703BC D_801703D8 D_801703F4
    D_80170410 D_8017042C
    # common helper functions defined in included headers
    AccumulateTowardZero CalculateAngleToEntity CalculateDistance
    CheckAllEntitiesValid CheckEntityValid CreateEventEntity
    IsMovementAllowed ProcessEvent ProcessSfxState SearchForEntityInRange
    ServantUnk0 ServantUpdateAnim StepAngleTowards
    CheckForValidAbility CreateEventEntity_Local DestroyEntityPassthrough
    SelectAnimationFrame UpdateEntitySetRoomSpecialState UpdateEventAttack
    UpdateServantBasicAttack UpdateServantOfferHint UpdateServantPressSwitch
    UpdateServantSpecialAttack UpdateServantUseAntivenom
    UpdateServantUseElementalResist UpdateServantUseHammer
    UpdateServantUseLifeApple UpdateServantUsePotion UpdateServantUseUncurse
    UpdateSubEntityUseItem UpdateSubEntityUseLifeApple UpdateSubEntityWings
    UpdateSubentitySwitch UpdateServantSitOnShoulder
    g_SfxEventRandomizer g_SfxRandomizerHammerResist
    D_us_80172600 D_us_80172608 D_us_80172610 D_us_80172618 D_us_8017262C
    D_us_80172640 D_us_80172654 D_us_80172660 D_us_801729A0
)
function(sotn3ds_add_servant id)
    set(srcs ${ARGN})
    set(defs
        "Psyz_ModuleStart=TT_${id}_ModuleStart"
        "Psyz_ModuleStop=TT_${id}_ModuleStop")
    foreach(sym ${SOTN3DS_SERVANT_RENAMES})
        list(APPEND defs "${sym}=TT${id}_${sym}")
    endforeach()
    foreach(src ${srcs})
        target_sources(sotn3ds-game PRIVATE "${UPSTREAM_DIR}/${src}")
        set_property(SOURCE "${UPSTREAM_DIR}/${src}" APPEND PROPERTY COMPILE_DEFINITIONS ${defs})
    endforeach()
endfunction()

sotn3ds_add_servant(000
    src/servant/tt_000/init.c
    src/servant/tt_000/bat.c
    src/servant/tt_000/servant_clutdata.c
    src/servant/tt_000/servant_spriteparts.c
    src/pc/servants/servant_000.c
)
sotn3ds_add_servant(001
    src/servant/tt_001/init.c
    src/servant/tt_001/ghost.c
    src/servant/tt_001/servant_clutdata.c
    src/servant/tt_001/servant_spriteparts.c
    src/pc/servants/servant_001.c
)
sotn3ds_add_servant(002
    src/servant/tt_002/init.c
    src/servant/tt_002/faerie.c
    src/servant/tt_002/faerie_spriteparts.c
    src/pc/servants/servant_002.c
)
sotn3ds_add_servant(003
    src/servant/tt_003/init.c
    src/servant/tt_003/demon.c
    src/servant/tt_003/demon_spriteparts.c
    src/pc/servants/servant_003.c
)
sotn3ds_add_servant(004
    src/servant/tt_004/init.c
    src/servant/tt_004/servant_clutdata.c
    src/servant/tt_004/servant_common.c
    src/servant/tt_004/sword.c
    src/pc/servants/servant_004.c
)
sotn3ds_add_servant(005
    src/servant/tt_005/init.c
    src/servant/tt_005/sprite.c
    src/servant/tt_005/sprite_clutdata.c
    src/servant/tt_005/sprite_spriteparts.c
    src/pc/servants/servant_005.c
)
sotn3ds_add_servant(006
    src/servant/tt_006/init.c
    src/servant/tt_006/nosedevil.c
    src/servant/tt_006/nosedevil_spriteparts.c
    src/servant/tt_006/servant_clutdata.c
    src/pc/servants/servant_006.c
)

target_include_directories(sotn3ds-game PRIVATE
    "${UPSTREAM_DIR}/include"
    "${UPSTREAM_DIR}/src/dra"
    "${UPSTREAM_DIR}/src/pc"
    "${UPSTREAM_DIR}/src/st"
    "${UPSTREAM_DIR}/src/maria"
    "${UPSTREAM_DIR}/src/weapon"
    # generated mar2_items.h (PSP Maria's drop frames, see maria_psp_glue.c)
    "${UPSTREAM_DIR}/mods/sotn-ultimate/src/characters/maria_psp"
    # the mod's CD glue headers: cd_mod_char_sd.h (ModCharSdLocs, see
    # source/lba_char_sd.c) and cd_mod_files.h (the disc layout it needs)
    "${UPSTREAM_DIR}/mods/sotn-ultimate/src/disc"
    "${UPSTREAM_DIR}/mods/sotn-ultimate/include"
    "${UPSTREAM_DIR}/mods/sotn-ultimate/include/mod"
    "${UPSTREAM_DIR}/mods/sotn-ultimate/src"
    "${UPSTREAM_DIR}/build/us/mod/resident"
    "${UPSTREAM_DIR}/tools/psyz/psyz/include"
    "${UPSTREAM_DIR}/tools/psyz/psyz/src"
    "${UPSTREAM_DIR}/tools/psyz/psyz/src/platform/3ds"
    "${CMAKE_CURRENT_SOURCE_DIR}/source"
)

target_compile_definitions(psyz PRIVATE PSYZ_LOG_LEVEL=LOG_LEVEL_W SOTN3DS)
target_compile_options(psyz PRIVATE -O3 -flto -g0)
target_include_directories(psyz PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/source")
if(SOTN3DS_TRACE_PRIMS)
    target_compile_definitions(psyz PRIVATE SOTN3DS_TRACE_PRIMS)
    target_compile_definitions(sotn3ds-game PRIVATE SOTN3DS_TRACE_PRIMS)
endif()

target_compile_definitions(sotn3ds-game PRIVATE
    _USE_MATH_DEFINES
    PSYZ_LOG_LEVEL=LOG_LEVEL_W
    VERSION_PC
    PLATFORM_PSYZ
    PERMUTER
    NON_MATCHING
    HARD_LINK
    _internal_version_us
    __psyz
    SOTN3DS
    SOTN3DS_STATIC_MODULES
    SOTN_DATA_DIR="disks/us"
)

target_compile_options(sotn3ds-game PRIVATE
    -O3 -flto -g0 -std=gnu17 -funsigned-char -w
    -ffunction-sections -fdata-sections
    # GCC 16 promotes several C99/C23 diagnostics to errors. The PC target
    # explicitly silences them; mirror that list for the decompiled sources.
    -Wno-implicit-function-declaration
    -Wno-incompatible-pointer-types
    -Wno-int-conversion
    -Wno-return-mismatch
    -Wno-return-type
    -Wno-builtin-declaration-mismatch
    -Wno-discarded-qualifiers
    -Wno-missing-braces
    -Wno-unused-parameter
    -Wno-unused-function
    -Wno-unused-variable
    -Wno-unused-but-set-variable
    -Wno-stringop-overflow
    -Wno-stringop-overread
    -Wno-switch-outside-range
    -Wno-switch-unreachable
    -Wno-pointer-compare
    -Wno-pointer-to-int-cast
    -Wno-int-to-pointer-cast
    -Wno-div-by-zero
    -Wno-overflow
    -Wno-shift-count-negative
    -Wno-shift-count-overflow
)
target_link_libraries(sotn3ds-game PRIVATE psyz)
target_link_options(sotn3ds-game PRIVATE -Wl,--gc-sections -flto)

# Rename every colliding stage global per stage. The wrappers also need their
# module entry points renamed so one static registry can call both.
foreach(stage ${SOTN3DS_LINKED_STAGES})
    string(TOLOWER "${stage}" stage_dir)
    foreach(src ${GAME_SOURCE_FILES_STAGE_${stage}})
        set(defs "")
        foreach(sym ${STAGE_DUP_SYMS})
            list(APPEND defs "${sym}=${stage}_${sym}")
        endforeach()
        list(APPEND defs
            "Psyz_ModuleStart=${stage}_ModuleStart"
            "Psyz_ModuleStop=${stage}_ModuleStop")
        set_property(SOURCE ${src} APPEND PROPERTY COMPILE_DEFINITIONS ${defs})
        # `#include <gen/...>` in the stage sources resolves against its own
        # stage directory (per-source, so stages cannot cross-wire headers).
        # Mod-only stages live outside src/st (see SOTN3DS_STAGE_SRC_<NAME>)
        if(DEFINED SOTN3DS_STAGE_SRC_${stage})
            set(stage_src_dir "${SOTN3DS_STAGE_SRC_${stage}}")
        else()
            set(stage_src_dir "${REPO}/src/st/${stage_dir}")
        endif()
        set_property(SOURCE ${src} APPEND PROPERTY INCLUDE_DIRECTORIES
            "${stage_src_dir}")
        # Mod stages share vanilla headers that resolve paths like
        # "../pad2_anim_debug.h" against a child of src/st, so give them one
        # (the reparenting is what makes those includes resolve).
        if(DEFINED SOTN3DS_STAGE_SRC_${stage})
            set_property(SOURCE ${src} APPEND PROPERTY INCLUDE_DIRECTORIES
                "${REPO}/src/st/st0")
        endif()
    endforeach()
endforeach()

# Boss overlays use the same per-module renaming/registry mechanism; their
# sources live under src/boss/<name> rather than src/st/<name>.
foreach(stage ${SOTN3DS_LINKED_BOSSES})
    string(TOLOWER "${stage}" stage_dir)
    foreach(src ${GAME_SOURCE_FILES_BOSS_${stage}})
        set(defs "")
        foreach(sym ${STAGE_DUP_SYMS})
            list(APPEND defs "${sym}=${stage}_${sym}")
        endforeach()
        list(APPEND defs
            "Psyz_ModuleStart=${stage}_ModuleStart"
            "Psyz_ModuleStop=${stage}_ModuleStop")
        set_property(SOURCE ${src} APPEND PROPERTY COMPILE_DEFINITIONS ${defs})
        if(DEFINED SOTN3DS_STAGE_SRC_${stage})
            set(stage_src_dir "${SOTN3DS_STAGE_SRC_${stage}}")
        else()
            set(stage_src_dir "${REPO}/src/boss/${stage_dir}")
        endif()
        set_property(SOURCE ${src} APPEND PROPERTY INCLUDE_DIRECTORIES
            "${stage_src_dir}")
    endforeach()
endforeach()

option(SOTN3DS_NO_DRAW "Diagnostic: skip the whole frame's graphics" OFF)

if(SOTN3DS_GPU)
    target_sources(sotn3ds-game PRIVATE source/c3d_rasterizer.c)
    if(SOTN3DS_NO_DRAW)
        target_compile_definitions(sotn3ds-game PRIVATE SOTN3DS_NO_DRAW)
    endif()
    target_compile_definitions(sotn3ds-game PRIVATE SOTN3DS_GPU)
    # Playable Maria (the mod offers Saturn and PSP variants in the character
    # select; the player overlay is statically linked like Ric's)
    target_compile_definitions(sotn3ds-game PRIVATE USE_PLAYER_MARIA=1)
    # src/maria's PSP voice ids 0x8E6..0x8F5 need MarPlaySfx() (in
    # source/maria_psp_glue.c) - without it MARIA_PLAY_SFX calls PlaySfx()
    # with ids the PS1 sound table does not have, so her voices are silent.
    target_compile_definitions(sotn3ds-game PRIVATE MARIA_SFX_MOD=1)
    if(SOTN3DS_GPU_PERF)
        target_compile_definitions(sotn3ds-game PRIVATE SOTN3DS_GPU_PERF)
    endif()
    if(SOTN3DS_GPU_NO_DIRTY)
        target_compile_definitions(sotn3ds-game PRIVATE SOTN3DS_GPU_NO_DIRTY)
    endif()
    target_link_libraries(sotn3ds-game PRIVATE citro2d citro3d)
else()
    target_sources(sotn3ds-game PRIVATE source/sw_perf_stubs.c)
endif()

if(EXISTS "${SOTN3DS_ICON}")
    ctr_create_3dsx(sotn3ds-game SMDH "${CMAKE_CURRENT_BINARY_DIR}/SOTN3DS.smdh")
else()
    ctr_create_3dsx(sotn3ds-game)
endif()

# ---------------------------------------------------------------------------
# citro3d bring-up target (not the game)
# ---------------------------------------------------------------------------
add_executable(sotn3ds-citro3d-test
    source/citro3d_test.c
)
target_link_libraries(sotn3ds-citro3d-test PRIVATE citro2d citro3d)
target_compile_options(sotn3ds-citro3d-test PRIVATE -O2 -g -std=gnu17)
ctr_create_3dsx(sotn3ds-citro3d-test)

add_executable(sotn3ds-c3d-quad-test
    source/c3d_quad_test.c
)
target_link_libraries(sotn3ds-c3d-quad-test PRIVATE citro2d citro3d)
target_compile_options(sotn3ds-c3d-quad-test PRIVATE -O2 -g -std=gnu17)
ctr_create_3dsx(sotn3ds-c3d-quad-test)

add_executable(sotn3ds-c3d-stress-test
    source/c3d_stress_test.c
)
target_link_libraries(sotn3ds-c3d-stress-test PRIVATE citro2d citro3d)
target_compile_options(sotn3ds-c3d-stress-test PRIVATE -O2 -g -std=gnu17)
ctr_create_3dsx(sotn3ds-c3d-stress-test)

add_executable(sotn3ds-c3d-vram-test
    source/c3d_vram_test.c
)
target_link_libraries(sotn3ds-c3d-vram-test PRIVATE citro2d citro3d)
target_compile_options(sotn3ds-c3d-vram-test PRIVATE -O2 -g -std=gnu17)
ctr_create_3dsx(sotn3ds-c3d-vram-test)

add_executable(sotn3ds-c3d-checker-test
    source/c3d_checker_test.c
)
target_link_libraries(sotn3ds-c3d-checker-test PRIVATE citro2d citro3d)
target_compile_options(sotn3ds-c3d-checker-test PRIVATE -O2 -g -std=gnu17)
ctr_create_3dsx(sotn3ds-c3d-checker-test)

add_executable(sotn3ds-c3d-compare-test
    source/c3d_compare_test.c
)
target_link_libraries(sotn3ds-c3d-compare-test PRIVATE citro2d citro3d)
target_compile_options(sotn3ds-c3d-compare-test PRIVATE -O2 -g -std=gnu17)
ctr_create_3dsx(sotn3ds-c3d-compare-test)

add_executable(sotn3ds-c2d-compare-test
    source/c2d_compare_test.c
)
target_link_libraries(sotn3ds-c2d-compare-test PRIVATE citro2d citro3d)
target_compile_options(sotn3ds-c2d-compare-test PRIVATE -O2 -g -std=gnu17)
ctr_create_3dsx(sotn3ds-c2d-compare-test)

add_executable(sotn3ds-c3d-vram-upload-test
    source/c3d_vram_upload_test.c
)
target_link_libraries(sotn3ds-c3d-vram-upload-test PRIVATE citro2d citro3d)
target_compile_options(sotn3ds-c3d-vram-upload-test PRIVATE -O2 -g -std=gnu17)
target_include_directories(sotn3ds-c3d-vram-upload-test PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/source")
ctr_create_3dsx(sotn3ds-c3d-vram-upload-test)
