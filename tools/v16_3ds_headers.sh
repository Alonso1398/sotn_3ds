#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
# Generate the disc-derived headers needed by the v1.6 3DS target from a
# bootstrapped v1.6 tree, without running the PS1 disc build.
#
# Prerequisites (see docs/BUILDING.md):
#   - tools/bootstrap.py has prepared UPSTREAM_DIR (default build/upstream)
#     at the v1.6 pin, with the SOTN/PsyZ patches applied;
#   - disks/us is the retail US extraction, disks/saturn and disks/psp are
#     extracted (tools/ultimate_pipeline.sh steps);
#   - the mod's Python venv at $UP/.venv and a recent Node are available.
#
# It runs the host-only generators from build_disc.sh (through make
# extract_assets/build_assets and the mod generators), the Saturn/PSP asset
# extracts needed by the Maria code, and the stage asset generators. Tables
# that need the PS1 MIPS build (fullscreen patch tables, JP banner area table,
# DualShock rumble patterns) are stubbed only when absent; a full
# ultimate_pipeline.sh run supplies the real ones.
#
# Usage: bash tools/v16_3ds_headers.sh [UPSTREAM_DIR]
set -euo pipefail

ROOT=$(cd "$(dirname "$0")/.." && pwd)
UP=${1:-${UPSTREAM_DIR:-"$ROOT/build/upstream"}}
UP=$(cd "$UP" && pwd)
cd "$UP"

[ -f mods/sotn-ultimate/tools/build_disc.sh ] || {
    echo "error: $UP is not a bootstrapped sotn-ultimate tree" >&2
    exit 1
}
[ -x .venv/bin/python ] || {
    echo "error: $UP/.venv missing; run the mod toolchain setup (docs/BUILDING.md)" >&2
    exit 1
}
command -v go >/dev/null || { echo "error: go is required for ./sotn.sh" >&2; exit 1; }
command -v node >/dev/null || { echo "error: node is required for mod generators" >&2; exit 1; }
[ -e disks/us ] || { echo "error: $UP/disks/us (retail US extraction) is missing" >&2; exit 1; }
[ -d disks/saturn ] || { echo "error: $UP/disks/saturn is missing" >&2; exit 1; }
[ -d disks/psp ] || { echo "error: $UP/disks/psp is missing" >&2; exit 1; }

export NODE=$(command -v node)
if [ -z "${CARGO_HOME:-}" ] && [ -d "$UP/build/mod-work/cargo" ]; then
    export CARGO_HOME="$UP/build/mod-work/cargo"
fi
mkdir -p build/us bin build/mod-work
if [ ! -x bin/satxa ]; then
    gcc -O2 -o bin/satxa mods/sotn-ultimate/tools/satxa.c -lm
fi

# build_disc.sh writes this stub before generating anything.
[ -f mods/sotn-ultimate/include/mod_ptbr_build.h ] ||
    printf '// Written by mods/sotn-ultimate/tools/build_ptbr.py --header\n' \
        > mods/sotn-ultimate/include/mod_ptbr_build.h

echo "== retail US + Saturn assets"
make extract_assets >/dev/null
make build_assets >/dev/null
VERSION=saturn make extract_assets >/dev/null
VERSION=saturn make build_assets >/dev/null

echo "== mod generators (host-only subset of build_disc.sh)"
GEN=/tmp/sotn3ds-v16-gen-commands.sh
sed -n '/^python3 mods\/sotn-ultimate\/tools\/gen_mod_layouts.py$/,/^SKIP_CHECK=1 quiet .\/sotn.sh build us$/p' \
    mods/sotn-ultimate/tools/build_disc.sh | sed '$d' > "$GEN"
bash -e "$GEN"
rm -f "$GEN"

echo "== mod stages (GDN/PRS/RGDN/RPRS/SLB)"
for t in gdn prs rgdn rprs slb; do
    .venv/bin/python "mods/sotn-ultimate/tools/${t}_assets.py" >/dev/null
    ./sotn.sh build-assets "build/us/${t}_assets.us.yaml" >/dev/null
done

echo "== PSP Maria assets (src/maria/gen)"
mkdir -p build/us/mod/mar2
{
    echo "version: pspeu"; echo "files:"
    awk '/^  - target: disks\/psp\/PSPBIN\/maria.bin/{p=1}
         /^  - target:/ && !/maria.bin/{p=0} p' \
        mods/sotn-ultimate/tools/psp_us_assets.yaml
} > build/us/mod/mar2/assets.yaml
./sotn.sh extract-assets build/us/mod/mar2/assets.yaml >/dev/null
./sotn.sh build-assets build/us/mod/mar2/assets.yaml >/dev/null
for n in font_eu hud_sp hud_it hud_ge hud_fr; do
    [ -f "src/maria/gen/$n.h" ] || echo "0, // not on the US UMD; unused" > "src/maria/gen/$n.h"
done
.venv/bin/python mods/sotn-ultimate/tools/gen_mar2_items.py >/dev/null
.venv/bin/python mods/sotn-ultimate/tools/gen_mar_assets.py >/dev/null
$NODE --no-warnings mods/sotn-ultimate/tools/builder/node/mar_sounds.ts \
    build/us/MARIA_SD.BIN build/us/mod/mar/mar_sfx.h >/dev/null

echo "== remaining host-generated 3DS headers"
python3 mods/sotn-ultimate/tools/gen_credits.py >/dev/null
.venv/bin/python mods/sotn-ultimate/tools/gen_heart_maxed.py >/dev/null

mkdir -p build/us/mod/resident
if [ ! -f build/us/mod/resident/rumble_sfx.h ]; then
    cat > build/us/mod/resident/rumble_sfx.h <<'HDR'
// Minimal 3DS stub: no rumble hardware; tables remain silent/empty.
static const u8 g_RumbleSfxStage[256] = {0};
static const u16 g_RumbleSfxCtx[64] = {0};
static const u16 g_RumbleSfxKey[192] = {0};
static const u8 g_RumbleSfxPat[65536] = {0};
HDR
fi
[ -f build/us/mod/resident/fullscreen_patches.h ] ||
    printf '// 3DS: PS1 screen-patch table disabled (empty build-time table).\n' \
        > build/us/mod/resident/fullscreen_patches.h
[ -f build/us/mod/resident/fullscreen_stage_patches.h ] ||
    printf '// 3DS: PS1 full-screen area copies disabled.\n' \
        > build/us/mod/resident/fullscreen_stage_patches.h
for f in fullscreen_stages.h fullscreen_uncover.h fullscreen_hide.h fullscreen_diffs.h; do
    [ -f "build/us/mod/resident/$f" ] || : > "build/us/mod/resident/$f"
done
if [ ! -f build/us/mod/resident/jp_banners.h ]; then
    cat > build/us/mod/resident/jp_banners.h <<'HDR'
#define MOD_JPB_AREAS0 0x00000000u
#define MOD_JPB_AREAS1 0x00000000u
HDR
fi

echo "== BO4 pcdata (disc-derived sprite/animation tables)"
python3 "$ROOT/tools/pcdata/pcdata.py" --root "$UP" generate \
    "$ROOT/tools/pcdata/src/boss/bo4/d_pc_sprites.c.in" \
    "$UP/src/boss/bo4/d_pc_sprites.c"

echo "== BO2 pcdata (disc-derived animations, hitboxes, cutscene scripts)"
python3 "$ROOT/tools/pcdata/pcdata.py" --root "$UP" generate \
    "$ROOT/tools/pcdata/src/boss/bo2/d_pc_data.c.in" \
    "$UP/src/boss/bo2/d_pc_data.c"

echo "v1.6 3DS headers ready in $UP"
