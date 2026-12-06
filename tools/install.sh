#!/usr/bin/env bash
# Installs the VST3 into the user's VST3 folder. macOS is the target platform (D-01, resolved 2026-09-12).
# Usage: tools/install.sh [build-dir] [config]   (defaults: build-release Release)
set -euo pipefail
BUILD="${1:-build-release}"
CONFIG="${2:-Release}"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$HERE/$BUILD/ShuffleFX_artefacts/$CONFIG/VST3/FH ShuffleFX.vst3"
DST="$HOME/Library/Audio/Plug-Ins/VST3/FH ShuffleFX.vst3"

if [ ! -d "$SRC" ]; then
    echo "Not found: $SRC"
    echo "Build first:  cmake --build $BUILD"
    exit 1
fi

mkdir -p "$(dirname "$DST")"
rm -rf "$DST"
cp -R "$SRC" "$DST"
echo "Installed to $DST"
