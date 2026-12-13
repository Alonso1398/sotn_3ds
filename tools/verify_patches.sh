#!/usr/bin/env bash
# SPDX-License-Identifier: AGPL-3.0-or-later
#
# Verify that patches/sotn-ultimate/*.patch reproduce build/upstream exactly.
#
# The reference is the tag pinned in upstream.lock (not a tag hardcoded here,
# and not whatever the checkout happens to be on): the series must turn that
# export into the tree that is checked out in build/upstream.
#
#   1. export the pinned commit (git archive);
#   2. apply patches/sotn-ultimate/*.patch in numeric order with git apply
#      (the sorted order tools/bootstrap.py uses; no fuzz, no 3-way: a stale or
#      malformed patch fails here);
#   3. copy the port/ and builder/ overlays where tools/bootstrap.py puts them;
#   4. compare every source path of build/upstream with the result.
#
# The comparison covers exactly the files git tracks in build/upstream plus the
# untracked-but-not-ignored ones, which is the source set: build outputs,
# disks/, assets/, generated gen/ headers and the tools/psyz submodule (patched
# by patches/psyz/) are not part of it.
#
#   tools/verify_patches.sh              # verify against the upstream.lock pin
#   UPSTREAM_TREE=/path tools/verify_patches.sh
#   PIN_REF=<ref> tools/verify_patches.sh # export an explicit ref instead of
#                                        # the pin from upstream.lock
#   tools/verify_patches.sh --keep       # keep the scratch tree and print it
#
# Exit status: 0 and "PARITY OK", or 1 with the list of differences.

set -u

ROOT=$(cd "$(dirname "$0")/.." && pwd)
UPSTREAM=${UPSTREAM_TREE:-$ROOT/build/upstream}
PATCH_DIR="$ROOT/patches/sotn-ultimate"
OVERLAY_DIRS="port builder"
KEEP=0

for arg in "$@"; do
    case "$arg" in
        --keep) KEEP=1 ;;
        -h|--help)
            awk 'NR > 2 && /^#/ { sub(/^# ?/, ""); print; next } NR > 2 { exit }' "$0"
            exit 0 ;;
        *) echo "unknown argument: $arg" >&2; exit 2 ;;
    esac
done

fail() { echo "verify_patches: $*" >&2; exit 1; }

[ -d "$UPSTREAM/.git" ] || fail "no git checkout at $UPSTREAM (run tools/bootstrap.py)"
[ -d "$PATCH_DIR" ] || fail "no patch directory at $PATCH_DIR"

# The reference is the commit upstream.lock pins. PIN_REF stays available for
# ad-hoc comparisons (e.g. while re-freezing against a candidate pin); the
# default is exactly what tools/bootstrap.py checks out.
LOCK_TAG=$(awk '
    /^\[sotn_ultimate\]/ { inside = 1; next }
    /^\[/ { inside = 0 }
    inside && $1 == "version" { gsub(/[",]/, "", $3); print $3; exit }
' "$ROOT/upstream.lock" 2>/dev/null)
LOCK_SHA=$(awk '
    /^\[sotn_ultimate\]/ { inside = 1; next }
    /^\[/ { inside = 0 }
    inside && $1 == "commit" { gsub(/[",]/, "", $3); print $3; exit }
' "$ROOT/upstream.lock" 2>/dev/null)

if [ -n "${PIN_REF:-}" ]; then
    REF_IS_PIN=0
elif [ -n "$LOCK_SHA" ]; then
    PIN_REF=$LOCK_SHA
    REF_IS_PIN=1
else
    echo "note: upstream.lock has no [sotn_ultimate] commit; using the checkout"
    PIN_REF=$(git -C "$UPSTREAM" describe --tags --exact-match 2>/dev/null ||
              git -C "$UPSTREAM" rev-parse --short HEAD)
    REF_IS_PIN=0
fi
PIN_SHA=$(git -C "$UPSTREAM" rev-parse -q --verify "$PIN_REF^{commit}" 2>/dev/null) ||
    fail "cannot resolve $PIN_REF in $UPSTREAM (fetch the pin first)"

if [ "$REF_IS_PIN" = 1 ]; then
    HEAD_SHA=$(git -C "$UPSTREAM" rev-parse HEAD) ||
        fail "cannot read HEAD in $UPSTREAM"
    if [ "$HEAD_SHA" != "$PIN_SHA" ]; then
        fail "$UPSTREAM is at ${HEAD_SHA:0:12}, upstream.lock pins" \
             "${PIN_SHA:0:12}; run python tools/bootstrap.py --clean and" \
             "re-freeze the series before verifying"
    fi
else
    HEAD_SHA=$(git -C "$UPSTREAM" rev-parse HEAD 2>/dev/null)
    if [ -n "$HEAD_SHA" ] && [ "$HEAD_SHA" != "$PIN_SHA" ]; then
        echo "note: comparing against PIN_REF=$PIN_REF (${PIN_SHA:0:12})," \
             "not the checkout (${HEAD_SHA:0:12})"
    fi
fi
PIN_DESC="${LOCK_TAG:+$LOCK_TAG, }${PIN_SHA:0:12}"

WORK=$(mktemp -d "${TMPDIR:-/tmp}/sotn3ds-verify.XXXXXX")
cleanup() {
    if [ "$KEEP" = 1 ]; then
        echo "verify_patches: scratch tree kept at $WORK"
    else
        rm -rf "$WORK"
    fi
}
trap cleanup EXIT

TREE="$WORK/tree"
mkdir -p "$TREE"

# ---- 1. pristine export -----------------------------------------------------
if ! git -C "$UPSTREAM" archive "$PIN_REF" | tar -x -C "$TREE"; then
    fail "could not export $PIN_REF from $UPSTREAM"
fi
git -C "$TREE" init -q || fail "git init $TREE"
git -C "$TREE" add --all >/dev/null || fail "git add in $TREE"
git -C "$TREE" -c user.email=verify@local -c user.name=verify \
    commit -q -m "pin $PIN_REF" || fail "git commit in $TREE"

# ---- 2. apply the series ----------------------------------------------------
count=0
for patch in "$PATCH_DIR"/*.patch; do
    [ -e "$patch" ] || fail "no patches in $PATCH_DIR"
    name=$(basename "$patch")
    if ! out=$(git -C "$TREE" apply --whitespace=nowarn "$patch" 2>&1); then
        echo "DIFFERS: patch does not apply: $name"
        echo "$out" | sed 's/^/    /'
        exit 1
    fi
    count=$((count + 1))
    # the series must stay out of the overlay: those files are shipped as-is
    if grep -qE '^\+\+\+ b/(port|builder)/' "$patch"; then
        echo "DIFFERS: $name touches the port/ or builder/ overlay"
        exit 1
    fi
done

# ---- 3. the overlay copies the build expects --------------------------------
for dir in $OVERLAY_DIRS; do
    [ -d "$ROOT/$dir" ] || continue
    cp -a "$ROOT/$dir" "$TREE/" || fail "could not copy $dir"
    find "$TREE/$dir" -name __pycache__ -type d -prune -exec rm -rf {} + 2>/dev/null
    find "$TREE/$dir" -name '*.pyc' -delete 2>/dev/null
done
cp -a "$ROOT/upstream.lock" "$TREE/upstream.lock" || fail "could not copy upstream.lock"

# ---- 4. compare against build/upstream --------------------------------------
# Source set of the reference tree: tracked + untracked-not-ignored, minus the
# submodules (their contents are not part of the pin: `git archive` leaves them
# empty, and tools/psyz is patched by patches/psyz/) and the bootstrap overlay.
git -C "$UPSTREAM" ls-files --stage |
    awk '$1 == "160000" { print $4 }' > "$WORK/submodules.txt"
MANIFEST="$WORK/manifest.txt"
{
    git -C "$UPSTREAM" ls-files
    git -C "$UPSTREAM" ls-files -o --exclude-standard
} | sort -u | grep -v -E '^(port/|builder/|upstream\.lock$|\.sotn3ds-patches$)' |
  awk 'NR == FNR { subs[$0] = 1; next }
       { n = split($0, parts, "/"); p = ""
         for (i = 1; i <= n; i++) { p = p (i > 1 ? "/" : "") parts[i]
                                    if (p in subs) next } print }' \
      "$WORK/submodules.txt" - > "$MANIFEST"

bad=0
checked=0
while IFS= read -r path; do
    checked=$((checked + 1))
    if [ ! -e "$TREE/$path" ] && [ ! -L "$TREE/$path" ]; then
        echo "DIFFERS: missing in the patched tree: $path"
        bad=1
        continue
    fi
    if ! diff -q --no-dereference "$UPSTREAM/$path" "$TREE/$path" >/dev/null 2>&1; then
        echo "DIFFERS: $path"
        bad=1
    fi
done < "$MANIFEST"

# Nothing extra either: the patched tree must not invent source files.
(cd "$TREE" && find . -path ./.git -prune -o \( -type f -o -type l \) -print) \
    | sed 's|^\./||' | sort -u > "$WORK/tree-files.txt"
while IFS= read -r path; do
    case "$path" in
        port/*|builder/*|upstream.lock) continue ;;
    esac
    if ! grep -qxF "$path" "$MANIFEST"; then
        echo "DIFFERS: extra file in the patched tree: $path"
        bad=1
    fi
done < "$WORK/tree-files.txt"

if [ "$bad" -ne 0 ]; then
    echo
    echo "PARITY FAILED ($checked source paths compared, $count patches applied)"
    exit 1
fi

echo "PARITY OK: $count patches reproduce $UPSTREAM from $PIN_DESC ($checked source paths)"
echo "note: submodules are not compared (they are not in the pin; tools/psyz has patches/psyz/)"
exit 0
