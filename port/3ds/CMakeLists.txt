# SPDX-License-Identifier: AGPL-3.0-or-later
cmake_minimum_required(VERSION 3.13)
project(sotn3ds C)

include(${DEVKITPRO}/cmake/3DS.cmake)

set(UPSTREAM_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../.." CACHE PATH "bootstrapped sotn-ultimate tree")
set(SOTN3DS ON CACHE BOOL "" FORCE)

add_subdirectory("${UPSTREAM_DIR}/tools/psyz/psyz" psyz)

add_executable(sotn3ds-test
    source/main.c
)

target_include_directories(sotn3ds-test PRIVATE
    "${UPSTREAM_DIR}/tools/psyz/psyz/include"
    "${UPSTREAM_DIR}/tools/psyz/psyz/src/platform/3ds"
)
target_link_libraries(sotn3ds-test PRIVATE psyz)
target_compile_options(sotn3ds-test PRIVATE -O2 -g)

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
