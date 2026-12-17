#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Decode a Luma3DS exception dump (3DS crash_dump_*.dmp).
# Uses the LumaTeam parser (kept in a cache dir, cloned on first use):
#   https://github.com/LumaTeam/luma3ds_exception_dump_parser
set -euo pipefail
ROOT=$(cd "$(dirname "$0")/.." && pwd)
CACHE=${LUMA_PARSER_DIR:-"$HOME/.cache/sotn3ds/luma3ds_exception_dump_parser"}
if [ ! -f "$CACHE/luma3ds_exception_dump_parser/__main__.py" ]; then
    mkdir -p "$(dirname "$CACHE")"
    git clone --depth=1 https://github.com/LumaTeam/luma3ds_exception_dump_parser "$CACHE"
fi
DUMP=${1:?usage: $0 dumps/crash_dump_XXXX.dmp [more dumps...]}
shift
(cd "$CACHE" && PYTHONPATH="$CACHE" python3 -m luma3ds_exception_dump_parser "$@" "$(cd "$ROOT" && realpath "$DUMP" 2>/dev/null || echo "$DUMP")")
