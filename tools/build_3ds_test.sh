#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Build the first 3DS bring-up target: libctru + PsyZ + software rasterizer.
#
#   bash tools/build_3ds_test.sh
#
# Requires devkitPro (devkitARM, libctru, 3ds-tools) and a bootstrapped tree.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
UP=${UPSTREAM_DIR:-"$ROOT/build/upstream"}
DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 4)}

die() { echo "error: $*" >&2; exit 1; }

[ -f "$UP/CMakeLists.txt" ] || die "run python tools/bootstrap.py first"
[ -x "$DEVKITPRO/devkitARM/bin/arm-none-eabi-gcc" ] || die "devkitARM not found at $DEVKITPRO"
[ -f "$DEVKITPRO/cmake/3DS.cmake" ] || die "devkitPro CMake platform not found"

# Apply the PsyZ 3DS backend if the current tree predates it.
if [ ! -f "$UP/tools/psyz/psyz/src/platform/3ds/3ds_gpu.c" ]; then
    echo "== applying patches/psyz/0001-3ds-platform.patch"
    (cd "$UP/tools/psyz" && git apply "$ROOT/patches/psyz/0001-3ds-platform.patch")
fi

# Keep the port sources in sync with the bootstrapped tree.
mkdir -p "$UP/port/3ds"
cp -a "$ROOT/port/3ds/." "$UP/port/3ds/"

BUILD="$UP/build/3ds-test"
cmake -B "$BUILD" -S "$UP/port/3ds" \
    -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake" \
    -DCMAKE_BUILD_TYPE=Release
cmake --build "$BUILD" --parallel "$JOBS"

echo
echo "3DSX: $BUILD/sotn3ds-test.3dsx"
echo "Copy it to sdmc:/3ds/ and launch it from the Homebrew Launcher."
