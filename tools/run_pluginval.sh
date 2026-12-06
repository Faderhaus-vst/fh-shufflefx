#!/usr/bin/env bash
# Downloads pluginval (pinned release) into the build folder and validates the VST3.
# Usage: tools/run_pluginval.sh [build-dir] [config] [strictness]   (defaults: build Release 5)
set -euo pipefail
BUILD="${1:-build-release}"
CONFIG="${2:-Release}"
LEVEL="${3:-5}"
VERSION="v1.0.4"
HERE="$(cd "$(dirname "$0")/.." && pwd)"
PLUGIN="$HERE/$BUILD/ShuffleFX_artefacts/$CONFIG/VST3/FH ShuffleFX.vst3"
TOOLDIR="$HERE/$BUILD/pluginval-$VERSION"

case "$(uname -s)" in
    Darwin) ZIP="pluginval_macOS.zip";  BIN="$TOOLDIR/pluginval.app/Contents/MacOS/pluginval" ;;
    Linux)  ZIP="pluginval_Linux.zip";  BIN="$TOOLDIR/pluginval" ;;
    *)      echo "Use tools/run_pluginval.bat on Windows"; exit 1 ;;
esac

if [ ! -x "$BIN" ]; then
    mkdir -p "$TOOLDIR"
    URL="https://github.com/Tracktion/pluginval/releases/download/$VERSION/$ZIP"
    echo "Downloading $URL"
    curl -fsSL "$URL" -o "$TOOLDIR/$ZIP"
    (cd "$TOOLDIR" && unzip -oq "$ZIP")
fi

[ -d "$PLUGIN" ] || { echo "Not found: $PLUGIN (build first)"; exit 1; }

"$BIN" --strictness-level "$LEVEL" --validate-in-process --timeout-ms 300000 --validate "$PLUGIN"
