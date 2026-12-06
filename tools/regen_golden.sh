#!/usr/bin/env bash
# Regenerates the committed golden reference files. Run this deliberately, never from the build.
# A changed golden file means every existing seed may sound different: follow docs/GOLDEN_REGEN.md,
# say why in the commit message, and bump the generator version if the change is not a pre-release fix.
# Usage: tools/regen_golden.sh <hashes|distributions|recipes|all> [build-dir] [config]
set -euo pipefail

WHAT="${1:-}"
case "$WHAT" in
    hashes|distributions|recipes|all) ;;
    *) echo "Usage: tools/regen_golden.sh <hashes|distributions|recipes|all> [build-dir] [config]"
       echo "No default on purpose: regenerating a golden file is a decision, not a step."; exit 2 ;;
esac

BUILD="${2:-build-debug}"
CONFIG="${3:-Debug}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
GEN="$HERE/$BUILD/ShuffleFX_golden_artefacts/$CONFIG/ShuffleFX_golden"

[ -x "$GEN" ] || { echo "Not found: $GEN"; echo "Build first:  cmake --build $BUILD --target ShuffleFX_golden"; exit 1; }

cd "$HERE"

run() { echo "regenerating $1"; "$GEN" "$1" "tests/golden/$2"; }

case "$WHAT" in
    hashes)        run hashes hashes_v1.json ;;
    distributions) run distributions distributions_v1.json ;;
    recipes)       run recipes recipes_v1.json ;;
    all)           run hashes hashes_v1.json
                   run distributions distributions_v1.json
                   run recipes recipes_v1.json ;;
esac

git --no-pager diff --stat -- tests/golden || true
echo
echo "Now read the diff before committing it (docs/GOLDEN_REGEN.md step 5)."
