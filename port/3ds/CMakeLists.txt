# SPDX-License-Identifier: AGPL-3.0-or-later
cmake_minimum_required(VERSION 3.13)
project(sotn3ds C)

include(${DEVKITPRO}/cmake/3DS.cmake)

option(SOTN3DS_GPU "Build the C3D game renderer" OFF)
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

set(SOTN3DS_TITLE "SOTN 3DS")
set(SOTN3DS_DESCRIPTION "Castlevania: Symphony of the Night - native Ultimate port")
set(SOTN3DS_AUTHOR "SOTN3DS")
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

add_executable(sotn3ds-game
    source/game_main.c
    source/iso_3ds.c
    source/cdtrace.c
    ${GAME_SOURCE_FILES_WEAPONS}
    "${UPSTREAM_DIR}/tools/psyz/psyz/src/platform/3ds/3ds_module.c"
    ${GAME_SOURCE_FILES_PC}
    ${GAME_SOURCE_FILES_DRA}
    ${GAME_SOURCE_FILES_RIC}
    ${GAME_SOURCE_FILES_STAGE_SEL}
    ${GAME_SOURCE_FILES_STAGE_NZ0}
    ${GAME_SOURCE_FILES_STAGE_NO3}
    ${GAME_SOURCE_FILES_STAGE_NP3}
)

target_include_directories(sotn3ds-game PRIVATE
    "${UPSTREAM_DIR}/include"
    "${UPSTREAM_DIR}/src/dra"
    "${UPSTREAM_DIR}/src/pc"
    "${UPSTREAM_DIR}/src/pc/3rd"
    "${UPSTREAM_DIR}/src/st"
    "${UPSTREAM_DIR}/src/st/sel"
    "${UPSTREAM_DIR}/src/st/nz0"
    "${UPSTREAM_DIR}/src/st/no3"
    "${UPSTREAM_DIR}/src/weapon"
    "${UPSTREAM_DIR}/tools/psyz/psyz/include"
    "${UPSTREAM_DIR}/tools/psyz/psyz/src"
    "${UPSTREAM_DIR}/tools/psyz/psyz/src/platform/3ds"
    "${CMAKE_CURRENT_SOURCE_DIR}/source"
)

target_compile_definitions(psyz PRIVATE PSYZ_LOG_LEVEL=LOG_LEVEL_W)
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
    PERMUTER
    NON_MATCHING
    HARD_LINK
    _internal_version_us
    __psyz
    SOTN3DS
    SOTN3DS_STATIC_MODULES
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
foreach(src ${GAME_SOURCE_FILES_STAGE_SEL})
    set(defs "")
    foreach(sym ${STAGE_DUP_SYMS})
        list(APPEND defs "${sym}=SEL_${sym}")
    endforeach()
    list(APPEND defs
        "Psyz_ModuleStart=SEL_ModuleStart"
        "Psyz_ModuleStop=SEL_ModuleStop")
    set_property(SOURCE ${src} APPEND PROPERTY COMPILE_DEFINITIONS ${defs})
endforeach()

foreach(src ${GAME_SOURCE_FILES_STAGE_NZ0})
    set(defs "")
    foreach(sym ${STAGE_DUP_SYMS})
        list(APPEND defs "${sym}=NZ0_${sym}")
    endforeach()
    list(APPEND defs
        "Psyz_ModuleStart=NZ0_ModuleStart"
        "Psyz_ModuleStop=NZ0_ModuleStop")
    set_property(SOURCE ${src} APPEND PROPERTY COMPILE_DEFINITIONS ${defs})
endforeach()

foreach(src ${GAME_SOURCE_FILES_STAGE_NP3})
    set(defs "")
    foreach(sym ${STAGE_DUP_SYMS})
        list(APPEND defs "${sym}=NP3_${sym}")
    endforeach()
    list(APPEND defs
        "Psyz_ModuleStart=NP3_ModuleStart"
        "Psyz_ModuleStop=NP3_ModuleStop")
    set_property(SOURCE ${src} APPEND PROPERTY COMPILE_DEFINITIONS ${defs})
endforeach()

foreach(src ${GAME_SOURCE_FILES_STAGE_NO3})
    set(defs "")
    foreach(sym ${STAGE_DUP_SYMS})
        list(APPEND defs "${sym}=NO3_${sym}")
    endforeach()
    list(APPEND defs
        "Psyz_ModuleStart=NO3_ModuleStart"
        "Psyz_ModuleStop=NO3_ModuleStop")
    set_property(SOURCE ${src} APPEND PROPERTY COMPILE_DEFINITIONS ${defs})
endforeach()

if(SOTN3DS_GPU)
    target_sources(sotn3ds-game PRIVATE source/c3d_rasterizer.c)
    target_compile_definitions(sotn3ds-game PRIVATE SOTN3DS_GPU)
    if(SOTN3DS_GPU_PERF)
        target_compile_definitions(sotn3ds-game PRIVATE SOTN3DS_GPU_PERF)
    endif()
    if(SOTN3DS_GPU_NO_DIRTY)
        target_compile_definitions(sotn3ds-game PRIVATE SOTN3DS_GPU_NO_DIRTY)
    endif()
    target_link_libraries(sotn3ds-game PRIVATE citro2d citro3d)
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
