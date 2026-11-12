#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Run inside the sotn-build-tools container with /sotn = build/upstream.
# Host orchestration lives in tools/ultimate_pipeline.sh.
set -euo pipefail
cd /sotn

if [ -e .venv ] && [ ! -L .venv ]; then
    mv .venv .venv-host
fi
ln -sfn /opt/sotn-venv .venv
export PATH=/opt/sotn-venv/bin:/opt/node22/bin:$PATH
export NODE=${NODE:-/opt/node22/bin/node}
export CARGO_HOME=/sotn/build/mod-work/cargo
mkdir -p bin build/mod-work/builder

# ---------------------------------------------------------------------------
# Native satxa (Saturn PCM -> PS1 XA / VAG)
# ---------------------------------------------------------------------------
if [ ! -x bin/satxa ]; then
    echo "== building bin/satxa"
    gcc -O2 -o bin/satxa mods/sotn-ultimate/tools/satxa.c -lm
fi

# ---------------------------------------------------------------------------
# WebAssembly audio core (emsdk 4.0.10 + FFmpeg 7.1.1)
# ---------------------------------------------------------------------------
AUDIO_CORE=build/mod-work/builder/audio/audio_core.js
if [ ! -f "$AUDIO_CORE" ]; then
    echo "== building the Wasm audio core (first run; emsdk + FFmpeg)"
    EMSDK=build/mod-work/builder/emsdk
    FFMPEG=build/mod-work/builder/ffmpeg
    if [ ! -d "$EMSDK" ]; then
        git clone --depth 1 https://github.com/emscripten-core/emsdk.git "$EMSDK"
    fi
    (
        cd "$EMSDK"
        ./emsdk install 4.0.10
        ./emsdk activate 4.0.10
    )
    if [ ! -d "$FFMPEG" ]; then
        curl -fsSL https://ffmpeg.org/releases/ffmpeg-7.1.1.tar.xz -o /tmp/ffmpeg.tar.xz
        tar -xJf /tmp/ffmpeg.tar.xz -C build/mod-work/builder
        mv build/mod-work/builder/ffmpeg-7.1.1 "$FFMPEG"
    fi
    bash mods/sotn-ultimate/tools/builder/native/build.sh
fi

# ---------------------------------------------------------------------------
# 1. Vanilla PS1 build: the retail maps the mod generators read.
# ---------------------------------------------------------------------------
echo "== vanilla PS1 build (NO_MOD_ULTIMATE)"
NO_MOD_ULTIMATE=1 SKIP_CHECK=1 ./sotn.sh build us

# ---------------------------------------------------------------------------
# 2. Saturn assets: Maria's sprite packages (src/saturn/zero/gen/stgspr*.h).
# ---------------------------------------------------------------------------
echo "== Saturn assets"
make extract_assets VERSION=saturn
make build_assets VERSION=saturn

# ---------------------------------------------------------------------------
# 3. The Ultimate disc (runs every mod generator, builds the overlays, checks
#    the disc layout and copies build/sotn_ultimate.bin).
# ---------------------------------------------------------------------------
echo "== Ultimate disc"
bash mods/sotn-ultimate/tools/build_disc.sh

echo
echo "== done"
md5sum build/sotn_ultimate.bin
