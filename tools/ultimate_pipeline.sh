#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Reproduce the full SOTN Ultimate build and the modded PC target.
#
#   python tools/bootstrap.py                 # once
#   bash tools/ultimate_pipeline.sh           # this script
#
# It uses Docker for the MIPS toolchain and the mod's Python/Node/emsdk
# toolchain. The host only needs Docker, Python 3.11+, CMake, Ninja and a C
# compiler for the PC target.
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
UP=${UPSTREAM_DIR:-"$ROOT/build/upstream"}
JOBS=${JOBS:-$(nproc 2>/dev/null || echo 4)}
BASE_IMAGE=${BASE_IMAGE:-sotn-build:latest}
TOOLS_IMAGE=${TOOLS_IMAGE:-sotn-build-tools:latest}

PS1_BIN=${PS1_BIN:-"$ROOT/Castlevania - Symphony of the Night (USA) (Track 1).bin"}
SATURN_BIN=${SATURN_BIN:-"$ROOT/Akumajou Dracula X - Gekka no Yasoukyoku (Japan) (2M) (Track 1).bin"}
PSP_ISO=${PSP_ISO:-"$ROOT/psy-cvdp.iso"}
EXPECTED_MD5=${EXPECTED_MD5:-bff57a70f92e84b0812b57a85450c35c}

FORCE=0
BUILD_PC=1
RUN_PC=0
while [ $# -gt 0 ]; do
    case "$1" in
        --force) FORCE=1 ;;
        --no-pc) BUILD_PC=0 ;;
        --run) RUN_PC=1 ;;
        --ps1) PS1_BIN=$2; shift ;;
        --saturn) SATURN_BIN=$2; shift ;;
        --psp) PSP_ISO=$2; shift ;;
        -h|--help)
            sed -n '2,12p' "$0"
            exit 0
            ;;
        *) echo "unknown option: $1" >&2; exit 2 ;;
    esac
    shift
done

die() { echo "error: $*" >&2; exit 1; }

[ -f "$UP/CMakeLists.txt" ] || die "run python tools/bootstrap.py first"
[ -d "$UP/tools/psyz" ] || die "the PsyZ submodule is missing; run tools/bootstrap.py"

command -v docker >/dev/null || die "docker is required"
command -v python3 >/dev/null || die "python3 is required"

# ---------------------------------------------------------------------------
# Disc trees. Keep retail and Ultimate extractions separate; disks/us is a
# symlink to whichever one the current step needs.
# ---------------------------------------------------------------------------
mkdir -p "$UP/disks"

extract_track1() {
    local bin=$1 out=$2 label=$3
    if [ -d "$out" ] && [ -n "$(find "$out" -type f -print -quit)" ] && [ "$FORCE" = 0 ]; then
        echo "== $label already extracted: $out"
        return
    fi
    [ -f "$bin" ] || die "$label image not found: $bin"
    local force_arg=""
    [ "$FORCE" = 1 ] && force_arg="--force"
    echo "== extracting $label -> $out"
    # shellcheck disable=SC2086
    python3 "$ROOT/tools/extract_disc.py" --bin "$bin" --out "$out" $force_arg
}

# Move a real retail disks/us out of the way once.
if [ -d "$UP/disks/us" ] && [ ! -L "$UP/disks/us" ]; then
    if [ ! -d "$UP/disks/us-retail" ]; then
        mv "$UP/disks/us" "$UP/disks/us-retail"
    else
        rm -rf "$UP/disks/us"
    fi
fi

extract_track1 "$PS1_BIN" "$UP/disks/us-retail" "retail PS1"
extract_track1 "$SATURN_BIN" "$UP/disks/saturn" "Saturn"

if [ ! -f "$UP/disks/psp/PS.ELF" ] || [ "$FORCE" = 1 ]; then
    [ -f "$PSP_ISO" ] || die "PSP image not found: $PSP_ISO"
    echo "== extracting PSP res/ps -> disks/psp"
    (cd "$UP" && bash mods/sotn-ultimate/tools/extract_psp.sh "$PSP_ISO")
else
    echo "== PSP already extracted: $UP/disks/psp"
fi

# The generators and asset extraction read retail files through disks/us.
ln -sfn us-retail "$UP/disks/us"

# ---------------------------------------------------------------------------
# Container images.
# ---------------------------------------------------------------------------
if ! docker image inspect "$BASE_IMAGE" >/dev/null 2>&1; then
    echo "== building base image $BASE_IMAGE (MIPS toolchain; first run is slow)"
    docker build -t "$BASE_IMAGE" "$UP"
fi
if ! docker image inspect "$TOOLS_IMAGE" >/dev/null 2>&1; then
    echo "== building tools image $TOOLS_IMAGE (Node 22 + numpy)"
    docker build -f "$ROOT/tools/docker/Dockerfile.sotn3ds" -t "$TOOLS_IMAGE" "$ROOT"
fi

restore_venv() {
    if [ -L "$UP/.venv" ]; then rm -f "$UP/.venv"; fi
    if [ -d "$UP/.venv-host" ]; then mv "$UP/.venv-host" "$UP/.venv"; fi
}
trap restore_venv EXIT

# ---------------------------------------------------------------------------
# Build the disc inside the container.
# ---------------------------------------------------------------------------
echo "== running the Ultimate build in $TOOLS_IMAGE"
docker run --rm --entrypoint /bin/bash \
    -v "$UP:/sotn" \
    -v "$ROOT:/host" \
    "$TOOLS_IMAGE" /host/tools/ultimate_build_container.sh

restore_venv
trap - EXIT

# ---------------------------------------------------------------------------
# Verify the release disc.
# ---------------------------------------------------------------------------
DISC="$UP/build/sotn_ultimate.bin"
[ -f "$DISC" ] || die "the build did not produce $DISC"
MD5=$(md5sum "$DISC" | awk '{print $1}')
echo "== disc: $DISC"
echo "   MD5: $MD5"
if [ "$MD5" != "$EXPECTED_MD5" ]; then
    echo "warning: MD5 does not match the v1.5 release ($EXPECTED_MD5)" >&2
fi

# Extract the built disc for the PC runtime.
extract_track1 "$DISC" "$UP/disks/us-ultimate" "Ultimate PS1"

if [ "$BUILD_PC" = 1 ]; then
    echo "== building the modded PC target"
    cmake -B "$UP/build/pc-ultimate" -GNinja \
        -DCMAKE_BUILD_TYPE=RelWithDebInfo -DENABLE_ASAN=OFF
    cmake --build "$UP/build/pc-ultimate" --parallel "$JOBS"
    ln -sfn us-ultimate "$UP/disks/us"
    echo
    echo "PC target: $UP/build/pc-ultimate/sotn"
    echo "Run it from $UP with disks/us -> us-ultimate:"
    echo "  cd \"$UP\" && ./build/pc-ultimate/sotn --player alu"
fi

if [ "$RUN_PC" = 1 ]; then
    ln -sfn us-ultimate "$UP/disks/us"
    (cd "$UP" && "$UP/build/pc-ultimate/sotn" --player alu)
fi
