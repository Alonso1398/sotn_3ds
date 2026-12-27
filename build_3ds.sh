#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Build the 3DS output files (3DSX, SMDH, optional CIA) in one command.
#
#   ./build_3ds.sh                 # GPU game 3DSX + SMDH (no CIA by default)
#   ./build_3ds.sh --test          # build the bring-up test harness instead
#   ./build_3ds.sh --cia           # also build the optional CIA (needs tools)
#   ./build_3ds.sh --no-cia        # explicit 3DSX + SMDH only (default)
#   ./build_3ds.sh clean           # remove build outputs and dist/
#   ./build_3ds.sh -j8             # parallel jobs
#
# Requires devkitPro (devkitARM + libctru + 3ds-tools). The C3D GPU renderer is
# the default. makerom and bannertool are only needed for the optional .cia.
set -euo pipefail

ROOT=$(cd "$(dirname "$0")" && pwd)
UP=${UPSTREAM_DIR:-"$ROOT/build/upstream"}
DEVKITPRO=${DEVKITPRO:-/opt/devkitpro}
DEVKITARM=${DEVKITARM:-"$DEVKITPRO/devkitARM"}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 4)}
DIST="$ROOT/dist"
BUILD="$UP/build/3ds-release"
TARGET=${TARGET:-sotn3ds-game}
VERSION=${VERSION:-0.0.1}
APP_NAME=${APP_NAME:-SOTN3DS}
CIA_MODE=no
DO_CLEAN=0

usage() {
    sed -n '3,12p' "$0" | sed 's/^# \{0,1\}//'
}

while [ $# -gt 0 ]; do
    case "$1" in
        clean) DO_CLEAN=1 ;;
        --cia) CIA_MODE=yes ;;
        --no-cia) CIA_MODE=no ;;
        -j|--jobs) JOBS=$2; shift ;;
        -j*) JOBS=${1#-j} ;;
        --target) TARGET=$2; shift ;;
        --test) TARGET=sotn3ds-test ;;
        --version) VERSION=$2; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "unknown argument: $1" >&2; usage; exit 2 ;;
    esac
    shift
done

die() { echo "error: $*" >&2; exit 1; }

if [ "$DO_CLEAN" = 1 ]; then
    rm -rf "$BUILD" "$DIST"
    echo "cleaned $BUILD and $DIST"
    exit 0
fi

[ -d "$DEVKITPRO" ] || die "devkitPro not found at $DEVKITPRO (set DEVKITPRO)"
[ -x "$DEVKITARM/bin/arm-none-eabi-gcc" ] || die "devkitARM not found at $DEVKITARM"
[ -f "$DEVKITPRO/cmake/3DS.cmake" ] || die "devkitPro CMake platform not found"

if [ ! -f "$UP/CMakeLists.txt" ]; then
    echo "== bootstrapping $UP (first run)"
    python3 "$ROOT/tools/bootstrap.py"
fi

# Apply the PsyZ backend if this checkout predates it.
if [ ! -f "$UP/tools/psyz/psyz/src/platform/3ds/3ds_gpu.c" ]; then
    (cd "$UP/tools/psyz" && git apply "$ROOT/patches/psyz/0001-3ds-platform.patch")
fi

# Keep the port sources and Home Menu assets in sync.
mkdir -p "$UP/port/3ds"
cp -a "$ROOT/port/3ds/." "$UP/port/3ds/"

echo "== configuring $TARGET"
cmake -B "$BUILD" -S "$UP/port/3ds" \
    -DCMAKE_TOOLCHAIN_FILE="$DEVKITPRO/cmake/3DS.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DSOTN3DS_GPU=ON \
    -DSOTN3DS_MARIA_SAT=ON

echo "== building"
cmake --build "$BUILD" --parallel "$JOBS"

ELF="$BUILD/$TARGET.elf"
THREEDSX="$BUILD/$TARGET.3dsx"
SMDH="$BUILD/$APP_NAME.smdh"
[ -f "$THREEDSX" ] || die "expected $THREEDSX (check TARGET)"

mkdir -p "$DIST"
cp "$THREEDSX" "$DIST/$APP_NAME.3dsx"
if [ -f "$SMDH" ]; then
    cp "$SMDH" "$DIST/$APP_NAME.smdh"
else
    SMDH=$(find "$BUILD" -maxdepth 1 -name '*.smdh' | head -1 || true)
    [ -n "$SMDH" ] && cp "$SMDH" "$DIST/$APP_NAME.smdh"
fi

echo
echo "output:"
ls -lh "$DIST"

# ---------------------------------------------------------------------------
# Optional CIA. The RSF/icon/banner live in port/3ds/cia and assets/.
# ---------------------------------------------------------------------------
find_tool() {
    local name=$1
    local envvar=$2
    local value=${!envvar:-}
    if [ -n "$value" ]; then
        echo "$value"; return
    fi
    for candidate in \
        "$ROOT/build/tools/$name" \
        "$ROOT/build/tools/$name.exe" \
        "$ROOT/build/tools/linux-x86_64/$name" \
        "$ROOT/build/tools/linux-i686/$name" \
        "$ROOT/build/tools/windows-x86_64/$name.exe" \
        "$ROOT/build/tools/macos/$name" \
        "$DEVKITPRO/tools/bin/$name" \
        "$DEVKITPRO/tools/bin/$name.exe"; do
        [ -x "$candidate" ] && { echo "$candidate"; return; }
    done
    command -v "$name" 2>/dev/null || true
}

MAKEROM=$(find_tool makerom MAKEROM)
BANNERTOOL=$(find_tool bannertool BANNERTOOL)

if [ "$CIA_MODE" = no ]; then
    echo "CIA: skipped (default; pass --cia to build the optional CIA)"
    exit 0
fi
if [ -z "$MAKEROM" ] || [ -z "$BANNERTOOL" ]; then
    if [ "$CIA_MODE" = yes ]; then
        die "makerom/bannertool not found (set MAKEROM/BANNERTOOL or put them in PATH)"
    fi
    echo "CIA: skipped (makerom/bannertool not found; put them in PATH or build/tools)"
    exit 0
fi

ASSETS="$UP/port/3ds/assets"
CIA_DIR="$UP/port/3ds/cia"
BANNER="$BUILD/banner.bnr"
ICON="$SMDH"
[ -f "$ASSETS/banner.png" ] && [ -f "$ASSETS/banner.wav" ] || die "missing banner assets in $ASSETS"
[ -f "$CIA_DIR/app.rsf" ] || die "missing $CIA_DIR/app.rsf"

echo "== building banner"
"$BANNERTOOL" makebanner -i "$ASSETS/banner.png" -a "$ASSETS/banner.wav" -o "$BANNER"

echo "== building CIA"
"$MAKEROM" -f cia -o "$DIST/$APP_NAME.cia" -target t -exefslogo \
    -rsf "$CIA_DIR/app.rsf" -elf "$ELF" \
    -banner "$BANNER" -icon "$ICON" \
    -ver "$(VER_MAJOR=$(echo "$VERSION" | cut -d. -f1); \
            VER_MINOR=$(echo "$VERSION" | cut -d. -f2); \
            VER_MICRO=$(echo "$VERSION" | cut -d. -f3); \
            echo $(( (VER_MAJOR << 10) | (VER_MINOR << 4) | VER_MICRO )))"

echo
echo "output:"
ls -lh "$DIST"
echo
echo "Install: sdmc:/cias/$APP_NAME.cia with FBI, or sdmc:/3ds/$APP_NAME.3dsx"
echo "Game data: sdmc:/3ds/sotn/disks/us + game.bin/game.cue (builder)"

# GPU bring-up target (optional; not the game)
if [ -f "$BUILD/sotn3ds-citro3d-test.3dsx" ]; then
    cp "$BUILD/sotn3ds-citro3d-test.3dsx" "$ROOT/dist/SOTN3DSCitro3D.3dsx"
    echo "GPU test: dist/SOTN3DSCitro3D.3dsx"
fi
