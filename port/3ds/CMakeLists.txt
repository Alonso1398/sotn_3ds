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

ctr_create_3dsx(sotn3ds-test)
